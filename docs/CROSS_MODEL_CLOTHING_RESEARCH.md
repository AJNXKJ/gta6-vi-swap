# Cross-model outfit switching research — GTA VI 1.0.2.1 (Darner, Windows)

**Goal:** play as Mandy / Vicky (face + body) while using Lucia's wardrobe outfits.

**Current status:** the model swap works; the wardrobe **preview** renders the target model in Lucia's outfit,
but pressing *wear* makes the body/head disappear (only clothes, teeth and eyes render).
This document records the data-layer and runtime findings so far. Help wanted (see the end).

Environment: game build 1.0.2.1, Darner v2026.12.08.01, custom DLL mod (model-map redirect + outfit natives).
All analysis below is read-only; only local test copies were changed.

## 1. Wardrobe catalogue (packs.rpf entry #5, offset 0x11CCB2000, 9,830,400 B PSIN)

- 23 structs / 28 typed blocks (header 16 B: type + size + 0xAA sentinel).
- Block #3: **19,827 × 88 B presets** (type 0xF795E8BA).
- Block #11-14: **17,741 × 184 B wearable states** (type 0x37E52277, four u64 murmur64 asset keys).
- Block #15 root 0x8DCB4CF5 (192 B) holds counts 19,827 and 1,425.
- **Presets carry no ped-def / model key.** The 64-bit model keys and the 2,716 archetype hashes appear
  zero times inside the 9.83 MB payload: the preset library is character-agnostic.

## 2. Archetype PSO (packs.rpf entry #90, offset 0x11D1FF000, 2,714 × 384 B)

Record layout: `+0x00 u64 model key`, `+0x08 u32 def-name joaat`.

| Character | Record | Offset | Model key | Def joaat |
|---|---|---|---|---|
| Lucia | 2019 | 0xBD4C0 | 0x6B13B6B43F959856 | 0xE472B687 |
| Mandy | 1219 | 0x724C0 | 0x95460BFDB3907738 | 0xD7C0CD0F |
| Vicky | 1363 | 0x7FCC0 | 0x63073D1EE4A0783A | 0x13EE48C8 |

## 3. Outfit-slot PSO (packs.rpf entry #54, offset 0x11CFBF000, root 0x890ACA98)

**Slot table**: 4,096 slots × 24 B, 2,716 occupied. Record:

```
+0x00 u32 def-name joaat
+0x04 u32 0
+0x08 u32 outfit count
+0x0C u32 outfit count (duplicate)
+0x10 u32 pool ref: low 12 bits = block index, bits 20+ = first entry index
+0x14 u32 (unknown)
```

Verified records (file offsets in the extracted payload):

| Character | Slot | File offset | Count | +0x10 | +0x14 |
|---|---|---|---|---|---|
| Lucia (0xE472B687) | 1672 | 0x9D10 | 272 (0x110) | 0x2E000003 | 0x6A |
| Vicky (0x13EE48C8) | 2253 | 0xD388 | 15 (0x0F) | 0x1C000003 | 0x96 |
| ig_lucia (0xAE2449EF) | 2543 | 0xEEB8 | 232 (0xE8) | 0xD0000003 | 0xA7 |
| Mandy (0xD7C0CD0F) | — | (not located by hash; count 9 reported in an earlier pass) | 9 | — | — |

**Arrays** (32 B per outfit entry: `u32 outfit hash, u32 kit hash, flags...`), base file offset 0x65200,
entry = `base + index*32`:

- Vicky slice @0x68A00: `c9754acf 060c8db5 ...`
- Lucia slice @0x6AE00: `4a2a516d ace45631 ...`
- ig_lucia slice @0x7F200
- Mandy slice @0x100F80: `efe7506b 8241e9c0 ...` (different array block)

=> Per-character compatibility is enumerated here: 272 / 9 / 232 / 15 outfits. Cross-model reuse would
mean pointing one archetype's record at another's slice (e.g. Vicky count=272, ref=0x2E000003).

## 4. Runtime observations (Darner, Windows)

Hooked two routines (thread-suspended live write, vicki-mod callhook style):

- `BUILD_PED` RVA `0x0DC3FB0`, prologue `41 57 41 56 41 54 56 57` — builds a dressed ped (used by the wardrobe preview).
- `APPLY_OUTFIT` RVA `0x2778520`, prologue `41 57 41 56 41 55 41 54` — dresses an existing ped (used by *wear*).

Same outfit (id `0x891CA1E3`, filed `0xBFBDBC96`):

```
BUILD_PED  struct: +00 id filed flags ff030404 0 | +10 data... (pointers + counts, the composed parts)
APPLY_OUTFIT struct: +00 id filed flags ff030404 0 | +10 0 0 0 0   <- extra part data missing
```

Injecting the BUILD_PED-shaped struct (0x80 bytes) at APPLY_OUTFIT time executed fine (no crash) but the
rendering stayed broken, i.e. APPLY_OUTFIT re-composes the look by itself instead of using the extra data.

## 5. Blockers

1. **Paged payload**: entry #54 declares **3,229,160 decoded bytes**, but `forge9 extract` yields only
   **1,179,648 B** (LSNS truncated). `forge9 replace` refuses the size mismatch, so a 24-byte in-place
   patch of the slot table is not possible without a full payload decoder.
2. **Runtime table is parsed, not mapped**: scanning 10.8 GB of the process memory for the raw 24-byte
   slot record / array pairs found nothing. Parsed structures exist (e.g. def entries around
   `0x17B808288` with hash + code ptr + counts + array ptrs), but the mapping to the slot table is not
   decoded and Vicky's def entry was not located.
3. The game's own appearance-request pipeline (create/fill/start/poll/apply, used by VI-Patch for Mandy's
   outfits) still feeds a per-def composition; we have not found a path that accepts a cross-def preset.

## 6. Help wanted

1. Has anyone decoded the **paged PSO storage** (entry declares more decoded bytes than extract returns,
   LSNS truncated)? Any docs or tooling for the remaining pages would unblock a 4-field data patch.
2. Has anyone reverse-engineered the **parsed runtime outfit registry** (def hash -> count / array ptrs),
   i.e. where the slot table lives after load?
3. Is there a native / request path that applies a preset **cross-def** (e.g. Lucia's outfit on the Vicky
   ped) without losing the body? VI-Patch PR #212 implements appearance requests for Mandy's own outfits;
   maybe that API can be fed a foreign preset.
4. Pointers to people who did GTA VI clothing work: ZiZc3 (VI-Patch), the forge9 author, Menyoo DX12 author.

## 7. Reproduction

```
forge9.exe --data-dir <f9data> list packs.rpf            # entry #5 (0x11CCB2000), #54 (0x11CFBF000), #90 (0x11D1FF000)
forge9.exe --data-dir <f9data> extract packs.rpf --select 54 -o ext54
forge9.exe --data-dir <f9data> psin packs.rpf 54 --structs
# slot records / arrays as listed above; hashes: 0xE472B687 (Lucia def), 0x13EE48C8 (Vicky def)
```

---

Research notes, 2026-12-09. AI-assisted analysis of a test log and game data; no game files are
distributed here. Thanks to smokingonthatgeorgebush (larp-model-swap), nvianin, ZiZc3 (VI-Patch)
and the worldsmith project.


## 8. Update (later the same day): data-file patch attempt

We patched the extracted entry #54 payload (1,179,648 B): Vicky slot record -> count 0x110,
pool ref 0x2E000003 (Lucia's slice, 272 outfits), and rebuilt the archive with
`forge9 repack packs.rpf -p 54=patched.bin -o patched.rpf --verify`.

`--verify` passed: "75959 entries checked, 1/1 intended changes confirmed, 87 moved with identical bytes,
0 unexpected difference(s)". The extracted payload is complete (18 x 64 KiB streams = 1,179,648 B;
forge9's "3,229,160 decoded bytes" figure does not match the resource streams).

**Result: the game crashes at startup with the repacked archive** (Breakpad minidump produced),
so a data-file patch of this PSO is not accepted by the runtime as-is. Original archive restored.
Next possible angles: understand the extra validation (or the 87 moved entries), or patch the parsed
runtime structure instead.

## 9. Update: collection API path (working pieces) and the kit namespace

We ported WorldSmith's single-item path (worldsmith by worldsmithh, GPL-3.0-or-later) into our DLL and
verified each stage on the script thread:

```
REQUEST_COLLECTION                0xF3C87E2F9F2FF6B1
COPY_PED_OUTFIT_TO_COLLECTION     0xB50C7619AE6B8700   (ped, collection)
INSERT_COLLECTION_ITEM            0x702229C7017811F7   (collection, kit | variant<<32)
RELEASE_COLLECTION                0x8D7FC24751107432
FETCH_COLLECTION (task)           0x7CB2C44217AD78A0
ADD_INVENTORY_ITEM_TO_PED (task)  0xCB938A84ADA7AA53   (ped, collection, 0, taskToken)
task token table: COLLECTION_TASK 0xAF22FD63D109E336
```

The whole chain runs (request -> copy -> insert -> fetch task -> add task -> release) and logs cleanly,
but `INSERT_COLLECTION_ITEM` refuses the ids we can currently produce:

- outfit kit hashes from the outfit-slot PSO (#54 arrays, e.g. `ace45631`) - refused;
- wardrobe catalogue preset name hashes (#5 presets, e.g. `6bc61a75`) - refused;
- inventory item hashes (inventory item def `+0x08`, e.g. `ac3f730f`) - refused.

So the insert wants the **appearance-part kit** ids (the ones the game's `KIT_DEF` at RVA `0x65FB0` knows
and the ones `garments()` reads out of a composed appearance), which are a separate namespace from
outfits, wardrobe presets and inventory items.

### Inventory enumeration (works, but not from the script thread)

Porting WorldSmith's `garage::items` works: `ped+0x9C` -> `inv_of(id)` at RVA `0x50AB0D0` -> container
`+0x10` -> groups (`+0x60` count, `+0x68` array, 400 B per group, 16 slots of 24 B + item ptr); item ptr
gives hash (`ptr+0x38` -> `+0x08`), parent (`ptr+0x30`) and slot (`ptr+0x40`). We dumped 120 items.
**Calling `inv_of` from the script thread wedged the script thread** (ticks stop). The game functions
WorldSmith calls run on its game/main thread via a dedicated dispatcher (`core/src/gamethread.rs`).

### Next steps

1. Port WorldSmith's main-thread dispatcher (a hook on the game's main thread) so `APPEARANCE`
   (`0x50A16E0`), `KIT_DEF` (`0x65FB0`) and `inv_of` (`0x50AB0D0`) can be called safely.
2. Read a composed appearance (`APPEARANCE` -> `+0x160` count, chunks at `+0x168`, 40 B items with
   kit/variant) for a Lucia ped (restore Lucia for one load), collecting the real kit list.
3. Copy the Vicky/Mandy ped's outfit into a collection, insert those kits, run fetch + add, and keep
   the body skin layers with WorldSmith's `mend_skin`/`refill` approach (skin layers are kits with the
   `0xFCEF23E3` body-part tag that the game removes when clothes change).
