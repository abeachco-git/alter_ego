# GW2 Live companion distribution (D10.4.1)

This is the current host contract. It supersedes independent publisher signing, policy bootstrap, revocation, epoch/revision/sequence and signed-manifest descriptions in the historical integration ledger. GitHub is the managed distribution trust boundary; explicitly chosen local code is a user trust decision. Neither a hash nor ABI negotiation authenticates a publisher. A DLL may execute code on mapping; never choose an untrusted DLL.

## Manual installation

In Alter Ego settings, expand GW2 Live and choose Open companion folder. The sole manual inbox is `<Alter Ego storage root>/live/GW2Live.dll`. Copy the compatible Windows x64 provider to this location, enable Live, choose Install local DLL, then restart the game. Replace the inbox DLL and repeat the import to select a development replacement; no rebuild of the host is needed for a supported ABI. The inbox is retained and never directly mapped. No search of other folders or arbitrary URLs. Removal deselects the installed version, not the inbox. Managed checks never silently replace a manual selection.

## Managed discovery and approval

D10.4.2's ordinary versioned release contract uses the fixed public repository `abeachco-git/live-releases`. Retrieve the bounded GitHub latest-release JSON, select exactly one uploaded `GW2Live.dll` and `GW2Live.dll.sha256`, and use only constructed official tag asset URLs and controlled GitHub HTTPS asset redirects. The sidecar is exactly the GNU sha256sum line (64 lowercase hex, two spaces, filename and LF). Validate native GitHub digests when present. Capture release ID, tag, binary/sidecar asset IDs, size and checksum; explicit approval precedes DLL transfer. Recheck the offer before and after transfer and current selection under the install lock. Changed offers require new approval. The checksum establishes integrity against GitHub metadata, not independent publisher authentication. Release notices are supplied by the release contract; the host downloads only the DLL and checksum.

## Local state and activation

Both sources stage immutable verified bytes in `live/installed` using `live/install-staging`. The SQLite `live/installation.sqlite` ledger retains selected/previous identities, enable preference and process selections by PID plus creation time. The manual identity uses the file digest; GitHub identity also includes release and DLL asset IDs. No signature policies or ordering floors. A new installation begins disabled. Old private signed-test state remains untouched under its original names and is not automatically trusted or migrated; explicitly import a known DLL again. Unrelated addon data is untouched. The initialization marker prevents a missing new ledger from being silently recreated. Restart selection and process leases protect mapped versions; rollback is an explicit selection of the exact previous binary.

The original protected absolute-path, no-reparse, restricted dependency and verification-to-mapping protections remain in the one loader. Preflight checks x64 PE/DLL header and section bounds. Negotiate the highest supported ABI, trying older supported minors only on explicit incompatible-ABI status; reject malformed responses, invalid capabilities/function ownership and initialization failures. Cooperative shutdown never forces unload. Missing/corrupt/incompatible binaries fail closed to API fallback; no independent publisher authentication is claimed.

Prepare local selection and activate independently of remote availability after core readiness. Automatic update discovery uses the existing approximately 20-second startup delay and retry scheduling; enable/disable may cancel an in-flight check and execute on the same worker. No autonomous worker is introduced. Existing process disable latches remain; a different running instance observes the persisted selection on its next management operation. No new polling. Game restart activates selected replacements.

## Qualification

Portable distribution, integrity, state and ABI tests and existing Windows module/lifecycle harness cover ordinary installation, explicit approval, changed offers, corruption, missing files, rollback, process identity/overlap, offline activation and cooperative shutdown. Exact candidate CI, artifact verification and independent lead audit are required; no public release or owner in-game acceptance is authorized here.
