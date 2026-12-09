# Running VI-SWAP on larp-based launchers (CNF larp / DelusionFix)

Status: **works** — the same `modswap.dll` that runs under Darner loads and hooks correctly under
larp-based launchers. Verified 2026-12-09 on DelusionFix v1.5.2 (larp 1.2.1 core), Windows.

## Why it works without changes

larp (and its forks) has a built-in native mod loader:

- loads every `.dll` / `.asi` from `<exe-dir>\mods`, `<larp-root>\mods` and `%LOCALAPPDATA%\larp\mods`
  (deduplicated by filename); `LARP_NO_MODS=1` disables it;
- the game image is the same Xbox build (SizeOfImage 0xb06d000), so the native handler scan,
  the script-thread hook (`GET_PLAYER_PED`) and the model-map offsets all match;
- no `DARNER_MODS` needed and no winmm proxy needed for a plain DLL mod.

Observed log after a larp launch (DelusionFix, mod in `bin\mods`):

```
modswap: game image at 00007FFCEA300000
modswap: native scan: 6821 handlers (table 6820)
modswap: hook installed at 00007FFCEE8013E0 -> 00007FFCEA230000
modswap: ready
```

## Install

1. Put `modswap.dll` in one of the larp mods folders, e.g. `<larp>\bin\mods` (DelusionFix:
   `E:\LARP\delusionfix\bin\mods`).
2. The mod keeps its state in `%LOCALAPPDATA%\darner\...` (config, command file, log).
   Launch the game with `LOCALAPPDATA` set to the same value the overlay uses, e.g.
   `set LOCALAPPDATA=E:\DSHWORK\nv\appdata`, or set `VISWAP_LOCALAPPDATA` for the overlay.
3. Start the launcher; `modswap.log` should end with `ready`.

## Runtime libraries for DelusionFix

DelusionFix expects the Agility SDK and SDL3 in `bin\`. If they are missing, `configure.cmd`
downloads them; for an offline setup these work:

| File | Where | SHA-256 |
|---|---|---|
| `bin\D3D12\D3D12Core.dll` | `larp-v1.2.1-windows-FULL.zip` → `Larp/bin/D3D12/` | (from the larp package) |
| `bin\D3D12\d3d12SDKLayers.dll` | same | |
| `bin\SDL3.dll` | `SDL3-3.4.0-win32-x64.zip` from libsdl-org | `fdb00563e2a17e7125681da0e8b06afcc7e0ef7ab73b7edcd8f2f7bd0ae73d3e` |

## Still to test on larp

- gameplay: load a save, switch target, wardrobe behaviour (the script-thread hook fired at `ready`,
  but no tick was observed before a save was loaded);
- the overlay (`overlay.exe`) under larp: it is a separate topmost window, should be runtime-agnostic;
- target-switch flow (save load required) and `restore Lucia`.

## Notes

- This is the same DLL as the Darner build; nothing was recompiled for larp.
- larp's own logging (`logs/play.log`) confirms the mod files were listed under `mods`.

(AI-assisted analysis of the test log.)
