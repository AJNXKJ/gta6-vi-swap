# Credits and borrowed sources

VI-SWAP stands on published work from the GTA VI modding community. Parts that were
re-implemented (not copied) are listed with the source they were studied from:

| Component | Source | License | What we took |
|---|---|---|---|
| Native-handler scan, script-thread hook, native calling convention | [worldsmith by worldsmithh](https://github.com/worldsmithh/WorldSmithTrainerVI) | GPL-3.0-or-later | re-implemented from its published source (see file header) |
| Single-piece wardrobe pipeline (lookup -> variant -> 12-byte handle -> stream -> apply) | [x3Vice by Alexr03](https://github.com/Alexr03/x3Vice) | MIT | call sequence and argument layouts, re-implemented in C (`docs/INDEPENDENT_WARDROBE.md`) |
| Outfit / appearance approach (MetaPed, collection API, skin layers) | [worldsmith](https://github.com/worldsmithh/WorldSmithTrainerVI) `core/src/outfit.rs` | GPL-3.0-or-later | reference for the outfit research, not shipped |
| `Lucia wears` appearance transplant and hook points | vicki-mod (GPL-3.0) | GPL-3.0 | hook RVAs and part lists used for research |
| Wardrobe / clothing catalogue (item hashes, slots, genders, names) | [Menyoo DX12 by joeplenty](https://github.com/joeplenty/menyoo-dx12) `names.json` | see its LICENSE | data catalogue source for `wardrobe_catalog2.txt` |
| Plugin API reference (`equip_wardrobe_item`) | Menyoo DX12 plugin SDK | see its LICENSE | used only by an optional bridge plugin, not needed |
| larp runtime and DelusionFix test environment | [larp](https://github.com/tyr0nsur/larp), DelusionFix | upstream licenses | compatibility testing only |

Chinese item-name translation (`name_zh`) is a term-by-term dictionary written for this project.

If you are an author of one of these projects and want the credit or the derived data changed
or removed, open an issue on this repository.

(AI-assisted implementation and documentation; credits are as complete as we could verify.)
