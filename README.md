# VI-SWAP

> ## ⚠ 维护者建议：先不要下载本项目
>
> 这个 mod 仍在开发/验证中，**不建议现在下载使用**。
>
> 想要玩角色替换/编辑，推荐改用：
>
> - **[Modmee](https://github.com/Modmee/modmee-character-editor)** —— 功能完整的角色编辑器（含中文汉化版：见本仓库 Releases）
> - **[Modmee 中文汉化版（AI 机翻）](https://github.com/AJNXKJ/gta6-vi-swap/releases/tag/modmee-ai-zh-0.37.1-r2.1)** —— 功能完整，界面简体中文
> - **[protagonist-swap](https://github.com/Sweet-Victory/protagonist-swap-mod)** —— 完整的角色替换 mod（支持 312 个剧情角色）
>
> 本项目代码仅作技术研究保留。

Play as Vicki/Mandy in GTA VI (PC, Darner / larp) while keeping **Lucia's identity**: her name,
phone calls and story progression stay hers - only the body model is swapped.

## Order of operations (important)

```
1. Load the save - the character must still be Lucia (phone and name are hers).
2. F9 -> target Vicki or Mandy -> 立即应用一次 (a save reload applies the model).
3. F9 -> 局部换装 > to put on ONE clothing piece (female catalogue, 22 slots).
   Enter applies, Esc goes back. The footer shows the last result.
4. Optional: use WorldSmith or Menyoo for other features (weather, vehicles, menu).
   Do NOT use their model/skin swap: that changes the player identity and the phone
   becomes Vicky's/Mandy's.
```

## Known behaviour

- **Lucia phone and story still work** - that is the point of the model swap.
- **Slow response (about 0.5-1.5 s per piece)**: the game streams the garment handle first;
  a lower frame rate makes it slower. Command polling is 60 ticks.
- **The F9 panel takes over the keyboard while it is open**: arrows, Enter/Insert, Home/End,
  PgUp/PgDn and Esc go to the panel; other keys pass through. Press F9 to hide it.
- Lucia-exclusive garments may still fail to render on the swapped body (assets are bound
  to Lucia's model). Generic female clothing works.
- Male-only items are filtered out; the catalogue ships with the release.

Credits: [docs/CREDITS.md](docs/CREDITS.md). Independent wardrobe notes:
[docs/INDEPENDENT_WARDROBE.md](docs/INDEPENDENT_WARDROBE.md). Menyoo notes:
[docs/MENYOO_WORKFLOW.md](docs/MENYOO_WORKFLOW.md).
## Independent single-piece wardrobe (F9 > 局部换装)

The F9 panel now has a layered menu with a female-only clothing browser (9,987 game wardrobe
items in 22 slots). Applying a piece uses the game MetaPed pipeline from our own DLL - Menyoo,
x3Vice or any other trainer is not required. See [docs/INDEPENDENT_WARDROBE.md](docs/INDEPENDENT_WARDROBE.md).
# VI-SWAP — runtime appearance swap for GTA VI on Darner

Runtime-only character appearance swap (Lucia -> Mandy / Vicki) for GTA VI on Windows via Darner.
No game-file or .rpf changes: a small DLL rewrites the game's hash -> model-id map in memory, and an overlay drives it in-game.

## Requirements
- **Darner v2026.12.08.01 or newer** (tested).
- `DARNER_MODS=1` set before launch — the mods folder is opt-in in that Darner build.
  The bundled `.cmd` launchers set it for you.
- Mods folder: `%LOCALAPPDATA%\darner\mods` (Darner's home). Put `modswap.dll` there; keep `TEMP` writable for the sandboxed title.

## Files
| File | What it is |
|---|---|
| `modswap.dll` | the mod: model-map redirect + clothing layer + command file |
| `overlay.exe` | in-game overlay (transparent topmost window, no game hooks) |
| `启动界面.cmd` / `一键启动(游戏+界面).cmd` | launchers (start overlay and/or game) |
| `modswap.c`, `overlay.c` | sources |

- **Menyoo DX12** (clothing/hair only): see [docs/MENYOO_WORKFLOW.md](docs/MENYOO_WORKFLOW.md) for the tested model-swap-first order and the known limits.

## Runtimes

Tested on **Darner** (v2026.12.08.01) and on **larp-based launchers** (DelusionFix v1.5.2 / larp 1.2.1 core). The same DLL loads under larp from its `mods` folders - see [docs/LARP_COMPATIBILITY.md](docs/LARP_COMPATIBILITY.md).

## What it does
- Redirects Lucia's model entry to Mandy / Vicki; story identity (name, scripts, phone) is kept.
- Clothing layer: requests the target character's default outfit through the game's own task natives
  (`REQUEST_OUTFIT_FROM_PED` -> `APPLY_INVENTORY_ITEM_TO_PED`) and re-applies it on a timer,
  so the script re-dress does not undo the swap. Mandy default `efe7506b` (kit `8241e9c0`), Vicki default `c9754acf` (kit `eff6b078`).
  Outfit lists: Mandy 9, Vicki 15.
- Overlay: F9 show/hide, PgUp/PgDn select, Home/End change, Enter/Ins run. Target switch, loop on/off + interval,
  outfit picker, restore-Lucia entry. Its keys are swallowed by a low-level keyboard hook while visible.

## Known issues
- **Lucia's model can render incorrectly in some scenes** after swapping or restoring; a proper fix is planned.
  Use the restore entry as a safety valve.
- **Changing the target requires one save load** (the model map is rebuilt on load).
- **Accessories (bandana / glasses) and the in-game wardrobe cannot be used while swapped**: the clothing layer
  forces the target's full outfit, which covers the accessory slots. Restore Lucia for those.
- Wearing the other character's clothes from the wardrobe breaks the head (cross-model items) — use the outfit list instead.
- New Darner builds may show horizontal stripes in distant ray-traced shadows; that is a Darner rendering issue, not this mod.

## Build
```
zig cc -target x86_64-windows-gnu -shared -O2 -o modswap.dll modswap.c
zig cc -target x86_64-windows-gnu -O2 -o overlay.exe overlay.c -Wl,--subsystem,windows -luser32 -lgdi32 -lshell32
```

## Credits
- Entry-redirect idea: **smokingonthatgeorgebush** ([larp-model-swap](https://github.com/smokingonthatgeorgebush/larp-model-swap)) — many thanks.
- Native/task direction: **nvianin**; runtime notes: **ZiZc3** (VI-Patch).
- Script-spawn machinery and trainer reference: **worldsmith by worldsmithh** (GPL-3.0-or-later).
- Outfit/hair data cross-check: VI-Patch community PR #212.

## License
GPL-3.0-or-later. Scriptspawn/outfit/task code is ported from worldsmith by worldsmithh (GPL-3.0-or-later).

(AI-assisted development and summary of the test log.)
