# Isolated Win64 probe listing

See the [reproduction notes](renderer-lookup-method.md).

```cpp
// Diagnostic for the Win64 UE 5.8.4 editor game. Include from WaterSurface.cpp only.
#pragma once
#if PLATFORM_WINDOWS && WITH_EDITOR
#include "Windows/WindowsHWrapper.h"
#include <intrin.h>

namespace PCWaterLookup
{
using FResult = TOptional<FTransform>;
// Win64 MSVC non-static member returning a nontrivial aggregate: this, result, Object.
using FLookup = FResult* (*)(const FMotionVectorSimulation*, FResult*, UObject*);
static FLookup Original = nullptr;
static uintptr_t RendererBase = 0;
static FCriticalSection Guard;
static int32 Mode = 0;
static UObject* Object = nullptr;
static FTransform Landed;
static uint64 Frame = 0;
struct FEvent
{
    uint64 Frame;
    uintptr_t Caller;
    bool Enabled;
    bool Found;
    bool Replaced;
    bool Withheld;
};
static TArray<FEvent> Events;

static __declspec(noinline) FResult* Lookup(const FMotionVectorSimulation* Self, FResult* Result, UObject* Primitive)
{
    const uintptr_t Caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - RendererBase;
    FResult* Returned = Original(Self, Result, Primitive);
    FScopeLock Lock(&Guard);
    if (Primitive == Object && Frame == GFrameCounter)
    {
        const bool bFound = Result->IsSet();
        const bool bReplace = !bFound && Mode == 2;
        const bool bWithhold = bFound && Mode == 4;
        if (bWithhold) Result->Reset();
        Events.Add({Frame, Caller, FMotionVectorSimulation::IsEnabled(), bFound, bReplace, bWithhold});
        if (bReplace) Result->Emplace(Landed);
    }
    return Returned;
}

static bool Install()
{
    const auto Module = ::GetModuleHandleW(L"UnrealEditor-Renderer.dll");
    if (!Module) return false;
    const auto Base = reinterpret_cast<uint8*>(Module);
    const auto Dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(Base);
    const auto Pe = reinterpret_cast<const IMAGE_NT_HEADERS64*>(Base + Dos->e_lfanew);
    const auto& Import = Pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto Desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(Base + Import.VirtualAddress); Desc->Name; ++Desc)
    {
        if (_stricmp(reinterpret_cast<const char*>(Base + Desc->Name), "UnrealEditor-Engine.dll") != 0) continue;
        auto Names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(Base + Desc->OriginalFirstThunk);
        auto Iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(Base + Desc->FirstThunk);
        for (; Names->u1.AddressOfData; ++Names, ++Iat)
        {
            if (IMAGE_SNAP_BY_ORDINAL64(Names->u1.Ordinal)) continue;
            const auto Name = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(Base + Names->u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char*>(Name->Name),
                "?GetPreviousTransform@FMotionVectorSimulation@@QEBA?AU?$TOptional@U?$TTransform@N@Math@UE@@@@PEAVUObject@@@Z")) continue;
            DWORD Old = 0, Unused = 0;
            if (!::VirtualProtect(&Iat->u1.Function, sizeof(Iat->u1.Function), PAGE_READWRITE, &Old)) return false;
            Original = reinterpret_cast<FLookup>(Iat->u1.Function);
            RendererBase = reinterpret_cast<uintptr_t>(Base);
            ::InterlockedExchangePointer(reinterpret_cast<void* volatile*>(&Iat->u1.Function), reinterpret_cast<void*>(&Lookup));
            ::VirtualProtect(&Iat->u1.Function, sizeof(Iat->u1.Function), Old, &Unused);
            return true;
        }
    }
    return false;
}

static void Watch(UObject* Patch, const FTransform& Transform)
{
    static const bool bInstalled = [] {
        return FParse::Value(FCommandLine::Get(), TEXT("PCWaterLookup="), Mode) && Mode > 0 && Install();
    }();
    if (!bInstalled) return;
    FScopeLock Lock(&Guard);
    Object = Patch;
    Landed = Transform;
    Frame = GFrameCounter;
}

static void Report()
{
    if (!Original) return;
    TArray<FEvent> Batch;
    {
        FScopeLock Lock(&Guard);
        Swap(Batch, Events);
        Object = nullptr;
    }
    for (const FEvent& E : Batch)
        UE_LOG(LogTemp, Display, TEXT("PCRenderLookup %llu %llx %d %d %d %d"),
            static_cast<unsigned long long>(E.Frame), static_cast<unsigned long long>(E.Caller),
            E.Enabled, E.Found, E.Replaced, E.Withheld);
}
}
#endif
```
