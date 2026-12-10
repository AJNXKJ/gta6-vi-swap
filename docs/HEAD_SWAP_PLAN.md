# Own implementation: keep Lucia, swap the head/body look (research notes)

Goal: Lucia keeps her character (phone, missions, wardrobe, shops), but wears another adult's
head / hair / eyes / teeth / skin / body parts, so her own clothes, mask and glasses still fit.
This is the route Modmee (GPL-3.0) and Z-ROX use; our model-map swap cannot support those clothes.

## What Modmee actually does (read from its GPL sources)

Natives used (names in its `nat::` table):

```
APPLY_INVENTORY_ITEM_TO_PED(ped, id.first, id.second, false) -> bool
FORCE_APPLY_OUTFIT_FROM_COLL(collection, 0, ped, 0) -> bool
FORCE_APPLY_OUTFIT_AND_OV_FROM_COLL(collection, 0, ped, 0, 0, 0) -> bool
```

Key functions in its source (plugin.cpp):
- `apply_request(ped, id)` - one appearance item (a pair of ids) onto the ped
- `coll_force_apply(...)` / `coll_force_apply_plain(...)` - force-apply a clothing collection
- `src_head_from(items)` - picks the donor's head item; heads are identified with the
  generated table `zt::HEADS` (from Z-ROX appearance data), fallback hash 0xda41b1ae
- `dress(...)`, `frame_apply(...)` - hooks/callbacks that re-apply after the game dresses the ped
- `other_look.inc`, `bodyswap.inc` - donor look reading (spawns a hidden copy 10 m below,
  reads its worn items, deletes it) and the other-sex body handling

Data:
- `zrox_tables.hpp` (631 KB, generated from Z-ROX trainer data, GPL): item categories, heads,
  bodies, bare layers, appearances per item
- `wardrobe.inc` (generated from VISE wardrobe catalogue, MIT/derived from Kerosene)
- Kerosene's `research/wardrobe/metaped_categories.txt` (MIT) can also be used to classify items

## Our plan for modswap (C, no external dependency)

1. **Donor look as an item list**
   - call the game's default-look helper for the donor model (vicki-mod RVAs:
     `DEFAULT_LOOK = 0x05b56080`, `LOAD_LOOK = 0x05bafa20`), reading the same appearance
     struct we already decode in our diagnostics; or spawn a hidden copy like Modmee does.
2. **Classify items**
   - keep only head/hair/eyes/teeth/skin/body items, using Kerosene's MIT category data
     (`metaped_categories.txt`) or item tags from `metaped_lookup_item` (RVA 0x65FB0) -
     our current item pipeline already validates items with it.
3. **Apply**
   - `APPLY_INVENTORY_ITEM_TO_PED` (native 0x33E80177B03DA5B6) with the item id pair, exactly
     like our existing outfit-task path already does for full outfits; or force-apply a collection.
4. **Re-apply when the game dresses her**
   - hook the two dress sites we already hook in research builds (APPLY_OUTFIT 0x2778520,
     BUILD_PED 0xdc3fb0) and re-apply the donor head/body items afterwards.
5. **Keep the rest of Lucia**
   - never change her model, def or inventory -> phone, missions, shops and her wardrobe stay hers;
   - the existing single-piece wardrobe feature can stay as an addition.

## Licensing

Modmee is GPL-3.0, Z-ROX data is GPL-3.0, Kerosene is MIT. If code or tables are taken from
them, modswap becomes GPL-3.0-or-later with credit: "Modmee character editor (GPL-3.0),",
"Z-ROX (KLVS)", "Kerosene (MIT)". Re-implementing the same behaviour from public sources is fine
with the same credit.

(AI-assisted research notes, 2026-12-10; behaviour read from the public GPL sources.)

## Exact native table and call order (read from the GPL source, no data capture needed)

All of these are in Modmee's `nat::` table (native hashes, argument comments):

```
PLAYER_PED_ID                     0x6471F11FF69D8A77  () -> Ped
GET_ENTITY_MODEL                  0x6DEF2C9A2589560C  (Ped) -> u64
REQUEST_MODEL                     0x9DB903CF05D701C5  (u64)
HAS_MODEL_LOADED                  0x622A2E49ED7C4747  (u64) -> b
REQUEST_OUTFIT_COLLECTION         0xF3C87E2F9F2FF6B1  () -> u32
COPY_PED_OUTFIT_TO_COLLECTION     0xB50C7619AE6B8700  (Ped, u32) -> b
INSERT_OUTFIT_COLLECTION_ITEM     0x702229C7017811F7  (u32, u64 pair) -> b
FORCE_APPLY_OUTFIT_FROM_COLL      0x445E49C55E96BD9E  (u32, u64 0, Ped, u32 0) -> b
FORCE_APPLY_OUTFIT_AND_OV_FROM_COLL 0xE8D8030504D180D3 (u32,0,Ped,0,0,0) -> b
RELEASE_OUTFIT_COLLECTION         0x8D7FC24751107432  (u32)
GET_APPEARANCE_OF_OUTFIT_COLLECTION 0xAFA09F8BEEEE7FB7 (u32) -> 2 slots
HAS_OUTFIT_REQUEST_LOADED         0xFCB8DFE9665755DB  (u64,u64) -> b
APPLY_INVENTORY_ITEM_TO_PED       0x33E80177B03DA5B6  (Ped,u64,u64,b) -> b
COPY_APPEARANCE_OF_PED_TO_COLL    0xC4A66B60B1AB2291  (Ped,u32) -> b
CREATE_PED_OUTFIT_VARIANT         0x84FAC91ED5FE7B56  (14 cells) -> u64 async task
```

Game internals (RVAs, first bytes verified before use, from Modmee / Z-ROX):

```
S_PED_OUTFIT_LIST   0x00FB4C70  (u64 model hash) -> list {u32 count @+4, u64 array @+8}, 0x20 per entry
S_PED_OUTFIT_ID     0x0075E940  (IdOut* out, u32 model_id, u32 outfit)
S_PED_OUTFIT_LOADED 0x0032AC60  (u32 model_id, const IdOut*, u32) -> u8
S_MODEL_REQUEST     0x007A0F90  (u16* word, u32* model_id, IdOut*, u32* zero, flags, 1, 1, Zero16*)
S_ARCHETYPE_FROM_HASH 0x000BF810 (u64 hash, u32* id, 0) -> archetype ptr
```

Call order Modmee uses for "a look on Lucia":

1. Read the donor model's outfit list (`model_outfits`), pick the default/outfit entry.
2. `model_outfit_id(model_id, outfit)` -> IdOut; wait `model_outfit_loaded`.
3. Spawn a hidden copy dressed with that outfit (`CREATE_PED_OUTFIT_VARIANT`) 10 m below,
   read the copy's appearance items (the same appearance walk our lookdump uses), delete the copy.
4. Keep only head / hair / eyes / teeth / skin / body items (Z-ROX `zt::HEADS` and category tables;
   fallback head hash 0xda41b1ae).
5. Build a collection: `REQUEST_OUTFIT_COLLECTION` -> `COPY_PED_OUTFIT_TO_COLLECTION(player)` ->
   `INSERT_OUTFIT_COLLECTION_ITEM(c, (variant<<32)|item)` for each kept donor item.
6. `FORCE_APPLY_OUTFIT_FROM_COLL(c, 0, player, 0)` -> release collection.
7. Re-apply after the game dresses the ped (hook 0x2778520 / 0xdc3fb0 like our research build),
   and never touch the model or the def, so phone / missions / shops stay Lucia's.

The helper we already have in modswap: the native call path, the collection path and the
single-item pipeline; missing parts are (a) the model outfit request (S_PED_OUTFIT_*),
(b) the hidden-copy spawn/read/delete, (c) item classification by Z-ROX tables.

(AI-assisted notes; sequence read from the GPL-3.0 sources of Modmee and Z-ROX/MIT Kerosene.)
