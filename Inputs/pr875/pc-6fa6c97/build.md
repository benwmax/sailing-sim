# #875 (Tab game menu, with the Handbook tab) at 6fa6c97a + main on the PC (Dec 3 2026, 00:06-00:10 local)

**Source:** branch tip 6fa6c97a, merged locally with origin/main b5d94fea5 as b496c919. Not pushed.

## Build: FAILED, 1 error (C4459, a shadowing error)

```
D:\dev\ss-fix-wt\pr875-6fa6c97a\Source\SailingSim\Private\UI\SailFrontEnd.cpp(2738,23): error C4459: declaration of 'Line' hides global declaration
```

The line:

```cpp
if (const FString* Line = B->Debrief.Find(D->GetOutcome()); Line && !Line->IsEmpty()) Where += TEXT(": ") + *Line;
```

**What it shadows:**
- MSVC sees a `Line` at file scope from another file in the same unity blob, since UBT joins SailingSim's .cpp files.
- One candidate is `Chart.cpp`'s `FChartData::FLine Line;` at file scope (line 31). I haven't confirmed which file shares the blob.
- CLAUDE.md lists C4458/C4459 as errors on the PC; the Mac's clang doesn't flag it.

**Fix:** rename the local, for example `DebriefLine`.

**Tests:** UI and Save did not run (no editor binary).
