#pragma once

#include "CoreMinimal.h"
#include "FilmMode.h"
#include "Async/Future.h"
#include "Containers/Queue.h"
#include "RHIResources.h"
#include <atomic>

class SWindow;
class ISlateViewportProvider;
class FRHIGPUTextureReadback;
class FRHICommandListImmediate;

/**
 * Film mode's video recorder (-SailingRecordVideo, docs/film-mode/README.md "Video").
 *
 * Default: the game thread marks a frame for recording (Mark); when Slate has drawn the game window's back buffer for that frame (UI included, as the PNG path's
 * FScreenshotRequest with bShowUI), the render thread copies it into one of a ring of GPU readback textures, with no
 * render flush. Later frames find the copies done, map them in order and hand the pixels to a worker thread, which pipes
 * them to ffmpeg's stdin as raw video. Nothing is dropped: when the ring or the worker's queue is full the render thread
 * waits, and since the game counts frames (the frame clock), waiting changes nothing but the wall time. On the PC it matched
 * the PNG take on every frame (#925: SSIM 0.9956 or better at QP 12, 0.9988 lossless).
 *
 * Exact (-SailingRecordVideoExact): Mark asks for the engine's own screenshot (FScreenshotRequest with bShowUI, exactly as
 * the PNG path does) with UGameViewportClient::OnScreenshotCaptured bound, so the engine hands over the pixels instead of
 * compressing and writing a PNG; the game thread queues them for the worker. The PNG path's pixels and its render flush
 * (about 140 ms a 4K frame against 41), without the PNG compress and the disk.
 *
 * Windows only for now (ffmpeg with NVENC on the PC); elsewhere Start fails and the take falls back to PNGs (the code is
 * compiled everywhere, so the Mac build checks it too). Dev only.
 */
class FFilmVideoRecorder
{
public:
	~FFilmVideoRecorder();

	/** Hooks the window's back buffer and starts the worker; ffmpeg itself starts with the first frame (its size and
	 *  format come from the back buffer). False, with the reason in the log, when it can't record here. */
	bool Start(const FFilmVideoSettings& Settings, const FString& OutFile, double Fps, int32 ExpectedFrames);

	/** Game thread: record the frame drawn after this tick as frame Index (0, 1, ...). */
	void Mark(int32 Index);

	/** Game thread, after the last marked frame: reads back what is left and lets ffmpeg close the file. Call once. */
	void BeginFinish();
	/** Whether ffmpeg has exited (or the recording failed); the log has the result line then. */
	bool IsFinished() const;

	int32 FramesWritten() const { return Written.load(); }
	bool Failed() const { return bFailed.load(); }
	int32 ExitCode() const { return FfmpegExit.load(); }
	const FString& File() const { return OutFile; }

	/** Unhooks, stops the worker and ffmpeg (killed if it is still running). Game thread; safe to call twice. */
	void Shutdown();

private:
	struct FSlot
	{
		TUniquePtr<FRHIGPUTextureReadback> Readback;
		int32 Index = -1;   // -1: free
	};
	struct FFrame
	{
		int32 Index = 0;
		int32 Width = 0;
		int32 Height = 0;
		const TCHAR* PixFmt = nullptr;
		TArray64<uint8> Pixels;   // tightly packed rows, 4 bytes a pixel
	};

	void OnScreenshot(int32 InWidth, int32 InHeight, const TArray<FColor>& Colors);  // game thread (exact)
	void OnBackBuffer(SWindow& Window, ISlateViewportProvider& Viewport);         // render thread (fast)
	void Drain(FRHICommandListImmediate& RHICmdList, bool bWaitForAll);             // render thread
	bool ReadSlot(FSlot& Slot);                                                      // render thread
	void Push(FFrame&& Frame);                                                       // render thread (fast), game thread (exact)
	void WorkerLoop();
	bool LaunchFfmpeg(int32 Width, int32 Height, const TCHAR* PixFmt);              // worker
	bool WriteAll(const uint8* Data, int64 Bytes);                                   // worker
	void PumpOutput();                                                               // worker and pump
	void CloseFfmpeg();                                                              // worker

	FFilmVideoSettings Settings;
	FString OutFile;
	double Fps = 60.0;
	int32 Expected = 0;

	// Game thread (exact).
	bool bExact = true;
	FDelegateHandle ShotHandle;
	int32 PendingShot = -1;   // set by Mark, taken by the next screenshot

	// Render thread (fast; Width, Height and PixFmt are the game thread's in exact mode).
	const SWindow* TargetWindow = nullptr;
	FDelegateHandle BackBufferHandle;
	TArray<FSlot> Slots;
	int32 Head = 0;           // the oldest slot in flight
	int32 InFlight = 0;
	int32 PendingIndex = -1;  // set by Mark's render command, taken by the next back buffer
	int32 Width = 0;
	int32 Height = 0;
	EPixelFormat Format = PF_Unknown;
	const TCHAR* PixFmt = nullptr;

	// Render thread -> worker.
	TQueue<FFrame, EQueueMode::Spsc> Queue;
	std::atomic<int32> Queued { 0 };
	FEvent* WorkEvent = nullptr;
	FEvent* SpaceEvent = nullptr;
	std::atomic<bool> bStop { false };
	std::atomic<bool> bFailed { false };
	std::atomic<bool> bDone { false };
	std::atomic<int32> Written { 0 };
	std::atomic<int32> FfmpegExit { -1 };
	std::atomic<bool> bAbort { false };
	TFuture<void> Worker;
	bool bStarted = false;
	bool bFinishing = false;

	// Worker.
	FProcHandle Proc;
	void* StdinRead = nullptr;
	void* StdinWrite = nullptr;
	void* OutRead = nullptr;
	void* OutWrite = nullptr;
	int32 NextWriteIndex = 0;
	TFuture<void> OutputPump;      // drains ffmpeg's stdout/stderr so a chatty ffmpeg never blocks on a full pipe
	std::atomic<bool> bPumpStop { false };
	FCriticalSection OutputLock;
};
