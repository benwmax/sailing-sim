# Isolated packaged diagnostic source

These listings go in the disposable diagnostic directory. They are preserved here for review and reproduction. Use [the diagnostic method](method.md) for the build, binary inspection and launch procedure.

## PCPackagedLookup.inl

Build the counter and lookup wrapper into the disposable game module.

```cpp
// Include in the disposable WaterSurface.cpp, not the production project.
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
namespace PCPackagedLookup
{
using FResult = TOptional<FTransform>;
struct FSample
{
    uint64 Frame = 0;
    double DtMs = 0, CameraStepM = 0;
    int32 Phase = -1, Cycle = -1, RequestedCuts = 0;
    uint32 Ring = 0;
    int32 Guarded = 0, PatchMove = 0, Submitted = 0, EnabledAtMove = -1;
    int32 Calls = 0, Present = 0, EnabledBefore = -1;
};

static FCriticalSection Lock;
static TAtomic<UObject*> Watched(nullptr);
static TArray<FSample> Samples;
static FSample* Current = nullptr;
static FString Path;
static int32 Phase = -1, Cycle = -1, CutCount = 0;
static bool bWrite = false;
static bool bWritten = false;

// The x64 call site passes this, hidden result storage and UObject in that order.
__declspec(noinline) FResult* Call(const FMotionVectorSimulation* Self, FResult* Result, UObject* Primitive)
{
    const bool bWatching = Watched.Load() == Primitive && Primitive != nullptr;
    const int32 Enabled = bWatching ? int32(FMotionVectorSimulation::IsEnabled()) : -1;
    new (Result) FResult(Self->GetPreviousTransform(Primitive));
    if (bWatching)
    {
        FScopeLock Guard(&Lock);
        if (Current && Current->Frame == GFrameCounter && Watched.Load() == Primitive)
        {
            ++Current->Calls;
            Current->Present += Result->IsSet();
            Current->EnabledBefore = Enabled;
        }
    }
    return Result;
}

static void Begin(double DtMs, double CameraStepM, bool bSteady)
{
    const bool bConfigured = [&] {
        static const bool Enabled = FParse::Value(FCommandLine::Get(), TEXT("PCProbeCsv="), Path);
        return Enabled;
    }();
    if (!bConfigured || bWritten) return;
    if (bWrite)
    {
        {
            FScopeLock Guard(&Lock);
            Current = nullptr;
            Watched.Store(nullptr);
        }
        FString Csv(TEXT("gframe,dt_ms,step_m,phase,cycle,requested_cuts,ring_mask,guarded,patch_move,submitted,enabled_at_move,calls,present,enabled_before\n"));
        for (const FSample& R : Samples)
            Csv += FString::Printf(TEXT("%llu,%.5f,%.5f,%d,%d,%d,%u,%d,%d,%d,%d,%d,%d,%d\n"),
                static_cast<unsigned long long>(R.Frame), R.DtMs, R.CameraStepM, R.Phase, R.Cycle,
                R.RequestedCuts, R.Ring, R.Guarded, R.PatchMove, R.Submitted, R.EnabledAtMove,
                R.Calls, R.Present, R.EnabledBefore);
        const bool bSaved = FFileHelper::SaveStringToFile(Csv, *Path);
        UE_LOG(LogTemp, Display, TEXT("PCPackagedLookup rows=%d saved=%d wrapper=%p"), Samples.Num(), bSaved, reinterpret_cast<void*>(&Call));
        bWritten = true;
        return;
    }
    FScopeLock Guard(&Lock);
    Watched.Store(nullptr);
    if (Phase < 0) return;
    if (!Samples.Num()) Samples.Reserve(32768);
    Current = &Samples.AddDefaulted_GetRef();
    Current->Frame = GFrameCounter;
    Current->DtMs = DtMs;
    Current->CameraStepM = CameraStepM;
    Current->Phase = Phase;
    Current->Cycle = Cycle;
    Current->RequestedCuts = CutCount;
    Current->Guarded = !bSteady;
}

static void Rings(uint32 Mask)
{
    if (Current) Current->Ring = Mask;
}

static void Watch(UObject* Patch, bool bMoved, bool bSubmitted)
{
    if (!Current || !bMoved) return;
    FScopeLock Guard(&Lock);
    Current->PatchMove = true;
    Current->Submitted = bSubmitted;
    Current->EnabledAtMove = FMotionVectorSimulation::IsEnabled();
    Watched.Store(Patch);
}
}

void PCPackagedLookupPhase(int32 Phase, int32 Cycle, int32 Cuts, bool bWrite)
{
    PCPackagedLookup::Phase = Phase;
    PCPackagedLookup::Cycle = Cycle;
    PCPackagedLookup::CutCount = Cuts;
    PCPackagedLookup::bWrite = bWrite;
}
#endif
```

## prepare.py

Copy source and apply the chase sequence and counter call sites. Set the source path to the verified assessment checkout.

```python
from pathlib import Path
import shutil
work = Path(__file__).parent
source = Path(r'C:\Users\ben\.codex\worktrees\water-pc\sailing-sim')
project = work/'project'
project.mkdir()
for name in ('Source','Config','Shaders','Plugins'):
    shutil.copytree(source/name,project/name,ignore=shutil.ignore_patterns('Binaries','Intermediate','Saved'))
shutil.copyfile(source/'SailingSim.uproject',project/'SailingSim.uproject')
private=project/'Source/SailingSim/Private'
shutil.copyfile(work/'PCPackagedLookup.inl',private/'PCPackagedLookup.inl')
def replace(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
p=private/'WaterSurface.cpp'
s=p.read_text(encoding='utf8')
tag='void AWaterSurface::GiveWaterPreviousLocation'
s=replace(s,tag,'#include "Misc/FileHelper.h"\n#include "PCPackagedLookup.inl"\n\n'+tag)
s=replace(s,'\tWaterPlacementFrame = GFrameCounter;', '''#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
    PCPackagedLookup::Begin(FApp::GetDeltaTime() * 1000., FVector::Dist(CamPos, RingCamPos) / CmPerMeter, bSteadyCam);
#endif
\tWaterPlacementFrame = GFrameCounter;''')
s=replace(s,'\tHoldSnapSimulation(bSnapGiven);','''#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
    PCPackagedLookup::Rings(RingMovedMask);
#endif
\tHoldSnapSimulation(bSnapGiven);''')
s=replace(s,'\tHullPatch->SetWorldLocation(At);','''#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
    PCPackagedLookup::Watch(HullPatch, bHullPatchMoved, bHullPatchCompensated);
#endif
\tHullPatch->SetWorldLocation(At);''')
p.write_text(s,encoding='utf8')
p=private/'SailboatPawn.cpp'
s=p.read_text(encoding='utf8')
tag='void ASailboatPawn::Tick(float DeltaSeconds)'
s=replace(s,tag,'''#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
extern void PCPackagedLookupPhase(int32 Phase, int32 Cycle, int32 Cuts, bool bWrite);
#endif
'''+tag)
tag='\tSAILING_TRACE_END(PawnSuperTick);'
s=replace(s,tag,tag+'''
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
    static const bool bProbeDrive = FParse::Param(SailingArgs::Dev(), TEXT("PCProbeDrive"));
    if (!bTrafficBoat && !bGhost && bProbeDrive)
    {
        static double Clock = 0;
        static int32 PreviousCut = -1, Cuts = 0;
        const double T = Clock - 8.;
        Clock += DeltaSeconds;
        if (T >= 0. && T < 60.)
        {
            const int32 Slot = int32(T / 4.);
            const int32 Phase = Slot % 5;
            const double Local = T - Slot*4.;
            PCPackagedLookupPhase(Phase, Slot/5, Cuts, false);
            if (Phase == 1) OnLook(FInputActionValue(FVector2D(60. * DeltaSeconds, 0.)));
            if (Phase == 2) OnLook(FInputActionValue(FVector2D((int32(Local*4.)%2 ? -210. : 210.) * DeltaSeconds, 0.)));
            if (Phase == 3)
            {
                OnLook(FInputActionValue(FVector2D(35. * DeltaSeconds, 0.)));
                OnZoom(FInputActionValue(float((Local < 1. || Local >= 3. ? 10. : -10.) * DeltaSeconds)));
            }
            if (Phase == 4)
            {
                const int32 Cut = int32(Local * 2.);
                if (Cut != PreviousCut)
                {
                    PreviousCut = Cut;
                    ++Cuts;
                    SetCameraView(Cut%2 ? ChaseCamera::EView::Chase : ChaseCamera::EView::Helm, false);
                    PCPackagedLookupPhase(Phase, Slot/5, Cuts, false);
                }
            }
            else PreviousCut = -1;
        }
        else if (T >= 60.) PCPackagedLookupPhase(-1, -1, Cuts, true);
    }
#endif''')
tag='if (bDemo || FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), BenchSeconds))'
s=replace(s,tag,'''#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_BUILD_SHIPPING
    if (!FParse::Param(SailingArgs::Dev(), TEXT("PCProbeDrive")))
#endif
    '''+tag)
p.write_text(s,encoding='utf8')
```

## symbols.py

Resolve the Windows Development PDB symbol addresses.

```python
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import sys
d=c.WinDLL('dbghelp',use_last_error=True)
class Symbol(c.Structure):
    _fields_=[('Size',w.ULONG),('Type',w.ULONG),('Reserved',c.c_ulonglong*2),
              ('Index',w.ULONG),('Length',w.ULONG),('ModBase',c.c_ulonglong),
              ('Flags',w.ULONG),('Value',c.c_ulonglong),('Address',c.c_ulonglong),
              ('Register',w.ULONG),('Scope',w.ULONG),('Tag',w.ULONG),('NameLen',w.ULONG),
              ('MaxNameLen',w.ULONG),('Name',c.c_char*1)]
callback_type=c.WINFUNCTYPE(w.BOOL,c.POINTER(Symbol),w.ULONG,c.c_void_p)
p=w.HANDLE(97)
d.SymInitializeW.argtypes=[w.HANDLE,w.LPCWSTR,w.BOOL]
d.SymLoadModuleExW.argtypes=[w.HANDLE,w.HANDLE,w.LPCWSTR,w.LPCWSTR,c.c_ulonglong,w.DWORD,c.c_void_p,w.DWORD]
d.SymLoadModuleExW.restype=c.c_ulonglong
d.SymEnumSymbols.argtypes=[w.HANDLE,c.c_ulonglong,c.c_char_p,callback_type,c.c_void_p]
assert d.SymInitializeW(p,None,False),c.get_last_error()
module=d.SymLoadModuleExW(p,None,str(Path(sys.argv[1]).resolve()),None,0,0,None,0)
assert module,c.get_last_error()
@callback_type
def report(sym,length,ctx):
    s=sym.contents
    print(f'{s.Address-module:x} {s.Length:x} '+c.string_at(c.addressof(s)+Symbol.Name.offset,s.NameLen).decode(errors='replace'))
    return True
for mask in (b'*UpdatePrimitiveTransformInternal*', b'*GetPreviousTransform*', b'*PCPackagedLookup*'):
    d.SymEnumSymbols(p,module,mask,report,None)
```

## patch_binary.py

Verify and retarget the identified packaged renderer call in a new executable copy.

```python
"""Retarget one verified rel32 call in a disposable, locally built game binary."""
from pathlib import Path
import hashlib
import re
import struct
import subprocess
import sys

image = Path(sys.argv[1])
data = bytearray(image.read_bytes())
sym = subprocess.check_output([sys.executable, str(Path(__file__).with_name('symbols.py')), str(image)],text=True)
symbols = [(int(m[1],16),m[2]) for m in re.finditer(r'^([0-9a-f]+) [0-9a-f]+ (.+)$',sym,re.M)]
def unique(name):
    found = {a for a,s in symbols if s==name}
    assert len(found)==1,(name,found)
    return found.pop()
update = unique('FScene::UpdatePrimitiveTransformInternal<UPrimitiveComponent>')
originals = {a for a,s in symbols if s=='FMotionVectorSimulation::GetPreviousTransform'}
assert originals
pe = struct.unpack_from('<I',data,0x3c)[0]
assert data[pe:pe+4]==b'PE\0\0'
opt=pe+24
count,length = struct.unpack_from('<H12xH',data,pe+6)
sections=[struct.unpack_from('<8s4I',data,opt+length+40*i) for i in range(count)]
def offset(rva):
    return next(rva-base+raw for _,_,base,size,raw in sections if base<=rva<base+size)
pdata,size = struct.unpack_from('<II',data,opt+112+3*8)
function_table=list(struct.iter_unpack('<III',data[offset(pdata):offset(pdata)+size]))
assert any(a==update for a,_,_ in function_table)
# MSVC splits this function into several unwind regions. The verified call is within
# the first 0x900 bytes of its main body in this engine and build configuration.
end=update+0x900
calls=[]
for addr in range(update,end-4):
    pos=offset(addr)
    if data[pos]==0xe8:
        target=addr+5+struct.unpack_from('<i',data,pos+1)[0]
        if target in originals:
            calls.append((addr,target))
assert len(calls)==1, (hex(update), hex(end), [hex(a) for a in originals], calls)
call,target=calls[0]
print(f'update RVA {update:x}..{end:x}; call RVA {call:x}; original RVA {target:x}',flush=True)
if len(sys.argv)>2:
    wrapper=unique('PCPackagedLookup::Call')
    dest=Path(sys.argv[2])
    assert dest.resolve()!=image.resolve() and not dest.exists()
    pos=offset(call)
    before=data[pos:pos+5].hex(' ')
    struct.pack_into('<i',data,pos+1,wrapper-(call+5))
    print(f'wrapper RVA {wrapper:x}; bytes {before} -> {data[pos:pos+5].hex(" ")}')
    dest.write_bytes(data)
    print(f'original SHA256 {hashlib.sha256(image.read_bytes()).hexdigest()}')
    print(f'patched SHA256 {hashlib.sha256(data).hexdigest()}')
```

## summarize.py

Validate frame and phase accounting and produce the evidence CSVs.

```python
from collections import defaultdict
from pathlib import Path
import csv, json

root=Path(__file__).parent
evidence=root/'evidence'
evidence.mkdir(exist_ok=True)
phases=['steady','rotation','reversals','zoom','cuts']
def table(path,rows):
    with path.open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
def summarize(rows):
    eligible=[r for r in rows if r['submitted']]
    submitted_lookups=[r for r in eligible if r['calls']]
    misses=sum(r['calls']-r['present'] for r in submitted_lookups)
    lookups=sum(r['calls'] for r in submitted_lookups)
    guarded=[r for r in rows if r['guarded']]
    guarded_moves=[r for r in guarded if r['patch_move']]
    seconds=sum(r['dt_ms'] for r in rows)/1000
    return dict(frames=len(rows), seconds=round(seconds,3),
                moves=sum(r['patch_move'] for r in rows),
                submitted=len(eligible), submitted_without_call=len(eligible)-len(submitted_lookups),
                lookups=lookups, misses=misses,
                miss_pct=round(100*misses/lookups,3) if lookups else '',
                misses_per_second=round(misses/seconds,3) if seconds else '',
                missing_flag_off=sum(r['calls']-r['present'] for r in submitted_lookups if r['enabled_before']==0),
                patch_only_lookups=sum(r['calls'] for r in submitted_lookups if not r['ring_mask']),
                patch_only_misses=sum(r['calls']-r['present'] for r in submitted_lookups if not r['ring_mask']),
                ring_and_patch_lookups=sum(r['calls'] for r in submitted_lookups if r['ring_mask']),
                ring_and_patch_misses=sum(r['calls']-r['present'] for r in submitted_lookups if r['ring_mask']),
                guarded_frames=len(guarded), guarded_patch_moves=len(guarded_moves),
                guarded_patch_calls=sum(r['calls'] for r in guarded_moves),
                guarded_patch_empty=sum(r['calls']-r['present'] for r in guarded_moves),
                camera_step_max_m=round(max((r['step_m'] for r in rows),default=0),3))
all_rows=defaultdict(list)
trials=[]
runs=[]
cut_windows=[]
cycles=[]
context=defaultdict(lambda: [0,0])
for completed in sorted(root.glob('*/done')):
    run=completed.parent
    meta=json.loads((run/'bench.json').read_text(encoding='utf-8-sig'))
    log=(run/'game.log').read_text(errors='replace')
    opts=(run/'args.txt').read_text().replace(str(root),'$Root')
    with (run/'frames.csv').open(encoding='utf-8-sig') as f:
        rows=[{k:(float(v) if k in ('dt_ms','step_m') else int(v)) for k,v in r.items()} for r in csv.DictReader(f)]
    assert len({r['gframe'] for r in rows})==len(rows)
    assert all(r['calls']<=1 and (not r['submitted'] or (r['patch_move'] and not r['guarded'])) for r in rows)
    assert rows[-1]['requested_cuts']==24  and {r['cycle'] for r in rows}=={0,1,2}
    assert len({r['gframe']-i for i,r in enumerate(rows)})==1
    assert all(r['calls']>=r['present']>=0 for r in rows)
    assert len({r['phase'] for r in rows})==5
    cuts=[r['gframe'] for a,r in zip(rows,rows[1:]) if r['requested_cuts']>a['requested_cuts']]
    control='pinned' if run.name.endswith('p') else 'ordinary'
    tier=meta['quality']
    for previous, current in zip(rows, rows[1:]):
        if current['submitted'] and current['calls'] and control=='ordinary':
            key=(tier,phases[current['phase']],int(previous['ring_mask']!=0),int(current['ring_mask']!=0))
            context[key][0] += current['calls']
            context[key][1] += current['calls']-current['present']
    entry=dict(run=run.name, tier=tier, control=control)
    for subset in [['all',rows]]+[(p,[r for r in rows if r['phase']==i]) for i,p in enumerate(phases)]:
        phase, group=subset
        trials.append(dict(**entry,phase=phase,**summarize(group)))
        all_rows[(tier,control,phase)].extend(group)
    for cycle in range(3):
        for i, phase in enumerate(phases):
            subset=[r for r in rows if r['phase']==i and r['cycle']==cycle]
            cycles.append(dict(**entry,cycle=cycle,phase=phase,**summarize(subset)))
    for title, group in [
        ('cut_command_frame',[r for r in rows if r['gframe'] in cuts]),
        ('within_two_frames',[r for r in rows if any(abs(r['gframe']-f)<=2 for f in cuts)]),
        ('water_cut_guard',[r for r in rows if r['guarded']])]:
        cut_windows.append(dict(**entry,window=title,**summarize(group)))
    (evidence/'trace').mkdir(exist_ok=True)
    (evidence/'trace'/f'{run.name}.csv').write_text((run/'frames.csv').read_text(encoding='utf-8-sig'),encoding='utf8',newline='\n')
    runs.append(dict(**entry,rhi=meta['rhi'],resolution=meta['resolution'],render_pct=meta['render_pct'],
                     foreground=meta['foreground'],boat_final_kn=meta['final_kn'],shallow_water_events=log.count('Demo: shallow water ahead'),avg_fps=meta['avg_fps'],bench_p99_ms=meta['p99_ms'],
                     startup_ensures=log.count('Ensure condition failed:'),teardown_timeout=(run/'teardown-timeout').exists(),args=opts))
table(evidence/'runs.csv',runs)
table(evidence/'by-run.csv',trials)
table(evidence/'by-phase.csv',[dict(tier=tier,control=control,phase=phase,**summarize(rows)) for (tier,control,phase),rows in all_rows.items()])
table(evidence/'cut-windows.csv',cut_windows)
table(evidence/'by-cycle.csv',cycles)
table(evidence/'ring-context.csv',[
    dict(tier=tier,phase=phase,prior_ring=prior,current_ring=current,lookups=counts[0],misses=counts[1])
    for (tier,phase,prior,current),counts in sorted(context.items())])
for t in trials:
    if t['phase']=='all':
        print(t['run'],t['lookups'],t['misses'],t['miss_pct'],'guarded',t['guarded_patch_calls'],t['guarded_patch_empty'])
```
