# VI-SWAP — GTA VI (Xbox 1.0.2.1) runtime appearance swap for Darner

Runtime-only character appearance swap for GTA VI on Windows via Darner.  
No .rpf / game file changes: a small DLL rewrites the game's hash -> model-id map in memory.

## What it does
- Redirects Lucia's model entry to Mandy or Vicki (the player ped keeps the story identity).
- Adds the clothing layer: requests the target character's default outfit through the game's own task natives
  (`REQUEST_OUTFIT_FROM_PED` -> `APPLY_INVENTORY_ITEM_TO_PED`) and re-applies it on a timer so the script re-dress does not undo the swap.
- Overlay UI (`overlay.exe`): transparent topmost window, no game hooks. F9 to show/hide.
  PgUp/PgDn select, Home/End change, Enter/Ins run. Low-level keyboard hook swallows its own keys while visible.
- "Restore Lucia" entry puts the original model id back and turns the loops off.

## Known issues
- After swapping, Lucia's model may render incorrectly in some scenes / after restoring
  (streaming LODs of the original model); an optimization pass is planned.
- Changing target requires one save load (the map is rebuilt on load).
- Wearing the other character's clothes from the in-game wardrobe breaks the head (cross-model items).
  Use the outfit list / auto re-dress instead.

## Files
- `modswap.dll` — the Darner mod (C).
- `overlay.exe` — the overlay UI (C, GDI layered window).
- `modswap.c`, `overlay.c` — sources.
- `启动界面.cmd` — start the overlay.  `一键启动(游戏+界面).cmd` — start both.

## Build
```
zig cc -target x86_64-windows-gnu -shared -O2 -o modswap.dll modswap.c
zig cc -target x86_64-windows-gnu -O2 -o overlay.exe overlay.c -luser32 -lgdi32 -lshell32
```
Put `modswap.dll` into `%LOCALAPPDATA%\darner\mods\` (Darner loads every DLL there).
The mod reads/writes `%LOCALAPPDATA%\darner\modswap.cfg` and `.cmd` (commands from the overlay).

## Credits
- Entry-redirect idea: **smokingonthatgeorgebush** ([larp-model-swap](https://github.com/smokingonthatgeorgebush/larp-model-swap)) — many thanks.
- Native/task/PROTAG_A direction: **nvianin**, and **ZiZc3** (VI-Patch runtime notes).
- Script-spawn machinery and trainer reference: **worldsmith by worldsmithh** (GPL-3.0-or-later).

## License
GPL-3.0-or-later. The scriptspawn/outfit/task code is ported from worldsmith by worldsmithh (GPL-3.0-or-later).

(AI-assisted development and summary of the test log.)