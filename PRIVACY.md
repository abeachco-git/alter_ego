# Privacy

Alter Ego runs locally inside Guild Wars 2 through Raidcore Nexus. Its account features use the ArenaNet API. This describes the current addon, not the privacy practices of Nexus, ArenaNet or external websites.

## Credentials and local data

- API keys are entered explicitly in Nexus addon options and stored in Windows Credential Manager. Authenticated API requests send the key as an HTTPS authorization header to `api.guildwars2.com`. The account registry stores account identifiers, display names and granted permissions separately. A pending credential-update marker contains the account identifier only, never the API key; interrupted updates require repair or unlink before authenticated requests resume.
- The local addon folder contains saved loadouts, Fashion, settings, login history, account and character metadata, retrieved equipment and inventory (including source appearance and material categories), wallet and uncollected delivery balances, guild data (including stash section capacity and coins), unlocks, progression, and cached reference material. Local SQLite databases and exports are not application-level encrypted.
- The addon reads local game identity and specialization information and uses a version-sensitive game-memory integration for character roster/location and explicit Fast Load. This is not a remote game-memory service.
- No dedicated analytics or automatic crash-report upload was identified in the reviewed addon request paths. Nexus, the game, Windows and remote services operate independently and may have their own diagnostics or logging.

## Network services

| Service | Purpose |
| --- | --- |
| ArenaNet API and render service | Key validation, account data, item metadata, prices and artwork |
| Guild Wars 2 Wiki and image hosts | Public reference information, search and artwork |
| Snow Crows and MetaBattle | Explicit build URL imports and source refreshes |
| Official GitHub releases and expected asset delivery hosts | Optional public ArenaNet and Wiki seed downloads |
| GitHub API, official `abeachco-git/live-releases` and expected GitHub release-asset host | GW2 Live release discovery and explicitly approved DLL download; no account credentials or gameplay data |

The legacy one-time build-sharing relay is disabled in this build. Its import and upload actions are unavailable; the addon does not contact that service for sharing. Clipboard build codes and portable library exports work locally. If a future build restores the relay, its privacy implications must be reviewed and disclosed.

An explicitly supplied local public seed is staged, validated offline and merged into the public reference cache at startup, preserving fresher valid local observations. Successful import consumes only the unchanged supplied file and removes the temporary stage; failure or cancellation preserves the user's supplied file (a completed legacy startup rejection may rename it for inspection). No persistent duplicate seed is retained. No credentials, account data, Trading Post quotes, local aliases or retry records are permitted in the candidate. Maintainer-published public seed archives are generated separately from the addon, using public game data without player credentials. Users may download and extract a seed manually; the original downloaded ZIP is not managed or deleted by the addon. The addon may independently download the selected ArenaNet Standard/Full archive and shared Wiki Reference archive for a missing owner, explicit public-cache reset, or manual request. HTTPS is restricted to the official GitHub repository and expected asset delivery hosts. GitHub receives ordinary connection/request metadata (including IP address and requested profile), not account API keys or character data. Automatic bootstrap can be disabled; no periodic client seed downloads occur. Local selection never uploads or deletes the user's original file.

Remote services may receive normal request metadata such as IP addresses and requested URLs or identifiers. Opening Wiki, GuildJen search or other source links in your browser is subject to that site's policies. GuildJen search is user-initiated and sends only the selected public name or objective text in the browser URL, without addon tracking parameters; Alter Ego does not retrieve GuildJen content.

GW2 Live is optional. Local companion import does not require a network request or upload. Managed discovery runs after the existing startup delay; only explicit approval permits DLL transfer. GitHub receives ordinary network request metadata. Local installation retains file hashes, selected/previous identities, enable preference and process selections. See [the current companion distribution contract](docs/live-companion-distribution.md).

## Your controls

Automatic API refresh defaults on for new settings and is configurable by dataset; it remains dormant until a previously validated linked account has a usable locally stored key. Explicit public requests and key validation remain available independently. Locally supplied public seed admission requires no network or API key; remote seed bootstrap is a separate public, keyless operation governed by its own setting. Unlinking an account removes its registry entry and attempts to remove its credential, but does not erase saved library records or all previously cached data. If credential deletion fails, remove the remaining entry in Windows Credential Manager. Revoke keys at [ArenaNet account management](https://account.guildwars2.com/applications) when they are no longer needed.

Library exports exclude API credentials, account registry links and rebuildable caches. Relink accounts after restoring to a new installation. Depending on your selected collections they can include personal build names, notes, character associations, account GUIDs and character creation/profession/race evidence, login timestamps, settings and custom portraits or fonts. Alter Ego portable Loadout packets can also contain source identity evidence; ordinary in-game build and wardrobe chat links do not contain it. Treat exported files and recovery backups as private unless you have reviewed their contents.

Use **Storage & Cache** in Nexus options to rebuild disposable data. Rebuilds can quarantine previous files under `backups/`; they are not secure deletion. To remove local data, unload the addon, preserve anything you want to keep, and remove the relevant addon files and remaining credentials. Revocation and deletion are separate actions.

For vulnerability reports, see [Security](SECURITY.md).

Public Wiki event timers may be refreshed automatically at startup or Vault entry when the Public catalogs automatic option is enabled and the selected timer snapshot is at least seven days old (failed attempts retry after 24 hours). A manual refresh is available. Requests contain only fixed public Wiki page URLs, not account data or API credentials; the normalized public schedule and freshness are stored locally in the rebuildable cache. Ordinary builds consume reviewed embedded Wiki fallback offline. Maintainer bulk Wiki acquisition uses separate restricted bot credentials, never player credentials, and runs on the independently authorized 30-day release cycle. Shopping does not request Wiki data; its existing Trading Post and account refresh policies remain independent.

API Activity in Nexus options uses session-only local counters grouped by fixed endpoint categories. It does not store raw URLs, credentials, account/character identifiers or response bodies, and does not transmit diagnostic data.
