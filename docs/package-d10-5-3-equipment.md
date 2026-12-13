# D10.5.3 — equipment admission correction checkpoint

Status: source candidate; qualification and independent acceptance pending.

Owner report: terrestrial Set II spear was removed correctly but disappeared after re-equipping until retrieved API reconciliation.

F1: Public weapon metadata uses Harpoon for spear (Yassith's Impaler 108468, public item data at https://en.gw2treasures.com/item/108468). ArenaNet confirms shared terrestrial/aquatic spear use in https://www.guildwars2.com/en/news/straight-to-the-point-a-primer-on-spears-in-janthir-wilds/. The previous host environment predicate incorrectly rejected Harpoon on land and Spear underwater. Occupied projection requires definition and weapon eligibility; explicit empty does not. Correct shared physical canonicalization and hand/environment matching; keep Speargun and Trident aquatic-only. No item-specific production exception.

F2: Add synthetic Engineer dual-pistol and Harpoon spear projection, receipt admission, explicit empty, same item re-equip, stale retrieved overlay, replacement and negative cases. These are test fixtures, not captured private evidence. Durable transition and contradiction retirement review remains outstanding.

F3: Existing comparison overlay rejects fallback for any contradicted equipment body; review slot-specific protection and exact selection separately before changing. F4: audit metadata recovery and other positions. Do not claim closure or owner acceptance. D10.5.1 cadence and D10.5.2 comparison/health remain separate. No provider, ABI, polling, distribution or publication changes in this checkpoint.
