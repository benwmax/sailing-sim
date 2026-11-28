# Clear old Windows packages on the PC, Nov 28 2026

On Bean's typed "delete them" (17:07 UTC), answering the candidate list. Rule: `Packaged\Windows-*` built from a commit
older than main 8768dacc (`git merge-base --is-ancestor <sha> 8768dacc`, sha != 8768dacc), keeping Windows-8768dacc and
Windows-2479e9cf. The list was re-read from `Artifacts\bench\clear-old-nov28.txt` just before deleting; each path was
resolved and checked to start with `D:\dev\ss-fix\Packaged\Windows-`, re-checked for ancestry and for no running process
inside it, then removed alone with `Remove-Item -LiteralPath -Recurse` (no wildcards).

## Removed (55.4 GB)

| Folder | GB |
|---|---|
| Windows-580e5270 | 5.4 |
| Windows-8ae5a0b1 | 5.6 |
| Windows-95220b32 | 5.7 |
| Windows-a3f81854 | 5.8 |
| Windows-d8f2a3dc | 5.8 |
| Windows-pr834-21b89105 | 5.4 |
| Windows-pr842-617a930a | 5.4 |
| Windows-pr842-fdbe9684 | 5.4 |
| Windows-pr843-61bef6a4 | 5.5 |
| Windows-pr852-30b9ea2f | 5.4 |

D: free: 72 GB before, **127.5 GB after**.

## Kept in Packaged\

- Windows-8768dacc (main; the lake soak and the 5-view rerun use it), Windows-2479e9cf (freeze; bench compare, Dec 9).
- Windows-pr846-abbcabf9, Windows-pr846-d35690a0, Windows-pr847-45f82f4b, Windows-pr849-8a5768b3, Windows-pr851-3513b01a
  (PR builds, not ancestors of 8768dacc).
- All Shipping folders (Shipping-2479e9cf, -2479e9cf-run1, -40226d1c, -76a41ea4, -pr852-30b9ea2f), every zip and the
  TESTERS notes. Nothing outside Packaged\ was touched.
