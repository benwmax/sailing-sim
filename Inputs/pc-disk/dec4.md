# PC disk clean-up, Dec 4 2026 (14:26-14:31 local)

Bean typed at 20:25 UTC: "delete old packages, and find other things that can be safely deleted to free space".

**D: free: 49.3 GB before, 793.6 GB after.**

| Group | Freed |
|---|---|
| 1. The listed Dec 1-3 packages (11 of the 12) | 54.5 GB |
| 2. Worktrees of merged PRs (56), with their Intermediate and Binaries | about 640 GB |
| 3. Packages of merged PRs (8), and the stale old-main package Windows-ce4566af | 49.0 GB |

## 1. The listed packages

- removed Windows-pr864-fd949f58-m13645790 5.4 GB
- removed Windows-main-21527c55 5.5 GB
- removed Windows-pr865-fc799b85-m21527c5 5.4 GB
- removed Windows-pr846-abbcabf9-m21527c5 5.4 GB
- removed Windows-main-88ddd68a 5.6 GB
- removed Windows-21527c55 0.0 GB
- removed Windows-88ddd68a 5.5 GB
- removed Windows-pr868-2b0d47cb 5.4 GB
- removed Windows-main-dfe29020 5.4 GB
- removed Windows-b5d94fea 5.5 GB
- removed Windows-dfe29020 5.4 GB

**Kept from the list: `Shipping-88ddd68a-canary`.** It was among the 12, but it is a Shipping build, which the rules say never to touch.

## 2. Worktrees of merged PRs

- **How:** PR states were checked with `gh pr list --state all` at 14:28 local. Each worktree was removed with `git worktree remove --force`, then `git worktree prune`.
- **Removed (all PRs merged):** pr832-18de159b, pr845-f2431224, pr852-30b9ea2f, pr854-832-merge, pr854-cabd46d6, pr854-main-merge, pr855-8ae6e060, pr856-06c36d23, pr856-12eb9afb, pr856-1868518b, pr857-e03b470a, pr858-a129e800, pr859-c8b78806, pr860-4eeff01b, pr861-e62c54c0, pr862-f92d8d39, pr863-b6c6674b, pr864-fd949f58, pr865-0bcf7997, pr867-3af9b504, pr867-ec2e5f94, pr868-2b0d47cb, pr868-cc99f7e8, pr869-47b63e0a, pr869-4be7ae96, pr869-c46263d7, pr873-042d5313, pr873-462f37b7, pr873-c3133eaf, pr874-4f6d7188, pr874-9a7be132, pr874-e1d228ed, pr876-05b654f4, pr876-1befda3e, pr876-85dd5295, pr876-87d1b86f, pr876-9c88207a, pr876-ae3c3aea, pr877-0004a12f, pr877-a2e3babd, pr878-05a13da5, pr878-06930fff, pr878-833ee1e9, pr878-fd9204e4, pr879-34ed8a92, pr879-95d03881, pr879-b30f67c0, pr880-0cf8657d, pr880-c1477e1c, pr880-f84b6e9b, pr881-54156fff, pr881-9e8cc3a1, pr882-deb9f255, pr883-528af263, pr883-5d95beeb, pr890-01fdf9e7.
- **The crew junction:** each removed folder kept only its `Content\Crew\MetaHumans` junction to the shared crew. The junction was unlinked without following it.
- **The shared crew is untouched:** `D:\dev\ss-fix\Content\Crew\MetaHumans` had 541 files before and after.

## 3. Packages of merged PRs, and the stale old main

- Windows-ce4566af 5.4 GB
- Windows-pr876-87d1b86f 5.6 GB
- Windows-pr877-0004a12f 5.4 GB
- Windows-pr877-a2e3babd 5.4 GB
- Windows-pr878-05a13da5 5.4 GB
- Windows-pr878-06930fff 5.4 GB
- Windows-pr878-833ee1e9 5.4 GB
- Windows-pr878-fd9204e4 5.4 GB
- Windows-pr881-9e8cc3a1 5.6 GB

## Kept, not touched

- Open-PR worktrees: #866, #870, #875, #885, #887, #888, #889, #891, #892.
- Open-PR packages: #889, both #891.
- Today's main packages: `Windows-b0ef20c3` and `Windows-a50d93d0`.
- `Shipping-88ddd68a-canary`, the Sentry folder, DerivedDataCache, Bean's Saved and C:\dev.

## Unsure: listed, not deleted

**Worktrees not tied to a PR number:**
- `friday-2479e9cf`, `hobie16-006967a0`, `moth-bd020230` (branch pc/moth-f7d54008), `wbisect`.
- `main-88ddd68a`, `main-dfe29020`: old-main worktrees, fully regenerable.

**Older worktrees of open PRs** (superseded heads):
- `pr866-549f77f3` / `pr866-8f521fb6`;
- `pr875-4991455d`, `-6fa6c97a`, `-f4a66a55` (`pr875-82b377e7` is the newest);
- `pr885-d5bab0b5`, `pr888-0345d784`, `pr887-2c3700d4` (#887's tree; #891 now carries it).

**Packages:**
- `Windows-a50d93d0`: today's earlier main, superseded by b0ef20c3.
- `Windows-pr891-2c3700d4-mb0ef20c3`: #891's older head.

**Other repo copies on D:** `D:\dev\sailing-sim-w6` (w6-les-pilot), `D:\dev\ss6` (clouds-wisps-storm), `D:\dev\ss-inputs` (older inputs checkout).

At 793 GB free none of these is needed now.
