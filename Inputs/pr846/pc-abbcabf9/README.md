# #846 at abbcabf9 vs main 8768dacc: tide-memory cell (PC, RTX 4090)

Both packages Development, built on the PC (#846: MSVC build clean, 0 warnings). Same cell on each, 1020 s measured,
4K Ultra at 100%, Galveston, fixed run at 305 deg, forced tide step every 20 s (50 steps), `-llm -llmcsv`.
Args in each `args.txt`.

## The ini is in effect in both

Each log (lines in `cvars.txt`):

    d3d12.UploadHeap.PoolAllocationStrategy = "0"      LastSetBy: SystemSettingsIni
    d3d12.UploadHeap.BigBlock.PoolSize = "33554432"    LastSetBy: Constructor

## Results

| | #846 abbcabf9 | main 8768dacc |
|---|---|---|
| private MB, minute 3 -> 17 | 15036 -> 14578 | 14841 -> 14582 |
| private MB/min | -32.8 | -18.6 |
| D3D12AllocatorUnused MB, minute 3 -> 15 (LLM) | 391 -> 389 (flat) | 347 -> 330 (flat) |
| tide-step hitch, median / max ms (frame) | 51.6 / 169.9 | 83.3 / 173.1 |
| tide-step render thread, median / max ms | 24.4 / 49.9 | 28.1 / 100.2 |
| mean fps (from 30 s) | 47.9 | 43.2 |

Hitch = the longest frame within 1 s of each logged tide step (50 steps each).

## Reading

- With strategy 0 from the ini neither build climbs: both fall slowly after the warm-up, and the D3D12 allocator's
  unused pool memory stays flat in both. So on memory #846 adds nothing on top of the ini.
- #846 is better on the step itself: median step hitch 52 ms against 83 ms, render-thread worst 50 ms against 100 ms,
  and about 5 fps more on average over the cell. Max frame hitch is the same (~170 ms) on both.
- The last LLM minutes (16-17) rise on both as the bench ends and shuts down; left out of the slope.
