# GW2 Live host integration — Package C (open)

Reference: reviewed Live release contract at 66939e848af4d50dfaa48f062262ab212148478f.
Owner authorizes benign host integration only. No production root, endpoint,
installation, game-memory capability or publication is authorized.

## First independently testable layer

- LiveReleasePolicy.h implements bounded canonical wire parsing, exact-byte
  digests using SeedChecksum, policy revision/epoch checks, release admission
  and explicit install/rollback/activation state transitions. No I/O.
- LiveReleaseCng.h verifies raw P-256 signatures with Windows CNG. The root
  must be supplied by independently provisioned trusted host configuration.
  No production root or synthetic root is built into Alter Ego.
- tests/live_release_policy.cpp contains independent OpenSSL-backend P-256
  signatures and public keys over synthetic data. Portable fixture-oracle
  tests are not signature qualification. Windows standalone tests use CNG.
- The public runtime does not yet consume this layer. No actual companion
  management or activation is implemented in this checkpoint.

## Outstanding implementation

Audit actual HTTP callers and extend the canonical transport with bounded
credential-free distribution origin/redirect policy; choose explicit binary
release discovery; authenticate immutable metadata before download promotion.
Reuse StoragePaths, AtomicFile and existing transactional storage, but require
an independent crash-consistent install/state design, cross-process lock,
process identity leases and handle-protected verification through mapping.
Persist policy bytes, signatures, watermarks and epoch transitions together.
The pure state types are internal adapter inputs, not independent proof of
persistent-state authenticity or of a valid process lease. Authenticate
current policy and selected bytes again on startup. Reuse CallbackLifetime,
RuntimeLifetime, BackgroundWorkers and LifecycleLog for lifecycle, and the
existing Settings controls. Ensure no production trust until separately
authorized. No hot swap, game capability, private source transfer or change
to ordinary host functionality.

Engineering and lead acceptance remain open: portable/Windows regression,
installation and recovery, reparse/TOCTOU qualification, restart-only
activation, revocation, resource measurements, Settings, and exact artifact
delivery. Owner-operated Nexus/game acceptance and production provisioning
remain separate. Do not begin Package D.
