# Alter Ego

**Manage your Guild Wars 2 characters, builds, equipment, inventory and account progress without leaving the game.**

Alter Ego is an in-game addon for [Raidcore Nexus](https://raidcore.gg/Nexus). Whether you are gearing an alt, finding an item you already own, planning a new build or keeping track of weekly objectives, Alter Ego brings your account information and personal build library together in one interface.

You can link multiple Guild Wars 2 accounts and use the same saved loadouts across them.

> **Development preview:** This independent fork is under active development. A public DLL release and Nexus catalog listing are not yet available. Obtain a trusted preview build from the maintainer. Screenshots illustrate the interface and may differ from the current layout.

![Alter Ego - Characters](screenshots/characters-equipment.png)

## Getting started

**Requirements:** Guild Wars 2 on 64-bit Windows, [Raidcore Nexus](https://raidcore.gg/Nexus) (addon API v6), and a Guild Wars 2 API key for account features.

1. Install Nexus and obtain a trusted Alter Ego preview DLL from the maintainer. Check [GitHub Releases](https://github.com/abeachco-git/alter_ego/releases) for published downloads; the public seed archives are data, not the addon itself.
2. Place `AlterEgo.dll` in your Guild Wars 2 `addons` directory and load it through Nexus. Do not load multiple copies of Alter Ego at once, including the original addon.
3. Create an API key at the [Guild Wars 2 account website](https://account.guildwars2.com/applications).
4. Open Alter Ego's addon options in Nexus, enter your API key and link your account. You can link additional accounts here as well.
5. Open Alter Ego using its Nexus quick-access icon. Select a character in **Characters** to view its equipment and build. Use **Refresh** if you need to request updated data.

Automatic API refresh is enabled by default after a usable account key is linked. The first retrieval can take time; the addon caches retrieved information so it can be browsed while newer data is being requested.

<details>
<summary>Which API key permissions should I enable?</summary>

For full account functionality, enable:

| Permission | What it allows Alter Ego to retrieve |
| --- | --- |
| `account` | Account identity and profile |
| `characters` | Characters and their information |
| `builds` | Build and equipment templates |
| `inventories` | Inventory and equipment |
| `wallet` | Currency balances |
| `unlocks` | Wardrobe and other unlocks |
| `progression` | Achievements and account progress |
| `guilds` | Guild information and accessible storage |
| `tradingpost` | Trading Post delivery items |

API keys are stored locally in Windows Credential Manager and are not included in library exports. Only grant the permissions you are comfortable sharing; features that need missing permissions may be unavailable.

</details>

## Explore Alter Ego

### Characters

View your characters without logging into each one. Browse their build and equipment templates, traits, skills, gear, upgrades, infusions, gathering tools and appearance. Expand **Weapon Skills** to explore the equipped sets, select attunements or supported variants, and inspect conditional skill references. Click a skill marked with a circular arrow to preview its related flip or chain stages. These are reference previews, not live combat-state readings or equipment changes.

Sort and search your roster, personalize character portraits, and browse gathering tools, fishing equipment and Jade Bot upgrades. Explore recorded Ranger pets and Revenant stances; the Ranger pet browser tracks ownership from retrieved builds and manual entries, not a complete game unlock list. **Fast Load** is an optional shortcut for switching to eligible characters.

| Character Builds | Gathering Tools |
| --- | --- |
| [![Character Builds](screenshots/characters-build.png)](screenshots/characters-build.png) | [![Gathering Tools](screenshots/characters-tools.png)](screenshots/characters-tools.png) |

<details>
<summary>More character views: weapon skills and Ranger pets</summary>

| Conditional weapon skill preview | Ranger pet browser |
| --- | --- |
| [![Conditional weapon skill preview](screenshots/characters-weapon-skills.png)](screenshots/characters-weapon-skills.png) | [![Ranger pet browser](screenshots/characters-pets.png)](screenshots/characters-pets.png) |

</details>

### Library

Build a personal collection of reusable character configurations. Save a build or equipment configuration from a character, create your own from scratch, or import a supported community build.

| Library entry | What it is for |
| --- | --- |
| **Loadouts** | Complete configurations combining a build and equipment, with optional saved appearance. |
| **Components** | Reusable parts, such as trait lines, skills, weapons, armor, trinkets, runes, sigils, infusions, relics, aquatic equipment, pets or Revenant stances. |
| **Equipment Sets** | Groups of equipment components that can be shared between loadouts. |
| **Fashion** | Saved appearances that can be managed independently of combat equipment. |

For example, reuse the same armor and trinkets in a damage loadout and a support loadout, while keeping their traits, skills and weapons separate. Changes to shared components can affect the loadouts that reference them; create a separate copy when you want a variation instead. Customize individual equipment slots, including infusions, and review agony resistance and attribute totals for each land and underwater weapon setup. Save skins and dyes in the separate Fashion library.

Use **Library → Import from Link / URL** to import supported [Snow Crows](https://snowcrows.com/) or [MetaBattle](https://metabattle.com/) build URLs, Guild Wars 2 build or wardrobe chat links, or Alter Ego AE2 codes. Supported source builds can be checked for updates and reviewed before changing saved configurations.

| Loadouts | Components |
| --- | --- |
| [![Loadouts](screenshots/library-loadouts.png)](screenshots/library-loadouts.png) | [![Components](screenshots/library-components.png)](screenshots/library-components.png) |

<details>
<summary>More library views: equipment sets, customization, infusions and Fashion</summary>

| Equipment Sets | Equipment Customization |
| --- | --- |
| [![Equipment Sets](screenshots/library-equipment-sets.png)](screenshots/library-equipment-sets.png) | [![Equipment Customization](screenshots/equipment-customization.png)](screenshots/equipment-customization.png) |

| Loadout Components | Infusion Totals |
| --- | --- |
| [![Loadout Components](screenshots/library-loadout-components.png)](screenshots/library-loadout-components.png) | [![Infusion Totals](screenshots/library-infusion-totals.png)](screenshots/library-infusion-totals.png) |

**Fashion library — save skins and dyes independently of equipment**

[![Fashion library](screenshots/library-fashion.png)](screenshots/library-fashion.png)

</details>

### Compare

Compare a character against a saved loadout to identify differences in traits, skills, equipment, upgrades and infusions. Check which relevant items you already own and where they are located, then use the results as a guide while gearing your character. Unverified information is distinguished from confirmed differences.

Assign an **Expected Loadout** to a character to track the configuration you intend to use. The main Alter Ego quick-access icon can display a red exclamation mark when confirmed differences are detected. This optional indicator uses retrieved data, not a continuous live inspection of your equipment.

Compare helps you plan changes; it does not equip items or apply builds automatically.

![Compare](screenshots/compare.png)

### Inventory

Find items across your linked accounts without switching characters or opening every bank tab.

- Search character bags, equipped items, bank, shared inventory, material storage, Legendary Armory and accessible guild storage.
- Browse wallet balances and uncollected Trading Post deliveries.
- Switch between List, Groups and physical Inventory views. Browse bags with their recorded slot positions, or search and filter by storage, character, binding, rarity and other properties.
- Inspect quantities, exact reported item locations and available price estimates. Right-click an eligible character-owned item to use **Fast Load** and switch directly to its holder.
- Open Inventory directly from its separate Nexus quick-access shortcut, with the search field ready for use.

Trading Post estimates are based on available cached prices and do not guarantee a sale. An item being owned does not necessarily mean it can be transferred or equipped by another character.

| Find Items and Fast Load | Physical Inventory |
| --- | --- |
| [![Find Items and Fast Load](screenshots/inventory-item-locations.png)](screenshots/inventory-item-locations.png) | [![Physical Inventory](screenshots/inventory-physical.png)](screenshots/inventory-physical.png) |

<details>
<summary>Inventory filter controls</summary>

[![Inventory Filters](screenshots/inventory-filters.png)](screenshots/inventory-filters.png)

</details>

### Skins

Explore your wardrobe in list or grid view, find unlocked or missing skins, inspect collection progress and keep a shopping list of skins you want to acquire. The item-to-skin catalog matches multiple eligible acquisition items to the same skin and compares available Trading Post listings to find the cheapest known option. Search and filter by armor weight, weapon type, rarity and ownership; inspect available vendor links and cached acquisition prices.

Native in-game appearance preview is available when the optional compatible [Pie UI](https://github.com/PieOrCake/pie_ui) integration is present.

| Skin Browser | Shopping List |
| --- | --- |
| [![Skin Browser](screenshots/skins-browser.png)](screenshots/skins-browser.png) | [![Shopping List](screenshots/skins-shopping.png)](screenshots/skins-shopping.png) |

### Wizard's Vault, Clears and Achievements

Keep track of your objectives and recurring content:

- **Wizard's Vault:** View daily, weekly and special objectives, reset countdowns, suggested locations, copyable waypoint links and event timers for supported objectives.
- **Clears:** Track daily fractals, raid bounties, weekly strikes and raid encounters. Preview upcoming fractal and raid bounty rotations; forecasts are marked unverified until confirmed. Both Clears and Vault support collapsible sections, completion filters and adjustable section layouts.
- **Achievements:** Search achievements, review saved progress, tier and objective details, earned and remaining achievement points, rewards and category counts. Filter goals and pin them to a compact tracker.

| Wizard's Vault | Clears |
| --- | --- |
| [![Wizard's Vault](screenshots/wizards-vault.png)](screenshots/wizards-vault.png) | [![Clears](screenshots/clears.png)](screenshots/clears.png) |

![Achievements](screenshots/achievements.png)

### Statistics

Discover more about your account and how you play, either for one linked account or across all linked accounts.

- Find your oldest characters and upcoming character birthdays.
- Compare playtime, deaths and deaths per hour, with sortable character statistics and profession summaries.
- Review bag and template capacity, crafting disciplines, race and gender distribution.
- Browse available account profile, progression, storage, armory and collection statistics.

Character statistics describe the known current roster. Account lifetime playtime is reported separately where available. Information that has not been retrieved or verified is shown as unknown rather than treated as zero.


| Character and Account Statistics | Profession Statistics |
| --- | --- |
| [![Character and Account Statistics](screenshots/statistics-overview.png)](screenshots/statistics-overview.png) | [![Profession Statistics](screenshots/statistics-professions.png)](screenshots/statistics-professions.png) |

## Everyday use

| I want to… | Where to start |
| --- | --- |
| Gear a new character | Import or create a Library loadout, then open Compare. |
| Check whether my equipment matches my intended build | Assign an Expected Loadout and review Compare. |
| Find an item I already own | Open Inventory and search for the item. |
| Complete my daily or weekly objectives | Open Wizard's Vault or Clears. |
| Work toward a long-term achievement | Find it in Achievements and pin it to the tracker. |
| Find my most-played character or next birthday | Open Statistics. |

Use the shared dropdowns, search and filter controls to tailor each view. Right-click supported items, skills, skins and other game entities for contextual actions, including copying names or in-game chat links, finding items, comparing loadouts and editing saved records. Back and Forward help you return to previous views. You can also share supported build configurations through clipboard codes and portable Library exports.

## Settings and customization

Open Alter Ego's options in Nexus to:

- Manage linked accounts and automatic refresh, including which datasets are refreshed.
- Configure the main and Inventory shortcuts, keybinds and the optional loadout mismatch indicator.
- Adjust window transparency, fonts, character list preferences and Fast Load.
- Maintain cached data, inspect refresh diagnostics and view addon licenses.

Manual refresh remains available when automatic refresh is disabled. API data may lag behind changes made in-game.

Optional Nexus event integrations include **Events: Chat** for chat link detection and **Events: Alerts** for skin unlock and achievement completion notifications.

<details>
<summary>Custom portraits and fonts</summary>

Place a PNG or JPEG named exactly after your character (for example, `My Ranger.png`) in `<GW2>/addons/AlterEgo/portraits/` and reselect the character. Rename the file yourself if your character is renamed. Characters with identical names share a portrait.

For custom fonts, place a `.ttf` file in `<GW2>/addons/AlterEgo/fonts/` and select it in Nexus options.

</details>

## Your data and backups

Alter Ego stores its local data in an `AlterEgo/` folder beside the DLL, normally `<GW2>/addons/AlterEgo/`. Your saved Library and preferences are separate from the rebuildable API caches.

- Use **Library → Export** to back up selected library records, preferences and custom assets. Use **Library → Import** to restore supported backups or import supported original Alter Ego v2 exports.
- Portable backups exclude credentials, linked account registry records and rebuildable caches. Relink your accounts on a new installation.
- Use **Storage & Cache** in Nexus options to maintain disposable caches without deleting your saved Library or preferences.
- For a full local backup, unload Alter Ego and copy its entire data folder. API keys remain separate in Windows Credential Manager.

### Optional: preload public game data

A public seed can save initial API retrieval time by supplying reference information such as items, skills, traits, skins and achievements. It contains no account or character data and is not required to use Alter Ego.

Development builds containing hybrid seed support provide **Nexus > Alter Ego > Public reference catalogs**:

- Standard (default) retains the base catalog; Full additionally contains the 20 optional public catalog groups. Changing profile does not download or delete anything.
- Automatic bootstrap defaults on and attempts the selected profile only when creating a new public database or explicitly resetting the public cache. An existing healthy cache is not periodically replaced.
- Use **Download seed** to prepare the selected profile or **Import local seed** to select a ZIP or SQLite file. A successful staging operation is applied at the next addon startup; restart the game to merge it. Cancel a running preparation without replacing an already prepared candidate.
- Downloads use the official [Standard](https://github.com/abeachco-git/alter_ego/releases/download/public-seed-v1/public-seed-standard.zip) and [Full](https://github.com/abeachco-git/alter_ego/releases/download/public-seed-v1/public-seed-full.zip) assets. New archives contain `public.db` and `public.db.sha256`; HTTPS and SHA-256 protect transport and integrity, not independent publisher authentication.

Offline legacy installation remains supported: with the game closed, extract `public.db` (and its checksum if supplied) to `<GW2>/addons/AlterEgo/public-seed/`. Start the game. Historical database-only ZIPs or standalone SQLite files remain acceptable local inputs after validation. The original file selected in the settings picker is never removed. The legacy startup file is consumed only after successful import; a rejected file is retained for inspection under a rejected name where possible.

Seed admission preserves fresher and local-only records, keeps acquisition timestamps and never replaces normal ArenaNet refresh. Failed preparation/import falls back to normal retrieval; no API key is required for public seed use. A successful import cleans the managed stage rather than retaining a duplicate database. Live host acceptance and production publication status are tracked separately in [development status](docs/development-status.md).

**Upgrading:** Back up your data before installing a preview build. Older incompatible experimental databases are not migrated automatically; use supported portable exports for moving your saved Library. Incompatible local databases are preserved rather than silently overwritten.

See [Privacy](PRIVACY.md) for how data and credentials are handled.

## What to expect

Alter Ego is a companion for browsing, planning and tracking, not a system for automatically playing the game.

- Account information depends on API permissions, service availability and retrieval freshness. Some collection and progression information may be unavailable. Unobserved Ranger pets are not necessarily locked.
- Skill references and price estimates depend on available source data; unresolved information is not guaranteed to be complete.
- Fast Load uses a version-sensitive game integration and depends on verified character ownership and compatibility with the current game client.
- The legacy one-time online build-sharing relay is disabled. Ordinary chat links, supported AE2 codes and portable Library exports remain available.
- Preview builds may have bugs or incomplete features; report problems with the addon version and steps to reproduce.

**Artwork and memory usage:** Nexus manages loaded artwork textures and retains them until Guild Wars 2 is closed. Extended browsing of items, skins and other artwork may gradually increase graphics memory usage. Restarting the game releases these resources. Locally cached artwork is preserved for faster loading in subsequent sessions.

## Help and development

When reporting an issue, include the addon version, the affected feature and steps to reproduce it. Do not share API keys or private account exports publicly.

See [Contributing](CONTRIBUTING.md) for development guidance, [Security](SECURITY.md) for private vulnerability reports, and [Changelog](CHANGELOG.md) for release changes.

## Credits

Alter Ego is an independently maintained fork of [PieOrCake's original Alter Ego addon](https://github.com/PieOrCake/alter_ego).

Special thanks to PieOrCake for the original addon and foundational character, build and sharing features; Raidcore for Nexus; ArenaNet for Guild Wars 2 and its API; Guild Wars 2 Wiki contributors; Snow Crows and MetaBattle; and the open-source contributors whose libraries and tools make this project possible.

Development is AI-assisted.

## License

Alter Ego's source code is licensed under the [MIT License](LICENSE).

See [Third-Party Notices](THIRD_PARTY_NOTICES.txt) for bundled dependencies, artwork and applicable third-party content licenses.

Alter Ego is an unofficial fan project and is not affiliated with or endorsed by ArenaNet, NCSOFT or Raidcore.

## Comparison report

[Original vs. Forked — December 4, 2026 (PDF)](docs/alter-ego-comparison-2026-12-04.pdf)
