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
