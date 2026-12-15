# D13-R4 — acquisition starvation and continuity

Implementation candidate; exact-commit CI and live owner testing remain required.

## Reproduction and causes
At owner host #1920 and provider #170, inventory last accepted 65 seconds ago, zero failures, historical partial accepted, and an expired current receipt. Provider #170 and #171 serialize native capture with the atomic capturing flag in src/native/capture.cpp. Host workers for configuration, storage, wallet, Vault, pets and character locations independently competed for it. A neutral busy response consumed the attempt cadence, repeatedly aligning inventory/wallet 10-second claims. Historical provider health never established receipt freshness. A further path was global API automatic policy gating local visible demand; location reads also replaced valid evidence on busy and held acquisition pending during map-name HTTP. Configuration and location previously excluded one another before acquisition.

## Host changes
One FIFO gate covers existing native read workers and the explicit non-waiting render Fast Load action. It is outside owner mutexes; context and demand are revalidated after queueing. It never encompasses API I/O, SQLite writes or metadata. Busy deferral belongs to the existing cadence, with a one-second deadline. The normal 5/10/15/30-second intervals and receipt hard ages are unchanged; no old observation is restamped. Location metadata has its own bounded flight. Busy does not replace a location receipt. Provider flag and ABI remain unchanged. Existing identity, credential, period, contradiction, publication and admission fences remain authoritative.

## API policy ambiguity
The UI's Included datasets is not labeled API-only, although AutoRefreshPolicy describes API network admission. Preserve explicit dataset exclusions on demand-driven Live paths pending owner clarification; decouple the global API switch and API account availability from local demand. Explicit manual actions retain their existing meaning. Registry readiness and verified character/linked-account identity remain necessary. Legacy Vault ABI still requires qualified API expected-objective membership and progression permissions; independent Vault does not. API fallback and metadata retrieval remain governed by their existing policies.

## Diagnostics and qualification
Historical qualified result and accepted age remain distinct from latest host attempt and outcome, capture queue, host admission, active demand and current committed/published receipt. Continuity warning is not an incompatibility classification and is not a new source rejection. Actual field-level source remains selected by existing owner projections. Domain receipt absence is not proof that a particular API fallback exists. Inactive demand is not starvation.

Regression fixtures exercise original 65-second cadence and failure signature, repeated busy and recovery, synchronized FIFO contention across operations, nonblocking render admission, original expiration, continuous cycles, demand retirement/restoration, context replacement, policy independence and continuity presentation. Existing source reconciliation, independent API lane and gameplay/context fixtures remain in qualification. Live game timing and artifact verification are not established by source review alone.

## D14 follow-up within R4
Cooling previously entered HasCapability's blocked mask, suppressing current storage, wallet, pets, location and Vault receipts before their independent age expired. Build/equipment bodies already used suspension rather than cooling. HasCapability now expresses evidence eligibility, while CanAcquire and the existing final failure-policy Claim/Available gates enforce cooldown. Demand observation continues through cooldown; no receipt is restamped or extended. Suspension and shared layout failure still revoke eligibility, as do existing identity/period/context changes. Diagnostics use the same evidence mask; no separate build requested.
