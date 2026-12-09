# Independent single-piece wardrobe (no Menyoo needed)

Status: implemented in our own DLL (`modswap.dll`), built and installed; in-game verification is
the next step. The F9 panel's `局部换装` page uses this path directly - Menyoo is not required.

## How it works

The game's own single-item MetaPed pipeline is used, the same one other trainers call:

```
1. metaped_lookup_item(mp_type, item_hash)            check the item exists for this body type
2. metaped_validate_item_var(mp_type, hash, var)      validate the variation hash
   (on failure: metaped_get_variations -> first non-zero variation)
3. build_metaped_item_handle_12b(&h12, hash, mp_type, var)   build a 12-byte item handle
4. h12[0x0a] = 0x03                                   LOD mask fallback
5. request_metaped_handle_stream(&out, &h12, 0x1d, &zero16, &zero32, &zero32)
6. poll is_metaped_handle_loaded(&h12)
7. apply_metaped_item_direct(ped, &h12, mode=1, !mode=NULL, &zero32, &zero32)
   mode 1 = MERGE / additive stack: the item is added on top of what is worn,
   the ped's body is not stripped (mode 0 would clear everything - never used).
```

The whole sequence is driven from our mod's existing script-thread hook, four ticks per stage,
and every step is logged to `modswap.log` with the `wi:` prefix. The F9 overlay reads the last
`wi:` line and shows it in its footer.

## RVAs (GTA VI 1.0.2.1, image 0x0b06d000, build 6af783d4)

| function | RVA |
|---|---|
| get_metaped_type | 0x2799490 |
| get_ped_metaped_data | 0xFE83B0 |
| metaped_lookup_item | 0x65FB0 |
| metaped_validate_item_var | 0x3E47940 |
| metaped_get_variations | 0x3E46030 |
| build_metaped_item_handle_12b | 0x1A67930 |
| request_metaped_handle_stream | 0x7A0E80 |
| is_metaped_handle_loaded | 0x19E4DD0 |
| apply_metaped_item_direct | 0x19E4E60 |
| local_player_ped (global) | 0xAB56E38 |

The calling sequence and the argument layouts were reconstructed from the MIT-licensed x3Vice
project (Alexr03/x3Vice, `src/hook.rs`: `invoke_apply_metaped_item_ped`, `step_metaped_item_queue`,
`query_metaped_variations_native`), then re-implemented in C. No Menyoo code is used, and Menyoo
does not need to be installed.

## Item catalogue

- `wardrobe_catalog2.txt`: 9,987 game wardrobe items, columns:
  `hash  slot  slot_zh  gender  name_zh  name_en`.
- The F9 page keeps female-only items (`gender = F`) and groups them into 22 slots
  (hairstyles, shirts, T-shirts, tank tops, jackets, sweatshirts, pants, shorts, skirts,
  dresses, underwear, shoes, hats, masks, glasses, gloves, watches, bags, beards, moustaches,
  stubble, haircolour).
- Item hashes are the game's MetaPed item hashes (the same ones Menyoo's names.json lists).

## Known risk

Steps 1-7 call game functions directly. If the script-thread hook turns out not to be a safe
place for them, the fallback is to run the same sequence from a main-thread hook (the x3Vice
project calls it from its own game-thread tick). This is the first thing to check in-game: the
log tells which step it reaches (`wi: prepared`, `wi: apply ... -> 1`).

(AI-assisted implementation and documentation; sequence credited to the MIT-licensed x3Vice.)
