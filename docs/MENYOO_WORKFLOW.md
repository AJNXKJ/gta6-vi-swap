# VI-SWAP + Menyoo workflow: model swap first, clothes second

Tested 2026-12-09 on Windows with GTA VI 1.0.2.1 (Xbox image), Darner v2026.12.08.01,
VI-SWAP v0.2.0 and Menyoo DX12 v3.4.1. This is the **order that works** for playing as
Vicki/Mandy while keeping Lucia's identity (name, phone, scripts), and for changing clothes.

## Install

1. VI-SWAP: put `modswap.dll` into the Darner mods folder (`%LOCALAPPDATA%\darner\mods`),
   start the game with `DARNER_MODS=1` (the bundled launcher does this).
2. Menyoo: extract the release zip, copy `dxgi.dll` **as `MenyooDX12.dll`** into the same mods
   folder together with the `menyooStuff` folder (Menyoo's "mods folder mode").
   A community `rvas.json` (schema 38, e.g. from Alexr03/x3Vice) goes into
   `menyooStuff\rvas.json`; the modern Menyoo expects schema 52 and some clothing paths
   then hit missing MetaPed tables (see "Known limits").

## Order of operations

1. Load the save. The character must still be **Lucia** (name, phone, scripts).
2. Press **F9** (VI-SWAP panel) and pick **Vicki** or **Mandy**.
   If the game was already running, load a save again so the model swap takes effect.
   Phone, name and mission scripts stay Lucia's - that is the point of the model swap.
3. Press **F7** (Menyoo) and use it **only as a clothing editor**:
   - `Wardrobe & Outfits` -> hair, tops, pants, shoes, generic accessories: works on the
     swapped body and does not crash;
   - do **not** touch `Skin / Model Swap` ("变成最近的 NPC", "恢复原始角色"): those change
     the actual player identity, and the in-game phone becomes Vicky's/Mandy's.
4. To undo: F9 -> `恢复露西亚`, then reload the save.

## What works

- Vicki/Mandy body, face and hair with Lucia's name, phone calls and mission progression.
- Menyoo generic clothing: tops, shirts, jackets, pants, shoes and hairstyles render on the
  swapped body (tested: hairstyle, top, pants, no crash).

## Known limits (tested, not guesses)

- **Lucia-exclusive clothing and accessories do not render on Vicki/Mandy.** A face mask,
  glasses or Lucia's story outfits either stay invisible or break the draw. Those assets are
  bound to Lucia's body model; the swapped body has no drawable for them. This is an
  asset-level limit, not a menu setting.
- Menyoo's dress / body-detail browser crashes on our build: the community `rvas.json` is
  schema 38 and misses 51 MetaPed data-table offsets that Menyoo v3.4.1 (schema 52) expects
  (`0xC0000005`, rip in proxy code, after `METAPED_DETAIL_SCAN`). Menyoo is closed source,
  so those offsets cannot be filled from our side.
- `Apply Component Hash / ID` expects a single clothing component, and `Apply Outfit by
  Numeric ID / Hash` did not apply a story outfit ID (`0x00057ec3` = "Dress & Underwear
  (Lucia) #1" from Menyoo's names.json) on the swapped build - no visible change.
- x3Vice v0.4.1 (open source, MIT) crashes right after its menu opens under Darner: Darner's
  ported core changes some title code, so 44 of x3Vice's 644 signatures resolve wrong and a
  menu draw dereferences a bad pointer. It is designed for larp-based runners instead.

## If you want Lucia's own outfits on Mandy/Vicki

Runtime tricks are exhausted: outfit natives, wardrobe previews, inventory item insertion and
MetaPed collections all fail on the model boundary. The remaining road is asset-level porting
(re-binding Lucia's clothing drawables to the Vicki/Mandy skeleton) - a separate, much larger
project. Research notes: docs/CROSS_MODEL_CLOTHING_RESEARCH.md.

## Safety

- Back up saves (`F1 > PAGE > TOOLS > EXPORT SAVE` in Darner).
- Do not keep the F9 overlay focused while pressing F7; click the game window first if F7 does
  not react.
- If a trainer crashes the game, restart; game files are not modified by either tool.

(AI-assisted analysis of in-game tests; no game files were modified.)
