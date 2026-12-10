#include "FilmVideoRecorder.h"
#include "SailingSim.h"
#include "BenchRunner.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/SlateViewportProvider.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace FilmVideoLocal
{
	// GPU copies in flight. One frame behind is the usual wait for a copy; four leaves room for a slow frame.
	constexpr int32 RingSlots = 4;
	// Frames read back but not yet in ffmpeg (33 MB each at 4K): the render thread waits past this.
	constexpr int32 MaxQueued = 8;
	// Written to ffmpeg's stdin in pieces this size (WritePipe takes an int32 length).
	constexpr int64 PipeChunk = 4 << 20;
	// How long a copy may take before the take is called failed (a lost device, not a slow GPU).
	constexpr double CopyTimeoutSeconds = 20.0;
	// How long ffmpeg may take to finish the file once its input has closed.
	constexpr double CloseTimeoutSeconds = 30.0 * 60.0;

	// Only the PC's ffmpeg-with-NVENC path is proven; elsewhere the take writes PNGs. (A function, not an #if, so every
	// platform compiles the recorder: the Mac build missed the 5.8 delegate change when it was compiled out.)
	bool Supported() { return PLATFORM_WINDOWS != 0; }
}

FFilmVideoRecorder::~FFilmVideoRecorder()
{
	Shutdown();
}

bool FFilmVideoRecorder::Start(const FFilmVideoSettings& InSettings, const FString& InOutFile, double InFps, int32 ExpectedFrames)
{
	Settings = InSettings;
	OutFile = InOutFile;
	Fps = InFps > 0.0 ? InFps : 60.0;
	Expected = ExpectedFrames;
	if (!FilmVideoLocal::Supported())
	{
		SAIL_LOG(Warning, TEXT("SailingRecordVideo: video recording is Windows only for now (ffmpeg with NVENC on the PC); this take writes PNGs"));
		return false;
	}
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		SAIL_LOG(Warning, TEXT("SailingRecordVideo: no Slate renderer to hook; this take writes PNGs"));
		return false;
	}
	// The game viewport's window, else the app's only top-level window, else whichever window Slate presents (a packaged
	// game has one).
	TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	if (!Window.IsValid())
	{
		const TArray<TSharedRef<SWindow>>& Top = FSlateApplication::Get().GetTopLevelWindows();
		if (Top.Num() == 1) Window = Top[0];
	}
	if (!Window.IsValid()) SAIL_LOG(Display, TEXT("SailingRecordVideo: no game window found yet; recording the window Slate presents"));
	// Preflight: two frames through the same encode settings into nothing, so a missing ffmpeg, an ffmpeg without the
	// encoder or a driver NVENC refuses shows now, while the take can still fall back to PNGs, not at its first frame.
	{
		const FString TestArgs = FString::Printf(TEXT("-hide_banner -nostats -loglevel error -f lavfi -i color=c=black:s=256x256:r=60 -frames:v 2 %s -f null -"),
			Settings.EncodeArgs.IsEmpty() ? *Settings.DefaultEncodeArgs() : *Settings.EncodeArgs);
		int32 Code = -1;
		FString StdOut, StdErr;
		const bool bRan = FPlatformProcess::ExecProcess(*Settings.Ffmpeg, *TestArgs, &Code, &StdOut, &StdErr);
		if (!bRan || Code != 0)
		{
			StdErr.TrimStartAndEndInline();
			SAIL_LOG(Warning, TEXT("SailingRecordVideo: ffmpeg test encode failed (%s, exit %d: %s); this take writes PNGs. Set -SailingFfmpeg=<path to ffmpeg.exe> or -SailingFfmpegArgs."),
				*Settings.Ffmpeg, Code, bRan ? *StdErr.Left(400) : TEXT("could not run it"));
			return false;
		}
	}
	bExact = !Settings.bFast;
	WorkEvent = FPlatformProcess::GetSynchEventFromPool(false);
	SpaceEvent = FPlatformProcess::GetSynchEventFromPool(false);
	if (bExact)
	{
		// The engine's screenshot, handed to us instead of written as a PNG (the same pixels the PNG path saves).
		ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddRaw(this, &FFilmVideoRecorder::OnScreenshot);
	}
	else
	{
		TargetWindow = Window.Get();
		Slots.SetNum(FilmVideoLocal::RingSlots);
		BackBufferHandle = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddRaw(this, &FFilmVideoRecorder::OnBackBuffer);
	}
	Worker = Async(EAsyncExecution::Thread, [this]() { WorkerLoop(); });
	bStarted = true;
	SAIL_LOG(Display, TEXT("SailingRecordVideo: %d frames at %s fps to %s (%s)"), Expected, *FilmVideoRate(Fps), *OutFile,
		bExact ? TEXT("exact: the engine's screenshot") : TEXT("fast: back buffer readback, diagnosis only"));
	return true;
}

void FFilmVideoRecorder::Mark(int32 Index)
{
	if (!bStarted || bFinishing) return;
	if (bExact)
	{
		if (PendingShot >= 0) SAIL_LOG(Warning, TEXT("SailingRecordVideo: frame %d's screenshot never came (frame %d asked over it)"), PendingShot, Index);
		PendingShot = Index;
		FScreenshotRequest::RequestScreenshot(/*bShowUI*/ true);
		static SailingArgs::FCachedFlag RecordLogArg(TEXT("SailingRecordLog"));
		if (RecordLogArg.Get()) SAIL_LOG(Display, TEXT("SailingRecordLog: frame %d's screenshot asked at gframe %llu"), Index, (unsigned long long)GFrameCounter);
		return;
	}
	ENQUEUE_RENDER_COMMAND(SailingRecordVideoMark)([this, Index](FRHICommandListImmediate&)
	{
		if (PendingIndex >= 0) UE_LOG(LogSailing, Warning, TEXT("SailingRecordVideo: frame %d was never drawn (frame %d marked over it)"), PendingIndex, Index);
		PendingIndex = Index;
	});
}

void FFilmVideoRecorder::OnScreenshot(int32 InWidth, int32 InHeight, const TArray<FColor>& Colors)
{
	if (PendingShot < 0)
	{
		SAIL_LOG(Warning, TEXT("SailingRecordVideo: a screenshot nobody marked came while recording (not saved)"));
		return;
	}
	const int32 Index = PendingShot;
	PendingShot = -1;
	static SailingArgs::FCachedFlag RecordLogArg(TEXT("SailingRecordLog"));
	if (RecordLogArg.Get()) SAIL_LOG(Display, TEXT("SailingRecordLog: frame %d's screenshot came at gframe %llu"), Index, (unsigned long long)GFrameCounter);
	if (bFailed.load()) return;
	if (InWidth <= 0 || InHeight <= 0 || Colors.Num() != InWidth * InHeight)
	{
		SAIL_LOG(Error, TEXT("SailingRecordVideo: frame %d's screenshot is %dx%d with %d pixels; the video stops there"), Index, InWidth, InHeight, Colors.Num());
		bFailed = true;
		return;
	}
	if (Width == 0)
	{
		Width = InWidth;
		Height = InHeight;
		PixFmt = TEXT("bgra");   // FColor's bytes in memory (little-endian): B, G, R, A (alpha set to 255 by the engine)
	}
	else if (InWidth != Width || InHeight != Height)
	{
		SAIL_LOG(Error, TEXT("SailingRecordVideo: the window changed from %dx%d to %dx%d at frame %d; the video stops there"), Width, Height, InWidth, InHeight, Index);
		bFailed = true;
		return;
	}
	FFrame Frame;
	Frame.Index = Index;
	Frame.Width = Width;
	Frame.Height = Height;
	Frame.PixFmt = PixFmt;
	Frame.Pixels.SetNumUninitialized(int64(Width) * Height * 4);
	FMemory::Memcpy(Frame.Pixels.GetData(), Colors.GetData(), Frame.Pixels.Num());
	Push(MoveTemp(Frame));
}

void FFilmVideoRecorder::OnBackBuffer(SWindow& Window, ISlateViewportProvider& Viewport)
{
	if (TargetWindow && &Window != TargetWindow) return;
	FRHICommandListImmediate& RHICmdList = FRHICommandListExecutor::GetImmediateCommandList();
	Drain(RHICmdList, false);
	if (PendingIndex < 0) return;
	const int32 Index = PendingIndex;
	PendingIndex = -1;
	FRHITexture* Texture = Viewport.GetBackBufferResource();
	if (bFailed.load() || !Texture) return;

	const FIntPoint Size = Texture->GetSizeXY();
	const EPixelFormat TexFormat = Texture->GetFormat();
	if (Width == 0)
	{
		PixFmt = FilmVideoPixFmt(TexFormat);
		if (!PixFmt)
		{
			UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: back buffer format %s can't be recorded (HDR output on?)"), GPixelFormats[TexFormat].Name);
			bFailed = true;
			return;
		}
		Width = Size.X;
		Height = Size.Y;
		Format = TexFormat;
	}
	else if (Size.X != Width || Size.Y != Height || TexFormat != Format)
	{
		UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: the window changed from %dx%d to %dx%d at frame %d; the video stops there"), Width, Height, Size.X, Size.Y, Index);
		bFailed = true;
		return;
	}
	if (InFlight == Slots.Num()) Drain(RHICmdList, true);
	if (bFailed.load()) return;

	FSlot& Slot = Slots[(Head + InFlight) % Slots.Num()];
	if (!Slot.Readback.IsValid()) Slot.Readback = MakeUnique<FRHIGPUTextureReadback>(TEXT("SailingRecordVideo"));
	// Slate has finished the window (UI included) and is about to present it; the back buffer is still in its render-target
	// state (SlateRHIRenderer moves it to Present after this delegate, and only on RHIs that need it). Copy it out and put
	// it back as it was.
	RHICmdList.Transition(FRHITransitionInfo(Texture, ERHIAccess::Unknown, ERHIAccess::CopySrc));
	Slot.Readback->EnqueueCopy(RHICmdList, Texture, FIntVector::ZeroValue, 0, FIntVector::ZeroValue);
	RHICmdList.Transition(FRHITransitionInfo(Texture, ERHIAccess::CopySrc, ERHIAccess::RTV));
	Slot.Index = Index;
	++InFlight;
}

void FFilmVideoRecorder::Drain(FRHICommandListImmediate& RHICmdList, bool bWaitForAll)
{
	if (bWaitForAll && InFlight > 0)
	{
		RHICmdList.SubmitAndBlockUntilGPUIdle();   // (5.8: BlockUntilGPUIdle is deprecated)
	}
	while (InFlight > 0)
	{
		FSlot& Slot = Slots[Head];
		if (!Slot.Readback->IsReady())
		{
			if (!bWaitForAll) break;
			const double Until = FPlatformTime::Seconds() + FilmVideoLocal::CopyTimeoutSeconds;
			while (!Slot.Readback->IsReady() && FPlatformTime::Seconds() < Until) FPlatformProcess::Sleep(0.001f);
			if (!Slot.Readback->IsReady())
			{
				UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: frame %d's copy never finished; the video stops there"), Slot.Index);
				bFailed = true;
				for (FSlot& S : Slots) S.Index = -1;
				InFlight = 0;
				return;
			}
		}
		if (!ReadSlot(Slot)) bFailed = true;
		Slot.Index = -1;
		Head = (Head + 1) % Slots.Num();
		--InFlight;
	}
}

bool FFilmVideoRecorder::ReadSlot(FSlot& Slot)
{
	int32 RowPitchPixels = 0;
	int32 BufferHeight = 0;
	const uint8* Src = static_cast<const uint8*>(Slot.Readback->Lock(RowPitchPixels, &BufferHeight));
	if (!Src)
	{
		UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: frame %d's readback didn't map"), Slot.Index);
		return false;
	}
	FFrame Frame;
	Frame.Index = Slot.Index;
	Frame.Width = Width;
	Frame.Height = Height;
	Frame.PixFmt = PixFmt;
	const int64 Row = int64(Width) * 4;
	const int64 Pitch = int64(FMath::Max(RowPitchPixels, Width)) * 4;
	Frame.Pixels.SetNumUninitialized(Row * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		FMemory::Memcpy(Frame.Pixels.GetData() + Row * Y, Src + Pitch * Y, Row);
	}
	Slot.Readback->Unlock();
	Push(MoveTemp(Frame));
	return true;
}

void FFilmVideoRecorder::Push(FFrame&& Frame)
{
	// Never drop a frame: wait for the worker (the game counts frames, so only the wall clock notices).
	while (Queued.load() >= FilmVideoLocal::MaxQueued && !bFailed.load())
	{
		SpaceEvent->Wait(100);
	}
	if (bFailed.load()) return;
	Queue.Enqueue(MoveTemp(Frame));
	++Queued;
	WorkEvent->Trigger();
}

void FFilmVideoRecorder::WorkerLoop()
{
	for (;;)
	{
		// (Read before draining: whatever was queued before the stop is written.)
		const bool bStopNow = bStop.load();
		FFrame Frame;
		while (Queue.Dequeue(Frame))
		{
			--Queued;
			SpaceEvent->Trigger();
			if (bFailed.load() || bAbort.load()) continue;
			if (!Proc.IsValid() && !LaunchFfmpeg(Frame.Width, Frame.Height, Frame.PixFmt))
			{
				bFailed = true;
				continue;
			}
			if (Frame.Index != NextWriteIndex)
			{
				UE_LOG(LogSailing, Warning, TEXT("SailingRecordVideo: frame %d came where %d was due"), Frame.Index, NextWriteIndex);
			}
			NextWriteIndex = Frame.Index + 1;
			if (!WriteAll(Frame.Pixels.GetData(), Frame.Pixels.Num()))
			{
				UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: ffmpeg stopped taking frames at frame %d"), Frame.Index);
				bFailed = true;
				continue;
			}
			++Written;
		}
		if (bStopNow || bAbort.load()) break;
		WorkEvent->Wait(50);
	}
	CloseFfmpeg();
	bDone = true;
}

bool FFilmVideoRecorder::LaunchFfmpeg(int32 W, int32 H, const TCHAR* InPixFmt)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutFile), true);
	const FString Args = Settings.FfmpegArgs(W, H, Fps, InPixFmt, OutFile);
	UE_LOG(LogSailing, Display, TEXT("SailingRecordVideo: %s %s"), *Settings.Ffmpeg, *Args);
	// stdin: the parent keeps the write end to itself, so closing it is ffmpeg's end of input.
	if (!FPlatformProcess::CreatePipe(StdinRead, StdinWrite, /*bWritePipeLocal*/ true) || !FPlatformProcess::CreatePipe(OutRead, OutWrite))
	{
		UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: couldn't make ffmpeg's pipes"));
		return false;
	}
	Proc = FPlatformProcess::CreateProc(*Settings.Ffmpeg, *Args, /*bLaunchDetached*/ false, /*bLaunchHidden*/ true, /*bLaunchReallyHidden*/ true,
		nullptr, 0, nullptr, /*PipeWriteChild*/ OutWrite, /*PipeReadChild*/ StdinRead);
	if (!Proc.IsValid())
	{
		UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: couldn't start %s"), *Settings.Ffmpeg);
		return false;
	}
	bPumpStop = false;
	OutputPump = Async(EAsyncExecution::Thread, [this]()
	{
		while (!bPumpStop.load())
		{
			PumpOutput();
			FPlatformProcess::Sleep(0.1f);
		}
	});
	return true;
}

bool FFilmVideoRecorder::WriteAll(const uint8* Data, int64 Bytes)
{
	int64 Done = 0;
	while (Done < Bytes)
	{
		const int32 Piece = int32(FMath::Min<int64>(FilmVideoLocal::PipeChunk, Bytes - Done));
		int32 Wrote = 0;
		const bool bOk = FPlatformProcess::WritePipe(StdinWrite, Data + Done, Piece, &Wrote);
		if (Wrote <= 0)
		{
			if (!bOk || !FPlatformProcess::IsProcRunning(Proc)) return false;
			FPlatformProcess::Sleep(0.001f);
			continue;
		}
		Done += Wrote;
	}
	return true;
}

void FFilmVideoRecorder::PumpOutput()
{
	FScopeLock Lock(&OutputLock);
	if (!OutRead) return;
	const FString Out = FPlatformProcess::ReadPipe(OutRead);
	if (Out.IsEmpty()) return;
	TArray<FString> Lines;
	Out.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines) UE_LOG(LogSailing, Warning, TEXT("ffmpeg: %s"), *Line);
}

void FFilmVideoRecorder::CloseFfmpeg()
{
	if (!Proc.IsValid())
	{
		FfmpegExit = -1;
		return;
	}
	// End of input: ffmpeg flushes the encoder and writes the file's index.
	if (StdinWrite || StdinRead) FPlatformProcess::ClosePipe(StdinRead, StdinWrite);
	StdinRead = StdinWrite = nullptr;
	const double Until = FPlatformTime::Seconds() + FilmVideoLocal::CloseTimeoutSeconds;
	while (FPlatformProcess::IsProcRunning(Proc) && !bAbort.load() && FPlatformTime::Seconds() < Until)
	{
		FPlatformProcess::Sleep(0.05f);
	}
	if (FPlatformProcess::IsProcRunning(Proc))
	{
		UE_LOG(LogSailing, Error, TEXT("SailingRecordVideo: ffmpeg still running; stopped (the file may be cut short)"));
		FPlatformProcess::TerminateProc(Proc, true);
		bFailed = true;
	}
	int32 Code = -1;
	FPlatformProcess::GetProcReturnCode(Proc, &Code);
	FfmpegExit = Code;
	bPumpStop = true;
	if (OutputPump.IsValid()) OutputPump.Wait();
	PumpOutput();
	{
		FScopeLock Lock(&OutputLock);
		FPlatformProcess::ClosePipe(OutRead, OutWrite);
		OutRead = OutWrite = nullptr;
	}
	FPlatformProcess::CloseProc(Proc);
}

void FFilmVideoRecorder::BeginFinish()
{
	if (!bStarted || bFinishing) return;
	bFinishing = true;
	if (bExact)
	{
		// Unbound before the bench's own end screenshot, which saves as a PNG as always.
		if (PendingShot >= 0) SAIL_LOG(Warning, TEXT("SailingRecordVideo: frame %d's screenshot never came"), PendingShot);
		PendingShot = -1;
		UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
		ShotHandle.Reset();
		bStop = true;
		WorkEvent->Trigger();
		return;
	}
	// The last marked frame's window has been drawn and copied once the render thread catches up; then read back the
	// copies still in flight.
	FlushRenderingCommands();
	ENQUEUE_RENDER_COMMAND(SailingRecordVideoDrain)([this](FRHICommandListImmediate& RHICmdList)
	{
		if (PendingIndex >= 0) UE_LOG(LogSailing, Warning, TEXT("SailingRecordVideo: frame %d was never drawn"), PendingIndex);
		PendingIndex = -1;
		Drain(RHICmdList, true);
	});
	FlushRenderingCommands();
	if (BackBufferHandle.IsValid() && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(BackBufferHandle);
	}
	BackBufferHandle.Reset();
	bStop = true;
	WorkEvent->Trigger();
}

bool FFilmVideoRecorder::IsFinished() const
{
	return !bStarted || bDone.load();
}

void FFilmVideoRecorder::Shutdown()
{
	if (!bStarted) return;
	if (ShotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
		ShotHandle.Reset();
		bAbort = true;
	}
	if (BackBufferHandle.IsValid())
	{
		FlushRenderingCommands();
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(BackBufferHandle);
		}
		BackBufferHandle.Reset();
		bAbort = true;   // a take cut short (the game closing mid-recording): don't wait for ffmpeg
	}
	bStop = true;
	if (bAbort.load()) bFailed = true;
	WorkEvent->Trigger();
	SpaceEvent->Trigger();
	if (Worker.IsValid()) Worker.Wait();
	FPlatformProcess::ReturnSynchEventToPool(WorkEvent);
	FPlatformProcess::ReturnSynchEventToPool(SpaceEvent);
	WorkEvent = SpaceEvent = nullptr;
	for (FSlot& Slot : Slots) Slot.Readback.Reset();
	bStarted = false;
}
