# #888 water fix (wake judder and distant grain) at 0345d784 + main on the PC: build FAILED (Dec 4 2026, 12:44-12:48 local)

**Source:** branch `claude/project-thread-fsuh79` tip 0345d784, merged locally with origin/main b64ba97bd as 96298551. Not pushed. This was its first compile.

**MSVC build failed, 1 error (the whole list):**

```
Source\SailingSimTests\Private\WakeBlendTests.cpp(135,23): error C4456: declaration of 'Runs' hides previous local declaration
```

A shadowed local in the new test. MSVC treats C4456 as an error (see the MSVC portability note in CLAUDE.md).
- No tests ran, so there is nothing yet on `WakeBlendClock` and `FarGrain.*`.
- No "too many samplers" message: the build stopped before any shader work.
- The job requeues when the head moves.
