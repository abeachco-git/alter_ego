# GW2 Live host integration — Package C (engineering accepted), Package D (open)

**Current distribution contract:** [D10.4.1 host distribution](live-companion-distribution.md). Earlier signing, publisher provisioning, signed policy and manifest descriptions in this ledger are historical; accepted gameplay and lifecycle evidence remains applicable.

Reference: reviewed Live release contract at 66939e848af4d50dfaa48f062262ab212148478f.
Package C established benign host integration. Package D is authorized for capability integration and residual corrections; Package E owns production provisioning and publication.

## Current source-selection correction (2026-12-13)

The owner supersedes older field-by-field read-only configuration fallback descriptions below. Exact admitted Live equipment bodies and supported Live build selections are authoritative; positive, explicit empty and unreported fields are not overwritten with retrieved values. Compatible exact-template API data remains appropriate for currently unsupported aquatic skills and template companions/contextual Revenant, or when an applicable Live body is absent. Supplemental build-link weapon IDs are not a functional build requirement or a reason for API supplementation or Live build invalidation; actual equipped weapons remain Equipment requirements. Source provenance remains visible. Existing API-only acquisition, retained conflict checks, public metadata and independently qualified capture/wardrobe export contracts are unchanged. Health reports actual unevaluated requirements rather than full-snapshot coverage when a verified difference exists. This is a source checkpoint; exact qualification and owner acceptance remain open.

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

## Dedicated release transport

The existing HttpClient unkeyed request and HttpSafety paths now admit a separate, explicitly requested Live asset policy. General external origin classification does not authorize release URLs. Fixed security-policy, binary-channel discovery, and immutable release paths have per-asset size caps. GitHub latest-release paths are not admitted. Redirects may enter a narrowly scoped GitHub release-asset HTTPS origin; no further CDN redirect, account headers, automatic origin auth or cookies. All inputs remain subject to exact signature and digest verification before use. No production request is scheduled. Actual CDN compatibility requires controlled qualification; no production endpoint exists.

**Accepted distribution contract:** the reserved mutable `binary-channel` tag contains only the signed manifest/signature pair, independently of `security-policy` and immutable `e<epoch>-s<sequence>` binary tags. GitHub latest-release semantics are not used. An inconsistent pair fails closed; re-fetch exact immutable manifest/signature and compare before staging. Actual endpoint provisioning and distribution qualification belong to Package E.

## Initial qualification

At 86b94804, [Windows lifecycle run 48804409492](https://github.com/abeachco-git/alter_ego/actions/runs/48804409492) compiled the production GCC/UCRT fixture and passed native CNG signature/state tests and the existing UCRT lifecycle job. Independent MSVC compilation rejected an implicit narrowing in the existing SHA-256 padding helper (C4244). Correct the zero-padding literals to uint8_t without suppressing warnings or changing digest semantics; repeat actual Windows qualification. No complete delivery gate is asserted.

## Durable trust ledger and process selection

StateStore uses Database::Connection, Transaction and Migrate with a distinct
optional AEL1 schema, FULL synchronization and DELETE journaling. Exact signed
policy bytes, signature, policy high watermark, epoch, release high watermark,
selected and previous identities commit together. An existing ledger must pass
schema and signature preflight; creation requires explicit trusted initial
metadata. Missing/corrupt state must not be silently reset by the adapter.
Re-authenticate saved policy against both the independently pinned floor and
the saved exact identity. No synthetic trust is embedded in runtime code.

Select validates the current signed policy and candidate bytes under a writer
transaction, requires a caller-supplied durable promotion/verification step,
then commits selected state. An interrupted callback or commit cannot authorize
an arbitrary historical rollback. Process records are immutable per PID and
creation identity, including absent selections, until confirmed process exit.
Removal and epoch transitions preserve process records for physical retention
but cannot authorize revoked or old-epoch activation. ProtectedVersions
enumerates selected/previous and process-lease identities; no automatic cleanup
yet. The actual Windows cross-process lock, directory promotion, path guard,
lease liveness proof and loader adapter remain required. Synthetic fixture
tests exercise real SQLite state transitions and reopen, not filesystem
promotion or power-loss qualification.

## Windows immutable filesystem boundary

LiveWindowsFiles provides an explicit fixed-NTFS-only adapter with an
exclusive cross-process file handle, no-delete ancestor directory handles,
reparse and final-path checks, single-link file identity, bounded reads and
same-volume unique staging. It uses CachePathGuard for classified paths,
StateStore for durable selection and SeedChecksum for exact bytes. New
files are created exclusively and flushed with FlushFileBuffers, staged
bytes checked, directories promoted without replacement and final bytes
checked before a ledger commit. Existing immutable directories can only
be reused if exact metadata/signature and DLL bytes agree. Unknown files
cause failure; cleanup is confined to known files in the operation's own
stage. No automatic cleanup of old versions or stale leases yet.

VersionLease retains read-only, write/delete-denying handles and guarded
directory ancestry; authentication against current policy precedes any
future mapping. Actual LoadLibraryExW continuity and dependency-search
qualification are still outstanding. StateStore's callback must run with
InstallLock held. Initial creation is allowed only with no state or prior
version/staging evidence and authenticated metadata. An externally deleted
entire trust root remains outside the replay-protection boundary. The
adapter does not claim power-loss atomicity of directory+DB promotion;
revalidate on startup and preserve previous verified selection for explicit
recovery. No automatic rollback. Windows tests cover immutable promotion,
reuse, exclusive lock rejection, process identity and held-file write/
delete/rename rejection, hardlink and unknown-file rejection. Actual
multi-process crash injection, reparse fixtures, mapping and lease cleanup
remain required.

## Filesystem qualification correction

The ledger checkpoint b31f6df9 passed all five workflows. At b31f864f, both actual Windows fixture runs failed during file-identity qualification (GCC exception `file_identity`; MSVC termination). The ordinary DLL and seed/dependency gates passed. [Failed lifecycle evidence](https://github.com/abeachco-git/alter_ego/actions/runs/48807750031). Distinguish handle query, final-path query and exact path mismatch; print fixture-only path diagnostics and accept the equivalent trailing-separator spelling only at a volume root. No reparse, hardlink, ordinary path or file-sharing checks are waived. Native mapping remains gated on the corrected filesystem tests.

The follow-up [Windows run 48810284655](https://github.com/abeachco-git/alter_ego/actions/runs/48810284655) located the mismatch precisely: the hosted test temporary directory was supplied through the 8.3 alias `C:\Users\RUNNER~1`, but the normalized handle identified `C:\Users\runneradmin`. The adapter intentionally rejects this alias. Expand the fixture's temporary-directory input with GetLongPathNameW before creating the controlled test files; when an alias was supplied, separately assert that the unexpanded path is rejected. Production checks are unchanged. Ordinary DLL and all other workflows passed; native filesystem qualification remains open pending rerun.

## Stale process-record retirement

StateStore can retire records in one writer transaction after affirmative
liveness proof. The Windows adapter queries a process handle with limited
query and synchronize rights, compares its creation FILETIME, then observes
its nonblocking signaled state. A recycled PID or confirmed exited process
can be retired; access denial, indeterminate creation identity and failed
wait retain the record. The installation owner must hold the external lock.
Tests check the actual current process and an intentionally mismatched
creation identity, plus portable state preservation on a negative proof.
Physical version deletion and actual multi-process crash/liveness evidence
are not yet qualified. The Windows lifecycle workflow now triggers on
changes to the companion regression source itself.

## Public C ABI negotiation

The exact reviewed public `include/gw2live.h` from Live commit
66939e848af4d50dfaa48f062262ab212148478f is synchronized without editing.
LiveInterface validates the negotiated ABI/info sizes, versions, reserved
fields, required function pointers, exact benign capability mask, and
signed product version/commit identity. Layout assertions protect the
Windows x64 calling contract. Standalone test-only function-table fixtures
exercise missing/incompatible discovery and malformed interface responses.
This is not proof of authentic mapping, module lifecycle, or any production
capability. The eventual loader must authenticate before calling discovery
and use a host admission lease. No private Live source or symbols copied. The initial ABI checkpoint passed native GCC but MSVC identified a fixture parameter shadowing a global fixture name (C4459); rename it, retain warnings-as-errors and rerun.

## Actual Windows module boundary (candidate)

The corrected filesystem and process-retirement checkpoint passed all three
jobs of [Windows lifecycle 48812205318](https://github.com/abeachco-git/alter_ego/actions/runs/48812205318).
ModuleOwner consumes the captured current-process selection under InstallLock,
re-authenticates signed policy/manifest/binary via CNG, retains protected
VersionLease handles through absolute-path LoadLibraryExW with system-only
dependency search, rejects preexisting mappings, verifies mapped path and
export/function ownership, and negotiates the reviewed ABI. Lifecycle-owner
control calls and runtime calls use separate canonical CallbackLifetime
gates. Runtime admission closes and drains before shutdown; BUSY permits a
retry, unknown results or uncertain initialization retain the module until
process exit, and no pointers survive unmapping. Revalidation closes runtime
admission when authenticated policy disallows the selected version.
The runtime owner must serialize lifecycle calls, retry BUSY on its worker
and explicitly drain before releasing its RuntimeLifetime slot.

The standalone Windows fixture is independently compiled from public ABI
test code, not the private companion. Ephemeral CNG keys sign exact fixture
bytes inside the test only. Native tests cover actual mapping/unmapping,
BUSY retry, absence, restart-only selection across child processes, pending
updates, revocation and stale lease retirement. Actual private benign DLL
interoperability, crash injection, concurrent request drainage, resource
measurements, reparse/TOCTOU tests and runtime/Settings integration remain
open. Actual module qualification requires passing CI; no production trust
or production activation is provisioned.

## Serialized management operations (candidate)

Manager composes the established Windows ledger, filesystem, module and
release transport rather than owning a new thread or network implementation.
Local activation is independent of update discovery. Provisioning must supply the root-pinned initial signed policy pair as well as the pinned identity. Initialize a genuinely fresh ledger and capture the current process before any network check; absence persists even if another instance selects a version in the meantime. No operations are admitted if process capture fails. A signed policy update
commits before discovery; an unavailable manifest cannot undo the accepted
policy. Discovery uses the accepted fixed binary-channel tag, never latest;
re-fetch the immutable pair and compare exact bytes. Explicit installation
requires the exact previously offered identity, refreshes policy and discovery,
verifies bounded binary bytes, then atomically selects after immutable
promotion. Rollback and removal preserve process selection and trust high
watermarks. Synthetic asset-provider tests cover changed publications, missing
binary, restart-only selection, update, rollback and removal. Production
distribution coordination and trust provisioning remain separate. This layer
is not yet connected to normal startup, background scheduling or UI; there
is no production trusted root or network call.

## Host runtime and Settings (candidate)

LiveRuntime uses the existing RuntimeLifetime slot and BackgroundWorkers
one-shot jobs, not an autonomous worker. AddonLoad queues only optional
local preparation once trust is provisioned; ordinary production trust
factory returns no value and creates no owner, files, worker or network
request. Owner-approved startup policy: early local preparation captures the process selection without mapping. The nonvisual RuntimeFrame maintenance tick admits the first check at least 20 seconds after AddonLoad and only after core readiness and local preparation. Every addon load (including Nexus reload) gets a fresh in-memory schedule; no persisted or 24-hour cooldown, and no periodic success polling. Failures retry after five minutes; manual checks remain available after the startup fence. The initial check authenticates policy before mapping the captured version. Only explicit connectivity evidence or HTTP 404/429/5xx permits offline activation against retained authenticated policy; rejected redirects/TLS, incomplete bodies, invalid policy or cancellation fail closed. Native child-process tests exercise no mapping during preparation, malformed policy, rejected transport, offline fallback and valid policy with unavailable release discovery. Discovery failure after successful policy acceptance does not undo that policy.
Explicit Settings actions capture the offered identity. Settings reads
only the published in-memory snapshot; no rendering-thread network or
verification. Shutdown occurs after callbacks and shared jobs drain, before
the existing transport/runtime owners are released. No production key,
endpoint activation, independent preferences storage or gameplay path.
The collapsed GW2 Live Settings section states that trust is unavailable;
no installation actions appear until separately provisioned. Runtime
qualification, failure isolation measurements and UI acceptance remain open.
The production trust factory must only be changed through an authorized
reviewed host release, not a local preference or synthetic test key.

## Private interoperability and interrupted-promotion qualification (candidate)

The existing Windows standalone host fixture retains its strict synthetic
BUSY path; a distinct `--qualified <dll-path> <commit> <sha256>` invocation
accepts only independently pinned benign bytes and authenticates them with
fresh ephemeral test keys. The actual provider may confirm cooperative
shutdown immediately instead of returning the synthetic fixture's forced
BUSY. All signature, ABI, restart-only, policy and loader gates are the same.
The public workflow continues using only its independently built synthetic
fixture. No private binary, source, symbols, credentials, or download token
may be placed in the public repository, workflow, or artifact. Actual
private execution requires a separately authorized private Windows runner
using the pinned public host test executable and private qualified binary.
No production trust or publication is involved.

A disposable test child now exits after immutable version promotion but
before committing the selected-state transaction. The parent reopens the
ledger and checks that previous selection and high watermark survived, and
that the promoted orphan is exact and reusable on retry. Each child records
elapsed time and handle counts for ten verified map/echo/unmap cycles.
This is process-loss testing, not physical power-loss qualification.

## Multi-instance retention and bounded cleanup (candidate)

Private interoperability at the preceding public checkpoint passed under
the production GCC host and exact qualified benign private provider. The
native synthetic suite also passed interrupted promotion recovery. The
host fixture now adds overlapping children holding two different process
selections during update and removal, verifies same-process reload, and
requires retirement of each version only after confirmed process exit.

Cleanup is best-effort under InstallLock after local preparation or an
explicit selection/removal. Reuse the ledger's canonical version directory
decoder, enumerate at most 1024 entries, and exclude all selected, previous
and live process identities. Require recognized complete matching immutable
contents, no-reparse directory/file handles, and exclusive delete access
to each known file before deletion. Unknown names, corrupt or incomplete
versions, and busy or indeterminate paths are preserved. Never remove the
trust ledger. The existing installation lock file records successful ledger
initialization durably, so missing state cannot be silently bootstrapped
after all version directories have been cleaned. Journal/sidecar evidence
also prevents fresh initialization. Deletion of all local trust evidence
remains outside the threat boundary. No recurring filesystem scan. Actual Windows regression
qualification of deletion behavior is pending.

## Negative loader and cancellation qualification (candidate)

At 1d6f32b9 all five public workflows passed. Both native Windows
compiler jobs executed concurrent mapped versions, pending removal,
process-specific reload and protected cleanup. GCC measured 80.143 and
83.213 ms for ten authenticated cycles each; handle counts 60 to 60.
Missing-ledger rejection also passed. The private qualification is
re-pinned to this reviewed public checkpoint; provider identity unchanged.

Add actual ModuleOwner startup rejection with damaged exact installed
binary, damaged signature, missing binary and authenticated manifest
with an incompatible commit identity. Tests require no surviving mapped
module and unchanged selected identity. A controlled asset transport
cancellation during binary download must preserve the previous selected
version and release watermark. These are standalone deterministic tests;
in-flight WinINet cancellation timing is not inferred from them.

## Final standalone qualification follow-up (candidate)

Private rerun passed against the multi-instance/recovery host checkpoint
1d6f32b9; exact provider identity and repository boundary verified privately.
Both native Windows jobs at f130432c executed incompatible identity,
tampered installed bytes/signature and missing binary rejection; all five
public workflows passed. Controlled download cancellation preserves previous
selection and release watermark. No real game/network acceptance inferred.

Use the same bounded cooperative shutdown retry for policy revocation and
normal host shutdown; a remaining BUSY/uncertain module is never force
unmapped, and its host admission remains closed. The synthetic fixture
requires its deliberate first BUSY to be retried during revocation itself.
Standalone measurement now records local preparation (installed and fresh),
offline activation, cooperative shutdown, and handle/thread/private-memory
samples around repeated authenticated lifecycle cycles. This measures the
standalone host integration, not complete Nexus or game startup.

Owner explicitly deferred in-game/Nexus acceptance until after publication
on 2026-12-11. See [live acceptance](live-acceptance.md). Production trust,
publication and actual game capabilities remain excluded from Package C.

## Package D residual corrections and outstanding integration

Package C engineering is lead accepted; preserve its authenticated install,
process selection, verified loader and cooperative lifecycle architecture.
Package D captures the complete prior release identity in the Settings
snapshot, checks it at background admission, and revalidates the exact
identity under InstallLock and the existing authenticated Select transaction.
An intervening rollback selection change rejects stale approval. The native
fixture covers that case; exact-commit qualification passed at c5634ce4.
The fixed discovery channel is the only accepted discovery path; legacy
GitHub latest paths are rejected and covered by transport regression tests.

Independent enable/disable is stored in the existing AEL1 ledger (schema v2),
separately from installation and trust. Exact v1 schema and signed policy are
verified before migration. Disable closes/drains the current host admission,
preserves installed and process-protected identities, and latches existing
process records against reactivation. Enable changes the preference without
clearing those latches; a fresh game process is required. Other host instances
observe the preference on their next management check, not via a new polling
worker. Native fixtures cover actual mapped disable, retained updates, same-
process reload rejection and a new process activation. Exact-commit Windows
qualification passed at c5634ce4.

Remaining: qualified typed observation/action integration, exact-commit
regression and DLL delivery. Preserve the 20-second minimum
startup update check and ordinary behavior without the companion. No private
research/source transfer. Package E owns production root provisioning,
actual endpoint qualification, publication and owner-operated acceptance.

## Typed interface continuation (candidate)

Synchronize only the public ABI and portable wire validators from the reviewed companion contract. Signed metadata explicitly selects ABI 1.0/benign-1 or ABI 1.1/typed-1-1. The latter admits only benign echo; new gameplay bits remain rejected. The validator requires exact version, source identity, declared mask and all corresponding function pointers, and the loader checks pointer ownership under the existing module lease. No automatic fallback to a different authenticated contract. Common validators reject unknown masks, mismatched operation pointers, changed request/context generations, invalid capacities and malformed field representations. They do not establish domain completeness, public identifier equivalence or game semantics. No host consumer adopts a companion observation at this checkpoint. Further implementation and exact-commit qualification remain pending.

Actual standalone fixtures exercise authenticated installation and mapping for both signed ABI revisions. A 1.1 manifest cannot fall back to a 1.0-only provider. Exact-commit qualification pending. No production trust provisioning or capability activation.

## Package D — Live source decision policy (candidate)

The canonical RefreshPolicy now defines the owner-approved acquisition intervals:
active build and equipment 5 seconds; inventory, shared inventory and wallet
10 seconds; bank, materials and Vault 15 seconds; pet collection 30 seconds;
inactive templates and secondary collections on demand. Active configuration
monitoring is independent of main-window visibility. Other scopes require
current consumer demand or explicit manual acquisition. A pending canonical
claim prevents another admission; a new demand with insufficient data may
acquire promptly. Attempt pacing uses the monotonic clock, separate from API
freshness. Fast Load is not a read scope.

The field-level API remainder predicate preserves reconciliation requirements
and API fallback for missing or ineligible Live coverage. Callers must supply
identity- and freshness-qualified field masks and coalesced actual demand.
These portable policy helpers do not themselves start acquisition, advertise
capabilities, change any API timestamps or suppress existing API requests.
Focused standalone GCC ASan/UBSan and Clang decision tests passed; full
repository CI and consumer integration remain outstanding. ABI 1.1 has no
active-only read scope; an explicitly negotiated compatible extension is
needed before inactive-template work can be excluded from background reads.
No private acquisition implementation or evidence is included here.

## Package D — bounded typed host reads (candidate)

The existing authenticated ModuleOwner call lease now admits all ten typed
read operations through one shared wire-staging helper. Callers supply a
synchronized current-context sampler, checked before and after the call.
Capacity is bounded per domain; malformed envelopes, duplicate row keys,
invalid row fields, unavailable capabilities and changed context never expose
staged rows. Known zero and unknown values remain distinct; accepted partial
payloads retain their status. The existing call gate prevents provider use
following shutdown or disable. Domain owners still must validate semantic
coverage and recheck identity at final publication. No new polling loop,
capability mask expansion, native acquisition implementation, action dispatch,
API suppression or production trust changes are included. Portable synthetic
and existing Windows lifecycle regression cases cover the new paths;
exact-commit qualification remains pending.

## Package D — runtime read access and Fast Load migration (candidate)

Existing domain workers can invoke each typed read through RuntimeHost and
Manager, without creating a separate worker or retaining a module pointer.
RuntimeHost checks the current management snapshot and worker stop state;
ModuleOwner retains authoritative authenticated call admission and drainage.
The published capability mask comes from the mapped authenticated interface
under its lease, not from a release manifest or installed file alone. The
current signed contract still permits benign echo only. Final domain identity
and publication checks, source-aware persistence and actual caller integration
remain open; no API demand has been suppressed.

Owner direction 2026-12-11: after the companion Fast Load replacement is
wired and engineering-qualified, remove the legacy native Fast Load
implementation from Alter Ego (including its implementation-only dependencies
and obsolete tests). Preserve the existing user-facing selection, mode,
confirmation, eligibility and pending-outcome behavior in the host. The
companion is the only eventual execution owner; unavailable/disabled Live
must not fall back to a second native execution path after migration. Do not
remove the current implementation before the replacement is qualified. No
new character action or automatic retry is authorized.

## Package D — wallet persistence (candidate)

The initial wallet implementation retained one winning value per account/currency
with source and observation age, and an independent API snapshot watermark.
This historical winner-only retention is superseded by revision 16 below. API request-start observations use the same timestamp helper
as account storage. Known qualified Live values (including zero) merge
independently; unknown/omitted values never delete prior data. Older snapshots
cannot overwrite newer accepted values. Partial Live writes never mark API
scope success or fabricate complete wallet coverage. The private cache owner
has an explicit revision-1 to revision-2 migration and retention/negative
layout regression cases; no other database revision changes. See storage.md.
The source writer and projection are implemented; actual live identity-fenced
worker caller, public ID qualification, UI source presentation and demand
integration remain open. Do not advertise a wallet capability or suppress API
work on the strength of this persistence implementation alone.

Qualification follow-up: Windows lifecycle passed and the first offline run
passed 51/52 suites, including native inventory. Database-core's existing
persistent trigger fault fixture was rejected by the new exact-layout gate
before reaching its transaction. Use connection-local temporary triggers
against the shared character transaction bodies, assert the actual injected
error and verify both direct and reopened snapshots. Add explicit persistent
trigger rejection coverage; retain strict production layout checks.
Exact-commit rerun is required.

## Package D — host gameplay context (candidate)

The existing nonvisual one-second gameplay sampler supplies the companion
runtime with an owned, verified-address context; no new polling or private
provider pointers are introduced. Identity events invalidate changed context
but cannot establish it. Missing/expired samples, changed map/profession/race/
specialization, binding and credential changes, and management transitions
fence outstanding requests. Request IDs are allocated monotonically within
the runtime lifetime. Registry checks are read-only; domain publication still
requires the existing durable credential/binding gate and a final context
check. Sampling remains dormant when production trust is absent. This is host
identity infrastructure, not domain acquisition or current freshness. Synthetic
context lifecycle tests cover invalidation, stale samples, credential changes
and request generation; exact-commit CI is pending.

## Package D — wallet consumer integration (candidate)

The existing account refresh worker now attempts eligible typed wallet reads
before the requested API wallet operation. Visible wallet demand admits a
coalesced local-only read on the existing account worker and 10-second
monotonic policy; hidden views do not create demand. The ordinary API refresh
preference and wallet dataset preference gate visible work. Manual refresh
bypasses local pacing but retains API reconciliation. No API requests are
suppressed: even OK is not yet independently proven complete. Known public
currency IDs are checked against the canonical catalog; unknown, out-of-range
or unmapped values are omitted. No new network work is performed by local
reads. Account/character/credential and gameplay fences are checked before
and immediately before committing the staged rows; a session-only receipt
qualifies current balance evidence without keeping a second balance cache.
Inventory and acquisition cost consumers distinguish current Live values
(including zero) from retained Live rows and complete API evidence. A retained
Live row cannot borrow API scope freshness. Existing API status remains
independent; no local failure creates a red API status. Current production
trust and capability admission remain unchanged, so this route cannot execute
until a qualified provider is admitted. The selected Skins acquisition panel
requests Wallet only when it displays a currency cost for a resolved account.
Shopping uses its existing offer evaluation to request Wallet when an evaluated
cost uses a currency. Its inventory demand requires a linked account and an
eligible skin to evaluate. Both use the existing account demand planner and
ordinary API reconciliation. Wallet-only demand does not trigger an inventory
storage batch. Additional domains still require integration.

Qualification follow-up: the GCC 16 Windows fixture reported a
maybe-uninitialized warning in the optional gameplay sample timestamp after
invalidation. Store an explicitly initialized sample and validity bit instead;
retain the same expiry and invalidation semantics and warnings-as-errors.

The subsequent offline runs passed all 52/52 suites, but the independent SQL
benchmark rejected the mixed Rev 1/Rev 2 source. Preserve the exact Rev 1
source blob and use a separate explicit private revision implementation.
The disposable SQL benchmark retains its Rev 1 extractor, migrates a
populated private fixture using the actual two revision SQL blocks, asserts
row/provenance preservation, measures migration time, and uses the current
wallet projection query. Other owner revisions and qualification checks are
unchanged. No baseline or schema guard is relaxed.

## Package D — scoped configuration contract (candidate)

Synchronized the two public interface headers exactly with the privately
reviewed ABI 1.2 contract. ACTIVE and ALL are explicit arguments on scoped
build/equipment pointers, not a host-side filter on an unscoped read. The
existing typed wire staging helper now serves scoped and unscoped consumers
without duplicating context fences, extent validation, row validation or
failure handling. Scoped replies additionally reject ambiguous or mixed
active templates. Missing scoped pointers return unavailable; no fallback to
an all-template reader. Synthetic fixture coverage includes stale context,
invalid scope, missing pointer and mixed-template responses. Signed admission
continues to accept only the previous benign contracts; the 1.2 manifest
rejection is explicitly tested. No runtime configuration monitoring or new
capability activation is implied by this boundary qualification.

## Package D — authenticated scoped runtime (candidate)

The benign-only ABI 1.2 signed pair is now explicit: scoped-1-1. The loader
negotiates exactly the authenticated version into one extended table, verifies
ownership of both scoped pointers and preserves the existing lifecycle lease.
Build and equipment entry points require explicit scope at the runtime,
manager and module boundaries; older unscoped configuration pointers are
never substituted. Other typed reads retain the prior signatures. Native
Windows fixture tests exercise signed scoped mapping with disposable keys,
absent operations, closed admission, rollback and revocation. No production
trust or gameplay capability mask changes. At `772f40da`, the
[GCC Windows build #1625](https://github.com/abeachco-git/alter_ego/actions/runs/48885552087)
and the [Windows lifecycle workflow](https://github.com/abeachco-git/alter_ego/actions/runs/48885552053)
passed. Artifact `16573128142` matched its published ZIP digest. The extracted
10,261,504-byte DLL matched the embedded commit, run and version `1.1.2.1625`,
exported `GetAddonDef`, and imported the Windows UCRT. Its SHA-256 was
`e65e8902762b21274e6b0a019ee23d624394939b0d619d792dce7c5b47514454`.

## Manual Fast Load host transaction

RuntimeHost takes an approved gameplay sample and the exact target binding.
It reserves separate roster and action request IDs and excludes concurrent
management changes for the duration of the call. One module lease spans a
fresh complete roster and a single submission. The host checks both names,
unique provider selection IDs, current bindings and the receipt identity.
An acknowledgment establishes submission only. A malformed receipt leaves
the outcome unconfirmed. No automatic retries are issued.

The portable fixture exercises stale context, missing and duplicate roster
entries, partial coverage, a busy provider and mismatched receipts. The
private provider and signed admission remain open.

The shared character menu captures both verified identities at selection.
Provisioned hosts require an admitted companion and keep the existing On,
Confirm first and Off interaction modes. The existing one-second gameplay
sampler checks the target even when the window closes. Two consecutive matching
observations must arrive before 60 seconds. A changed binding, missing identity
or gap over two seconds breaks continuity. An uncertain receipt enters the
same pending state as an acknowledged submission. Neither permits a retry.
The unprovisioned development host retains its existing execution path until
the private replacement passes qualification. Map location sampling is shared
with the roster display and must survive removal of legacy execution.

### Active configuration and loadout recognition

The one-second gameplay owner admits a shared background job on the central
five-second active schedule, even with the window closed. Only independently
admitted active build and equipment interfaces participate. The job needs an
existing linked and verified character with character and build access.
It does not fetch inactive tabs, inventory or wallet. The existing worker
group drains before shutdown. Session, management and character revisions
fence the short-lived conflict signal.

Only a unique profession catalogue match across all three major trait tiers
can establish a specialization from traits. A verified contradiction in the
active tab, traits, skills or equipment withholds the Characters and Quick
Access loadout match. Incomplete slot arrays cannot establish removal.
No observations replace saved fields, count as API success or suppress API
reconciliation. Full source-aware persistence and field coverage are open.
This route remains dormant without admitted gameplay capabilities.

Windows run 48891783200 (46040bcdb2a0b7669ea311e612a0a307890c4ff4) passed
52/52 tests before this change. Artifact 16578056407 verified as x64 UCRT,
10,269,184 bytes, DLL SHA-256
9877317fb8a2bc620b1aa623fedafd2d078989189549cd85c1435a42b6108223.

### Retrieved capture selection correction (candidate)

The Library header Save and Share actions use the same locally resolved
retrieved build and equipment selections; neither consumes partial Live
bodies or changes the automatic detail selection. The retrieved active
build default is shared with Characters and loadout recognition, including
the semantic API active tab when row flags are absent. Sparse, explicit,
out-of-range and absent selections are covered by portable regression cases.
Consolidated qualification remains pending.


### Package D — shared build contradiction admission correction (candidate)

Direct Revenant skill IDs cannot establish a stance-palette contradiction,
matching the existing positive projection qualification boundary. Build body
comparison now uses the existing exact semantic tab selection helper, refusing
ambiguous retrieved tabs while retaining independent active-tab contradictions.
Regression cases exercise catalogue-positive but unqualified Revenant skills,
ambiguous tab ordering and independent tab changes. Consolidated CI pending;
no provider activation, schema, cadence or API admission change.

### Manual configuration refresh preflight (candidate)

The existing character refresh worker attempts only the requested active
configuration domains for the exact already-admitted gameplay target before
combined or narrow API configuration acquisition. It shares the background
configuration claim and execution path; a pending job is not duplicated.
Build and equipment attempt clocks are independent, so a narrow manual
request cannot delay the other domain's five-second background check.
Local absence or failure does not change API status. All-template API
reconciliation remains necessary; no unsupported coverage is inferred.
Consolidated qualification pending; no provider admission or schema change.

### Inventory and bank typed admission foundation (candidate)

The storage qualification adapter projects bounded, independently qualified
canonical position evidence into the existing Slot/BagSnapshot representation.
It distinguishes unknown, occupied and explicitly empty positions; requires
positive verified item IDs and observed quantities; rejects duplicate and
out-of-extent coordinates; and requires independent extent, bag capacity and
full position coverage before a positional snapshot is complete. Missing
binding, stats, charges and sockets remain unknown. Partial data cannot
establish scope totals or a whole-snapshot replacement. Bank/shared extents
and character bag geometry are independent. Synthetic regressions cover
unknown quantities, absent and occupied bags, mismatched capacities, omitted
rows, invalid positions and complete versus partial replies.

Provider-side canonical coordinate, extent, readiness and field qualification
remain necessary. The current API Record writer deletes/replaces entire
scopes and couples the rows to API attempt/success; it cannot admit partial
Live snapshots without per-position provenance and independent source clocks.
Do not use that writer for Live or activate new polling before safe canonical
persistence and consumer arbitration are implemented. No cache revision,
provider admission, polling, API suppression or stock behavior change yet.

### Inventory and bank durable source evidence (candidate)

AE1C revision 4 adds independent per-coordinate typed observations for bags,
bank and shared inventory. Existing API rows and attempt/success clocks are
unchanged. Exact API slot request timestamps win ties; legacy completion
seconds are conservatively bounded. Character binding checks reuse the
configuration cache binding helper; character adoption/reset prunes bag
observations and preserves independent account-wide evidence. Inventory
reset clears all new rows. Older and omitted positions remain historical;
only exact current committed receipts can qualify for later arbitration.
Regression cases cover populated revision-3 migration, stale/API ties,
partial and empty observations, context-fenced rollback, identity checks and
selective reset. The benchmark migration follows the same append-only DDL.
Provider geometry and runtime publication remain outstanding; no capability
activation, API suppression or stock changes are authorized by this slice.

### Storage source arbitration — protective inventory projection (candidate)

The canonical private Inventory read transaction now compares newer retained
Live position evidence against comparable API slots and bag containers. Missing
API coordinates, unqualified quantities and unknown capacities do not imply
contradiction. An actual mismatch invalidates stock usability for that scope
and produces a retained-data warning, not an API failure or success. No Live
row is added to the physical stock index; partial transfers cannot be counted
on both sources. A newer comparable agreeing Live observation or an equal/newer
API watermark clears the contradiction. Historical negative evidence is not
positive current Live coverage. Ordinary refresh cadence and retries remain
unchanged, and the no-provider path retains its original API projections.
Synthetic cases exercise the exact private publication, matching/mismatching
positions, omission, and API precedence. No runtime capability activation.

### Demand-driven storage acquisition (candidate)

Existing account-worker admission now serves the active, exact verified
character's bags and the corresponding account's bank/shared inventory.
Visible Live demand uses the actual storage facet and exact character filter;
manual requests use their already-admitted scope and identity. Automatic API
batching cannot create extra Live demand. Independent monotonic pacing reuses
the wallet cadence implementation (bags/shared 10 seconds, bank 15 seconds).
A quiet local worker publishes once after its admitted domains; no new worker
loop, network access, API success clock, or scope completion is manufactured.
Public ID and bag-category qualification uses bounded local catalogue lookups.

Producer contract: every returned coordinate must be independently qualified
for its domain, zero-based and in the current verified geometry. OK attests
complete positional extent, including explicit empties; host checks contiguous
flat positions or explicit bag capacities and total cardinality. PARTIAL
never establishes full extent; flat coordinates use only a safety ceiling,
and bag contents require explicit same-reply capacity. Unknown definitions,
quantities and positions are not converted to empty or added to API stock.
The native producer and signed capability admission remain unavailable, so
these host consumers are dormant in ordinary production. No API suppression,
provider admission, binary publication or user-facing positive Live stock
claim is enabled. Consolidated qualification pending.

### Ranger pet collection positive evidence (candidate)

The visible Pets panel requests only its exact current Ranger's qualified
Live pet observations at the existing thirty-second demand cadence. The
existing account worker, cached public pet catalogue, character identity
commit gate and durable PetOwnership repository are reused. Only explicitly
unlocked roster IDs with independently qualified definitions are accumulated;
unknown/negative/omitted rows never delete observations or manual choices.
Ambiguous or malformed rows are rejected. Equipped positions do not establish
roster ownership, active build membership or summoned-pet identity. No
new database revision, background loop, endpoint or API coverage claim.
The signed provider capability remains unavailable in ordinary production.
Portable qualification cases cover partial, unknown, negative, conflicting
and malformed evidence, independent catalogue admission and the cadence.

### Shared visible demand edge correction (candidate)

Wallet, bags, bank, shared inventory and Ranger pets now observe render-frame
identity independently of account-worker availability. A genuine gap in
visible demand allows an immediate read on re-entry; repeated or adjacent
frames coalesce even at low frame rates. A pending edge remains until the
existing worker claims it. Manual requests share the same cadence; automatic
API batching does not create independent wallet Live demand. Ordinary
intervals, provider admission, API reconciliation and stock semantics are
unchanged. Portable regression cases cover reopened, duplicate and continuous
frames and pending edge retention. No new worker or database revision.

### Material storage admission (candidate)

Material observations use the same account worker, actual inventory demand,
independent fifteen-second cadence and canonical scope conflict projection.
Material identity is a public item ID, not an API array index; explicit zero
is known and unsigned quantities must fit the SQLite signed 64-bit range.
The public material catalogue and verified item definitions independently
qualify candidate IDs. AE1C revision 5 adds a distinct semantic-key table,
preserving the exact revision-4 positional layout. API request watermarks win
ties; unknown or omitted rows do not become zero, and newer contradictions
with unique comparable API entries withhold only the corresponding material's retained stock usability without
altering API success or failure or unrelated material eligibility. No additional stock, coverage suppression,
new worker, or production capability admission. Character resets preserve
account-wide material evidence; Inventory maintenance clears it. Regression
cases cover populated migration, large quantities, zero, stale and partial
observations, rollback, explicit API reconciliation and selective reset.

### Wizard's Vault conservative progress presentation (candidate)

The existing visible Vault owner schedules an independently paced fifteen-second
Live read through the managed worker group. Admission requires the current
verified account, exact gameplay context and a verified API period. The receipt
is bound to the API generation, section success times, reset epochs, season
revision and current context; stale or rollover-pending sections are excluded.
Only a uniquely matching objective ID, group and exact positive required count
can increase a transient display counter. Unknown, decreasing, excessive or
ambiguous values do not replace retrieved evidence. Claim/reward/meta state,
reset detection, API persistence, footer and refresh decisions are untouched.
The provider must independently corroborate current objective-period identity;
wire receipt time alone cannot establish that. The private capability remains
unadmitted. Manual preflight and complete domain qualification remain open.
No new schema or API coverage claim. Portable cases cover matching counters,
unknown values, duplicate identities, wrong requirements, independent groups
and epoch/receipt invalidation.

### Selected-item Live observations (candidate)

The canonical private projection now includes separately typed item locations
whose timestamps exceed the independent API watermark. Current-session display
requires the exact committed receipt and its unexpired domain cadence, current
capability, selected account, permission and gameplay identity. Current partial
observations appear in the existing selected-item detail, separately from API
totals; an explicit material zero is preserved. Equipped bags reuse the existing
semantic location helper. The physical-stock vector, ownership index, purchase
eligibility and totals remain API-owned. No second inventory repository, schema
change, extra worker, automatic suppression or production capability admission.
This slice does not make items absent from the API browse index searchable.
Regression cases cover receipt expiry, context mismatch, API precedence,
separation from retained stock and material zeros.


### Live storage and wallet publication identity fence (candidate)

Visible demand and current Live storage/wallet presentation now require the
exact gameplay binding in the same immutable account publication, using the
existing AdmittedBinding helper. Same-name replacements, binding revision
changes, blocked credentials and stale generations cannot qualify retained
observations. A wallet receipt also requires the currently available wallet
capability. No API success clock, stock total, cadence, schema or capability
admission is changed. Added independent publication-identity regressions;
exact-commit qualification remains required.


### Live-only Inventory search and grouped discovery (candidate)

Current receipt selection is sampled once for the search cache, independently
of wall-clock buckets. Expiry, capability loss, identity changes and new
receipts invalidate filtered results. Local public catalogue enrichment
includes Live-only IDs without new network demand. Flat and grouped views
include current positive Live-only items in the existing search aggregate
and identify their source. Live observations never contribute to API totals,
loose stock, load targets, transferability or sale estimates; the detail
panel retains separate exact observations and does not claim an API total
when no API item row exists. Physical grid overlay and complete-coverage
quantity arbitration remain open. No schema, cadence or production provider
admission change. Regression tests cover current/expired receipts, Live-only
search, mixed sources, zero, filters and protection of stock quantities.


### Physical Inventory Live cell presentation (candidate)

The existing storage grid now overlays current independently qualified
positive positions and semantic material quantities in the same layout.
Cells identify Live evidence and retain API pointers separately; never borrow
old occupant metadata or include Live cells in stock/transfer/load targets.
Explicitly qualified container capacity can replace retained display geometry;
unknown holes are not treated as empty. Current receipts invalidate physical
layout and filters. Missing API retrieval does not block a qualified Live
cell from display. Incomplete coverage remains visible; complete-coverage
stock arbitration and explicit empty-position presentation remain open.
Tests cover exact positional overlay, unknown holes and expiry fallback.
No schema, new worker, API request suppression or provider admission change.


### Complete positional coverage receipt (candidate)

A scope's complete-position qualification now survives the existing session
receipt only when every submitted field wins the private transaction. The
immutable publication must contain the exact receipt's position count and
unique coordinates before complete presentation is admitted. Newer API
watermarks, delayed publication, partial receipts and expired context cannot
establish a complete extent. Physical storage displays the complete current
positions instead of obsolete API geometry; partial replies retain the
existing conservative overlay. Installed observations remain separate API
evidence. No material completeness claim, stock usability change, API
suppression, schema revision or new scheduling path. Exact CI pending.

The explicit-empty projection changes the retained-evidence vector, not the
physical-stock vector. The database regression now checks both the occupied
row and the independently observed empty row, including exact coordinates,
source timestamps and unchanged API stock. This corrects the obsolete
positive-only projection assertion identified in build #1660.


### Loose-stock source arbitration (candidate)

The existing loose-stock and acquisition shortage consumers now share one
read-only assessment. An exact current material ID/quantity (including zero)
replaces that item's API material quantity using the existing material
binding/stat qualifier. An independently complete positional receipt excludes
retained API quantities in that scope; positive Live occupants without
instance usability evidence do not become usable stock or prove a shortage.
A partial positional receipt does not establish absence. Prior comparable
contradiction protection remains active. Acquisition evaluation captures one
receipt selection for its synchronous immutable read-model rebuild rather
than repeating full-position scans per item. No public acquisition, schema,
polling, signed capability or transfer/sale policy change. Historical API
binding/stat metadata is never attached to a Live item. Positional quantities
are not yet usable positive stock unless a future qualified contract provides
sufficient instance evidence. Exact CI pending.

Shopping's cached acquisition candidates also invalidate on exact current
storage receipt changes, including expiry without a database write. The
rebuild uses the same immutable account view and receipt selection that
triggered invalidation. Cached public material-to-skin candidates remain
discovery-only; positive usable stock still requires the canonical assessment.

A retained positive observation that is absent from comparable older API
rows blocks a confirmed shortage even after current receipt expiry; it is
not admitted as usable stock. Count-only skin ownership lookups skip roster
coverage work. Shopping also invalidates cached currency affordability on
wallet receipt changes/expiry, reusing the existing monotonic wallet clock.


### Transfer and sale qualification (candidate)

The shared current stock selection indexes exact material quantities and
complete positional scopes once per publication/receipt. Transfer filtering
withholds superseded API rows; the existing unbound-instance requirement
remains unchanged. Net sale estimates omit superseded API quantities and
include independently qualified material quantities only under the existing
public flags and material sellability rules. Matching estimates use the
actual filtered Live pointers rather than reconstructing filter predicates.
Unqualified duplicate Live identities fail closed for Live replacement only; qualified API rows remain usable. Repeated ArenaNet rows retain their categories and cannot be replaced by a single incomparable Live value. This applies to the loose-stock
consumer. No provider capability, cadence, schema or API request change.
Exact CI pending.


### Durable complete storage extent protection (candidate)

Current receipt expiry previously risked making obsolete API positions
eligible again if the complete newer extent omitted those coordinates rather
than explicitly reporting an empty slot. AE1C revision 6 stores only the
independently committed extent watermark and count, prunes older omitted
Live rows transactionally, and preserves negative scope evidence across
receipt expiry and restart. A later comparable observation or newer API
watermark reconciles it; a stale reply cannot resurrect removed coordinates.
Existing API rows and attempt/success timestamps are unchanged. Current
positive receipt admission still requires the live gameplay fence and exact
committed position coverage. No production activation, extra worker or
polling change. Migration, database regression and benchmark gates pending.


### Retained quantity presentation follow-up (candidate)

Inventory list and detail labels explicitly identify superseded API
quantities even where the current complete extent contains no positive
observation for the selected item. Compare's location assistance does not
label a superseded API row as usable stock. Selected-item Live observations
use the exact receipt already captured for the page, rather than resampling
mid-render. Installed observations remain independent retrieved evidence.
Historical reported totals and API-only fields remain available. No native
provider, action, refresh cadence or schema changes in this follow-up.

## Capability-local failure isolation

The existing Live runtime owner serializes per-capability admission independently of the signed advertised mask. A returned incompatible-layout status suspends that capability for the runtime session; normal unavailable outcomes and malformed successful replies retry on the existing cadence for the first two failures, then cool down 30, 60, 120 and at most 300 seconds. A successful accepted OK/PARTIAL response clears that capability's streak. Context changes, busy/stopping, invalid requests, capacity errors and unconfirmed manual outcomes do not count. Cooldown also gates manual read refresh; no additional worker or retry timer is created. API fallback and independent domain freshness remain unchanged. Fast Load retains advertised routing even when blocked, to prevent falling through to a legacy action. No automatic retries of manual actions. Global authenticated admission and unique current account/character context remain mandatory; transient context invalidation blocks all reads until requalified, not a permanent suspension. Settings shows suspended/cooling capabilities separately. ABI 1.2 status 14 distinguishes confirmed shared static layout failure from domain-specific status 10. Status 14 latches all gameplay capabilities closed for the runtime session, invalidates the current gameplay sample and rejects late in-flight read results; a later success cannot reopen admission. Deadline exhaustion and unreadable shared evidence remain temporary. No automatic fallback action is submitted; ordinary API fallback remains available. No public distribution change.

### Private flat-storage interface

The exact scoped ABI 1.2 mask 2111 permits the two independent bank and shared-inventory readers in addition to the previously admitted initial capability set. Earlier masks remain supported only for their matching authenticated binaries. The existing storage brokers retain independent demand intervals and failure states; positive-only partial observations do not establish full extent or replace API-only fields. The private Windows host fixture supports `--qualified-storage` against an independently pinned binary. Production trust and live acceptance remain separate.

### Established account versus gameplay readiness

Owner directive (2026-12-12): keep the last qualified account binding during character selection, loading and ordinary gameplay interruption. It is historical evidence only and never authorizes collection or an action. A credential generation change invalidates it; a newly qualified character/account replaces it. Fresh gameplay samples and exact registry/binding checks are still required before and after every read; stale context cannot consume failure cooldown or accept a late reply. Existing conservative wire generations and manual Fast Load confirmation remain unchanged. Settings distinguishes waiting for gameplay after account establishment from initial identity verification. No provider enable/disable, failure-counter reset or cache deletion occurs merely because gameplay is absent. Owner-operated test of prolonged character selection and recovery remains required.

### Private material-storage admission

Exact scoped mask 2175 permits the independently qualified material reader in addition to mask 2111. Historical matching authenticated masks remain supported; an unadvertised pointer or missing advertised pointer is rejected. Existing AE1C material projection, catalogue checks, timestamp arbitration, API fallback, independent failure handling and fifteen-second demand cadence are unchanged. A private Windows fixture mode `--qualified-material` verifies the authenticated binary, context-gated fail-closed reads outside gameplay and independent inventory admission. Production trust and actual in-game acceptance remain separate.

### Private Ranger pet admission

Exact scoped mask 3199 permits the Ranger pet reader in addition to mask 2175. Historical exact authenticated masks remain supported; an absent advertised pointer or unadvertised pointer remains invalid. Existing character-specific positive ownership recording, public catalogue validation, thirty-second visible-panel cadence, independent failure isolation and manual choices are unchanged. Equipped native positions do not establish ownership or semantic slot labels. Private Windows fixture mode `--qualified-pets` covers authenticated admission and standalone unavailable/ineligible results. Actual game acceptance and production publication remain separate.

### Private wallet admission

Exact scoped mask 3455 admits wallet in addition to 3199. The host retains exact authenticated mask/pointer verification and existing demand-driven wallet acquisition, catalogue checks, independent failure state and API fallback. Positive balance observations are partial; missing balances never establish zero or completeness. Coin uses copper units. Private fixture mode `--qualified-wallet` tests authenticated admission, fail-closed standalone acquisition and independent inventory access. Production publication and in-game acceptance remain separate.

### Optional positional quantity correction (candidate)

Qualified occupied Live positions remain visible when quantity is unavailable, including ordinary bags, shared inventory and bank. AE1C revision 7 retains these rows independently from API stock. Search, category facets, physical cells and detail labels share the optional quantity policy; no numeric label is shown for unavailable quantities. The existing complete-stock gate remains conservative when any positional quantity is unavailable, and unknown observations never authorize a confirmed shortage. A material balance of zero remains distinct and authoritative only when positively qualified. No changes to cadence, capability masks, public ABI or private provider acquisition. Exact-commit qualification pending.

### Pre-release Vault period-aware status projection

The dormant Vault wire row now carries an optional observed group deadline. The existing completion owner uses the verified API epoch and season end to admit each group independently. Weekly and special deadlines must match exactly; daily also permits the observed inclusive final second and stops overlay conservatively at that second. Unknown, stale, conflicting or mismatched deadlines cannot supply a display value. Existing account/context, credential, API section success and rollover fences remain; an empty or permission-denied API section does not gain rows from Live. Exact group/ID/required target matching can advance transient progress and a positively observed completed individual claim; unknown/negative claim evidence cannot erase a retrieved claim. Meta rewards, currency, API persistence and refresh policy remain API-owned. Demand cadence stays unchanged. No public capability admission yet; provider projection and paired qualification pending. No private source or executable evidence is copied to the host.

The Vault read contract now sends only current verified API objective coordinates from the existing completion owner, captured under the same fence. The host independently validates all returned rows against that exact typed request, then repeats its existing context/period fence before overlay. The private provider's matched projection never emits unmatched native identifiers. No additional polling, cache schema or API authority. This is still pre-admission; capability and signed-mask changes are deferred until the new contract qualifies.

The exact pre-release Vault capability mask (3967) extends the existing authenticated 3455 mask by the Vault bit only. Previous matching masks remain supported. The host parser, capability/pointer agreement and Windows lifecycle fixtures recognize the new mask; a missing, surplus or wrongly signed capability still rejects. This is source preparation for paired qualification, not a signed production release.

### Missing objective definitions

Owner confirmed objective 215 is not yet resolved by the public API and requested ID fallback rather than omission. The paired contract now accepts additional objective IDs only with an exact returned API anchor in the same eligible group and identical period; targets, progress and claim state must be known. Conflicting expected IDs and unanchored groups cannot be added. The existing public catalogue resolves title, track and reward at display time when present; otherwise display Objective ID with explicit API-unresolved label, progress and unknown reward. Unknown rewards are excluded from totals and marked as partial. Rows are transient display copies, not persisted account data, no new network demand, no fixed festival mapping. Exact paired qualification pending.

### Explicit empty equipment receipts

Private cache revision 8 preserves all previous configuration observations and permits count-zero item and component facts. Unknown values remain omitted; explicit empty active slots receive a distinct display marker and prevent stale API item fallback in that position. Complete known component arrays (including zero installed components) retain their exact dependency and receipt watermark. No API success clock or historical account snapshot is rewritten. Inactive fields, appearance, and provider-side empty socket qualification are independent. Exact qualification pending.

### Demand-scoped inactive equipment

The existing active configuration watcher remains active-only by default. Visible inactive equipment detail/comparison renews a short, identity- and management-revision-bound demand; the next existing equipment poll requests the all-template response instead of active-only. The active marker remains authoritative and only the selected inactive tab is projected and persisted alongside the active one. Each tab retains separate contradiction evidence; inactive receipts never write selection. No extra worker or polling cadence. Unknown fields retain exact-tab API fallback when compatible; inactive appearance and full capture remain API-owned. Exact CI pending.

### D2 — equipment receipt arbitration (qualified for lead audit)

Equipment selection, active body, and the demanded inactive body are independent. Only an admitted active marker establishes selection; inactive evidence requires the current matching visible demand, context and receipt freshness. Losing active selection or an unrelated field does not hide a valid inactive body. Expired demand hides inactive evidence without changing the active watcher.

All equipment projections are rebuilt from admitted receipts, not from the unfiltered source on a complete-submission shortcut. Positive incomplete socket collections use the same base-item, API watermark, prior-field, transaction and identity fences, but are receipt-only: they never replace a durable complete collection or establish completeness. Empty complete collections remain durable and authoritative. Missing catalogue metadata can leave independently qualified positives; wrong-kind or over-capacity collections remain unqualified. Rejected or unqualified fields can preserve protective contradictions but cannot clear them; unrelated winners do not determine agreement.

For the exact same tab, slot and base ID, an older independently complete API collection may be borrowed as a whole only if it contains every current partial positive with multiplicity. The comparison overlay labels this corroborated collection mixed Live/API and does not establish current equality. A contradictory or incomplete API collection is not merged or substituted. Complete Live arrays, including explicit empties, remain authoritative. A contradiction without a current body leaves retrieved rows visible but unverified; no inactive body can resolve an active selection contradiction. Historical cache rows never become current receipts.

D3 should reuse independent selection/body receipt publication, per-field agreement admission, explicit context/demand fences and source-aware comparison, without borrowing inactive build data into active selection or starting another worker. Offline source and regression reconciliation is complete; independent lead and owner acceptance are separate.

D2 follow-up: inactive demand has a continuous generation and an independent receipt clock. A switched, expired or reopened demand cannot publish an older in-flight body; an active-only refresh cannot renew or discard a still-visible inactive body. Current publication checks the registry credential generation. Capacity-qualified complete collections can resolve an existing same-item contradiction even when unused wire positions are unknown. Explicitly empty base positions supply known absence for component comparison (not an invented component collection). The database regression exercises older/equal API selection and body watermarks independently.

D2 consumer reconciliation: automatic active recognition excludes inactive positive projections while retaining protective conflicts. Detail and saved/current comparison share the selection-without-body rule; an admitted marker without retrieved or Live body is not inferred equipment, including shared-relic fallback. Existing explicit capture remains API-only. Complete-capacity comparison is covered by exact receipt, changed-base, incompatible-multiplicity, and rejected-dependent-field fixtures.

**Final implementation qualification (2026-12-12).** Runtime `ca8cdfd41b3861ed2851c783dd1e51312b0a7436`; [Windows #1691](https://github.com/abeachco-git/alter_ego/actions/runs/49023576600), attempt 1, [artifact 16637203894](https://github.com/abeachco-git/alter_ego/actions/runs/49023576600/artifacts/16637203894). All 52 native regression cases, ASan/UBSan, SQLite benchmark, UCRT DLL, embedded assets/identity/distribution, [lifecycle #114](https://github.com/abeachco-git/alter_ego/actions/runs/49023576534), [dependency #1694](https://github.com/abeachco-git/alter_ego/actions/runs/49023576486), [public seed #857](https://github.com/abeachco-git/alter_ego/actions/runs/49023576538) and [Wiki #472](https://github.com/abeachco-git/alter_ego/actions/runs/49023576571) passed. Independently downloaded archive SHA-256 `5ccd1165468e1a5de2abc41d669b1f4d9ae221d0c2fdad563ba384789f487bf7` matches GitHub digest; all ZIP CRCs valid. Actual 10,496,000-byte PE32+ x64 UCRT DLL, GetAddonDef export, embedded version 1.1.2.1691, attempt 1, run 49023576600 and exact commit verified; DLL SHA-256 `a33f7703bc9eccde9bcdb68554003ef4956736be445e2103e698cb771e5ca474`; LICENSE and THIRD_PARTY_NOTICES.txt present. No in-game/Nexus test, production provisioning, release or main merge. Ready for independent lead audit; Package E owns final owner acceptance.

### D2.1 — Compare visible equipment demand (qualified for lead audit)

Lead accepts D2 source arbitration and #1691 binary; D2-F1 is a targeted integration correction only. Compare resolves the selected frame tab and renews eligible inactive demand before either ranking or detail caching, even without a saved loadout. Characters and the direct comparison adapter reuse the same demand/read helper. Both Compare caches key on selected receipt availability and conflict state as well as the existing serials. Ranking and detail share the same post-renewal snapshot and frame tabs. Equipment Active (auto) selection stops renewal and excludes inactive positives, independently of saved-loadout manual/automatic mode; leaving the page retains normal demand expiry. Identity admission, the existing watcher and D2 generation checks remain authoritative. The portable regression exercises the production demand adapter and selected-evidence cache key using a simulated watcher and identity changes; source tracing verifies that both Compare consumers receive the same post-renewal snapshot. Actual rendered UI and in-game behavior remain Package E acceptance.

**D2.1 qualification (2026-12-12).** Runtime `19cc1cd494cff6332bd3a591b72d106c566ec9f5`; [Windows #1692](https://github.com/abeachco-git/alter_ego/actions/runs/49025384071), attempt 1, [artifact 16637994183](https://github.com/abeachco-git/alter_ego/actions/runs/49025384071/artifacts/16637994183). 52/52 native regressions (including database), ASan/UBSan, SQLite benchmark, UCRT DLL, embedded identity/assets and distribution gates passed; [lifecycle #115](https://github.com/abeachco-git/alter_ego/actions/runs/49025384050), [dependency #1696](https://github.com/abeachco-git/alter_ego/actions/runs/49025384082), [public seed #859](https://github.com/abeachco-git/alter_ego/actions/runs/49025384099), [Wiki #474](https://github.com/abeachco-git/alter_ego/actions/runs/49025384056) passed. Independently retrieved archive SHA-256 `5bf4c79358f414ef78b11af4c737d7425c40e552e105313036ac6d9a7687c790` matches published digest; all ZIP CRCs valid and expected members present. Actual 10,498,048-byte PE32+ x64 UCRT DLL with GetAddonDef export and embedded version 1.1.2.1692, attempt 1, run 49025384071 and exact commit independently verified; DLL SHA-256 `325e08db3006dee42b6f167b291125201499f6c9005f0003e4644801f6284ec9`. LICENSE and THIRD_PARTY_NOTICES.txt present. No owner-operated Nexus/in-game test, production provisioning, release publication or main merge. Return for independent D2.1 lead acceptance.

### D3 — inactive build consumption qualified for lead audit

The initial source checkpoint generalizes catalog-qualified build projection, semantic tab selection, field encoding, receipt-only body projection and per-field agreement restriction. Inactive projection does not assert active selection; malformed scoped responses and missing bodies remain unavailable. Existing active projection and callers remain compatible. The existing configuration worker now supports independently demanded inactive build scope, exact selected-body receipts and generation-fenced freshness publication, including independent retirement on return to active. Characters and Compare now register render-frame demand and use exact-tab partial Live projection through the existing fallback and comparison path; Compare ranking and detail use the same post-demand evidence and independent selected-body cache keys. Capture/export remains retrieved-only. Regression fixtures exercise the shared scoped claim, standalone Characters and combined Compare frame adapters, independent active/inactive receipts, cache renewal/expiry, generation and identity changes, safe fallback, incomplete recognition and actual SQLite selection/body arbitration including equal API timestamps and transaction rollback. The render-frame scope now retires build demand on actual view departure (including close/reopen before the lease expires); queued obsolete claims downgrade to active-only acquisition. Inactive contradictions are retained by semantic tab for the current identity/API revision, independently of positive display-body eviction. **D3 qualification (2026-12-12).** Runtime `730b3fb11b905d8d4705353caaa74086dab32f23`; [Windows #1697](https://github.com/abeachco-git/alter_ego/actions/runs/49027948263), attempt 1, [artifact 16639362827](https://github.com/abeachco-git/alter_ego/actions/runs/49027948263/artifacts/16639362827). All 52 native regressions (including composable loadouts and database core), ASan/UBSan, SQLite benchmark, UCRT DLL, embedded identity/assets and distribution gates passed; [lifecycle #120](https://github.com/abeachco-git/alter_ego/actions/runs/49027948246), [dependency #1702](https://github.com/abeachco-git/alter_ego/actions/runs/49027948279), [public seed #865](https://github.com/abeachco-git/alter_ego/actions/runs/49027948415), [Wiki #480](https://github.com/abeachco-git/alter_ego/actions/runs/49027948276) passed. Independently downloaded 6,858,610-byte ZIP SHA-256 `f08431b0df4c1116182c9f00734b6da791819f17ec1fb38c5ae7fe198bef8010` matches published digest; all CRCs valid; actual 10,507,776-byte PE32+ x64 UCRT DLL, GetAddonDef export, embedded version 1.1.2.1697, attempt 1, run 49027948263 and exact commit independently verified; DLL SHA-256 `bee346c6251fb040faef3a66efceaa2ff07e832458823d0c64750f873652b632`. LICENSE and THIRD_PARTY_NOTICES.txt match the committed Git blob hashes. No production provisioning, release, main merge or owner-operated Nexus/in-game acceptance.

D6 owns additional aquatic, stance-dependent Revenant and companion field qualification; D3 does not infer unavailable fields. Final paired qualification must exercise the released provider's exact semantic all-template response (including unavailable templates), independently selected build/equipment combinations in Characters and Compare, manual refresh, active recognition, close/reopen and character/context transitions. No new ABI, schema or acquisition worker. Independent lead acceptance and final owner-operated testing remain separate.

### D3.1 — semantic build conflict retention accepted

D3-F1: selection disagreement and body disagreements now have independent ownership; a bounded semantic-tab body table is reconciled through the existing receipt mask for both active and inactive observations. Selection changes, inactive demand retirement and positive receipt expiry do not erase body conflicts. Exact tab comparisons can resolve their own fields even when the API selection differs. Publication copies protective state independently of display demand; recognition drops inactive positive bodies only. Comparison keys include the applicable body conflict mask. Existing context, credential and API revision gates remain authoritative.

**Historical equipment finding (addressed by D2.2 below):** active equipment slot differences in configurationConflicts.equipment are not keyed by semantic template; inactiveConflicts belongs to one demand and is only published while that demand matches. EquipmentDifferences also returns after active selection disagreement. A selection-only activation of a previously contradicted inactive equipment tab can therefore hide its slot contradiction, while an old active slot contradiction can remain attached to a later active template. Lead should coordinate a targeted equipment correction with D5; D3.1 does not change this domain.

**D3.1 qualification (2026-12-12).** Runtime `0138817544be6573b9a12552bfbf513dc18c6655`; [Windows #1699](https://github.com/abeachco-git/alter_ego/actions/runs/49030328930), attempt 1, [DLL artifact 16640283906](https://github.com/abeachco-git/alter_ego/actions/runs/49030328930/artifacts/16640283906), [metrics 16640628100](https://github.com/abeachco-git/alter_ego/actions/runs/49030328930/artifacts/16640628100). All 52 native regressions (including composable loadouts and database core), ASan/UBSan, SQLite benchmark, UCRT DLL, embedded identity/assets and distribution gates passed; [lifecycle #122](https://github.com/abeachco-git/alter_ego/actions/runs/49030328976), [dependency #1705](https://github.com/abeachco-git/alter_ego/actions/runs/49030328942), [public seed #868](https://github.com/abeachco-git/alter_ego/actions/runs/49030328969), [Wiki #483](https://github.com/abeachco-git/alter_ego/actions/runs/49030328992) passed. Independently downloaded 6,859,383-byte ZIP SHA-256 `06249fda595876381516c8c87acc14144bdc9c6d4f80a654fa017edf0e011908` matches GitHub digest; all CRCs valid; actual 10,510,848-byte PE32+ x64 UCRT DLL, GetAddonDef export and embedded version 1.1.2.1699, attempt 1, run and exact commit verified; DLL SHA-256 `1ecbc0887f9cc453178f3d386d9c54dbd1f3562390bb05e0c5331be187eee519`. LICENSE and THIRD_PARTY_NOTICES.txt match committed Git blob hashes. Metrics ZIP SHA-256 `b26eb18ef2f85d9b207fe4d4310fe0f6a34d393d5a4757f6ba3a2ada62105ce3` matches published digest, all CRCs valid. Intermediate #1698 passed 52 native tests but failed Windows compilation on legacy presentation references; `0138817` corrected those references without changing equipment acquisition. No owner-operated Nexus/in-game testing, production provisioning, publication or main merge. The character weapon-skill and Ranger membership consumers now query the exact applicable build tab; no inactive display body enters active recognition. Independent D3.1 lead audit passed; D3 accepted. The lead independently reproduced the equipment counterpart and authorized D2.2; D5 private appearance research remains separate.

### D2.2 — semantic equipment conflict ownership qualified for lead audit

Builds and equipment now share `TemplateConflicts<Body>`: independent selection differences and bounded bodies indexed by semantic template. Builds preserve D3.1 field masks. Equipment bodies hold independent position masks for occupancy, base identity, stat, upgrade and infusion. Exact-tab body comparison proceeds even when active selection differs; existing legacy shared relic comparison remains limited to the retrieved active template, with ambiguous and physical-supplement rows excluded. Raw positive contradictions remain protective on failed or rejected admission; agreements require the exact receipt and dependent fields require the admitted same base ID. Partial collections never establish complete equality, and existing multiplicity/capacity-qualified complete collection helpers remain in use. An admitted replacement or explicit empty base establishes its own base/occupancy comparison and retires only the superseded position's stat/socket conflicts; retirement is not agreement on the replacement's attributes. The retrieved API revision pins the comparison base identity. No new ABI, schema, acquisition, cadence or worker. The existing equipment visible-demand lease/retirement and build frame retirement policies are unchanged; protective publication no longer depends on either lease. Automatic recognition drops inactive positive display bodies, not protective conflicts; Characters and Compare query applicable masks and both comparison cache paths key on individual selected-position masks. The manual API-refresh preflight and independent domain cadence are unchanged. Regression exercises the lead reproduction in both directions, exact selection/body and tab/slot isolation, independently admitted and rejected replacements, explicit empty items and collections, dependency/partial/multiplicity rules, demand cancellation/expiry/reopen, shared publication fence, cache invalidation even with unchanged aggregate conflict, and stale-API recognition protection. All accepted D3.1 tests remain.

**D2.2 qualification (2026-12-12).** Runtime `17ab4d4759604a84c80ac84d486cd978e03a56cd`; [Windows #1700](https://github.com/abeachco-git/alter_ego/actions/runs/49032071310), attempt 1, [DLL artifact 16641855823](https://github.com/abeachco-git/alter_ego/actions/runs/49032071310/artifacts/16641855823), [metrics 16642045130](https://github.com/abeachco-git/alter_ego/actions/runs/49032071310/artifacts/16642045130). All 52 native regressions (including composable loadouts and database core), ASan/UBSan, SQLite benchmark, UCRT DLL, embedded identity/assets and distribution gates passed; [lifecycle #123](https://github.com/abeachco-git/alter_ego/actions/runs/49032071445), [dependency #1707](https://github.com/abeachco-git/alter_ego/actions/runs/49032071311), [public seed #870](https://github.com/abeachco-git/alter_ego/actions/runs/49032071312), [Wiki #485](https://github.com/abeachco-git/alter_ego/actions/runs/49032071299) passed. Independently downloaded 6,860,688-byte ZIP SHA-256 `3fab8d1c080145169c80787a9e3f2d8f4b4958f60fc2ffa889c414ea615ce287` matches GitHub digest; all CRCs valid and expected members present. Actual 10,511,360-byte PE32+ x64 UCRT DLL, GetAddonDef export, embedded version 1.1.2.1700, attempt 1, run 49032071310 and exact commit independently verified; DLL SHA-256 `f429829b1ace77a766dc53084bbbb8a1af6e54ed6f81891983c15e0e3ce879fa`. LICENSE and THIRD_PARTY_NOTICES.txt match the committed Git blob hashes. Metrics ZIP (2,114 bytes) SHA-256 `3ce3dcd1f91bce9eed0ce43a4f71e790a1836642187b290db756e71018824582` matches published digest, all CRCs valid, three JSON files parsed and identify the same commit. Benchmark and Wiki rotation JSON parsed. No owner-operated Nexus/in-game testing, production provisioning, publication, legacy Fast Load removal or main merge. Independent D2.2 lead acceptance remains open.

### D7 Vault host reconciliation checkpoint

Current API objective snapshots are projected only within their verified period; daily/weekly expiry hides the prior period at reset, independently of the existing API grace. Known expired Special periods and pending rollover are excluded. A verified empty response is distinct from unavailable data. Daily/weekly completion chest presentation uses retrieved API meta progress and claim state, not the individual Live observations or reward amount as proof of a claim. The existing Vault frame departure hook retires queued Live demand and display receipts; reopening establishes a new demand epoch while the existing worker owns any in-flight claim. Credential/identity, period and typed response gates remain. No new polling worker or ABI change. Exact qualification and owner acceptance remain separate.

D7 follow-up: endpoint authorization failures isolate their own section; an authentication failure blocks all sections until separately verified. Batch start does not erase denials, unrelated success does not clear another section's denial, and current linked progression credentials remain mandatory for Live receipts. The existing footer presents denied access separately from unavailable data. Any verified season-end change fences in-flight Special responses without changing daily/weekly reset calculation. These are authorization and response-evidence distinctions, not claims about actual account entitlement.

**D7 host qualification (2026-12-12).** Exact runtime `8a1feccefcb5112998f663134860e66f52b18077`, [Windows #1703](https://github.com/abeachco-git/alter_ego/actions/runs/49036071541), [artifact 16643276821](https://github.com/abeachco-git/alter_ego/actions/runs/49036071541/artifacts/16643276821): 52/52 native regressions, ASan/UBSan, SQLite benchmark, UCRT and distribution checks passed. Lifecycle, dependency inventory, public seed and Wiki workflows passed. Independently checked archive SHA-256 `52050bce90038a2299ba8170ea97fb8565209874e31b6d5ae099d5055c56f969`, all six member CRCs, PE32+ x64 DLL, GetAddonDef export, UCRT imports, embedded version 1.1.2.1703, run and full commit. DLL 10,512,896 bytes SHA-256 `0498d887e48149da7366b3e1fc26c9e45e0efd9667998d1103d28fd91ae80097`; license and third-party notices match source blob identities after newline normalization. Supported host changes ready for lead audit; group completion chest and account entitlement remain unqualified by Live and API fallback is retained. Exact in-game rollover and owner acceptance remain outstanding. No ABI change, publication or main merge.

D7 follow-up: manual Vault refresh requests one Live observation bound to the current visible gameplay context, after the existing API batch settles. It bypasses automatic cadence only for that explicit request; identity, current-period, API eligibility, single-flight and typed-result guards remain. Departure, account/context replacement, unavailable capability or missing eligible coordinates retire the request. The daily group counter observation confirms individual reward-claim progression; the group chest's actual status stays API-owned, without inferring complete native membership or group reward state.

**D7 final host qualification:** exact runtime `386e5e8972ca4373c7844ee3af58e79c9c3158c9`, [Windows #1705](https://github.com/abeachco-git/alter_ego/actions/runs/49047683133), [artifact 16648181859](https://github.com/abeachco-git/alter_ego/actions/runs/49047683133/artifacts/16648181859). All 52 native regressions, ASan/UBSan, SQLite benchmark, UCRT and distribution checks passed; dependency and seed verification passed. Lifecycle passed at runtime-equivalent 63bd0229; subsequent change renames only a test fixture local. Archive digest independently matched `b026a0369dd0f5fb864a4e5e35196550353326019019bb78f69ea5b7ca6ee328`; six member CRCs clean. DLL 10,513,920 bytes SHA-256 `359ac0b7b5c82ff9a6a84d8b9d877e1327254056cd0d42cf208c30fddf6c7cb0`, embedded commit/run/version 1.1.2.1705, PE32+ x64, GetAddonDef and UCRT imports independently verified. Host scope ready for lead audit. Remaining group chest/actual entitlement native evidence and in-game acceptance are not claimed complete; API fallback retained. No ABI change or publication.

D7 Daily counter follow-up: current display-only, unique API-matched coherent claimed objectives provide a conservative lower bound on Daily completion-chest progress when ahead of the API meta counter. Completed-but-unclaimed rows and unresolved Live-only additions cannot advance this lower bound. The API-owned threshold and actual group claim state are unchanged; threshold attainment is not proof of an unclaimed or claimed group reward. No persistence, new read, cadence or ABI change. Weekly remains API-owned rather than independently asserting unobserved counter semantics. The owner accepts the Daily rollover evidence for shared period-policy qualification; separate weekly and seasonal live transitions are not required for D7 completion.


### D5 — typed equipped-skin receipt foundation

The existing equipment projection now admits a positive skin only through the public skin catalog and the canonical exact slot/type/weight/weapon matcher, with no inference from item defaults or ownership. Cache revision 9 preserves revision 8 observations and adds a positive single-value Skin kind at stable semantic coordinates; only skinnable positions, exact base dependencies and existing receipt/API watermark arbitration are accepted. Admitted projections retain skin without importing dyes; the exact-template conflict owner now tracks independently admitted skin changes and retires the dependency on admitted base replacement. Missing/unknown/rejected skin cannot settle a contradiction. No ABI change, polling change or private research in public source. Comparison/Fashion presentation and capture ownership review, exact Windows qualification and paired compatibility remain outstanding. Production skin emission is not activated by this host checkpoint.

D5 presentation follow-up: existing equipment projections display admitted skins, request visible skin metadata and label retrieved-only skin fallback. Dye arrays are never borrowed into partial Live equipment. Default skins are not labeled transmuted merely because the base item name differs. Wardrobe capture/export stays explicitly retrieved-only because its wire format cannot represent unknown dye channels independently of removal. An incompatible current base, empty position or positive skin (or retained appearance/base conflict) prevents the common wardrobe link builder from exporting stale or mixed appearance; matching retrieved appearance can still export its existing partial look. Active Fashion copy follows the observed selected equipment tab where available. No saved Fashion template claim, dye acquisition, new poll or ABI change. Full Live appearance export remains dependent on D9 and compatible evidence.

### D7.1 — lead corrections: response admission

The same locked admission snapshot now determines current daily/weekly epoch, Special expiry/revision, rollover age and successful section timestamp. An obsolete objective response is rejected without changing valid prior data or establishing new-period freshness. Current-credential 401/403 evidence is period-independent: 401 remains account-wide, 403 section-scoped, and the existing 15-minute authorization retry is retained through period cleanup rather than replaced by ordinary rollover retry. Account, credential, cancellation, generation and section-terminal gates remain unchanged. Production-used admission/retry helpers are covered at daily/weekly boundaries, Special expiry/revision, grace and unaffected sections. No changes to accepted Live counter, demand, identity, persistence or ABI; combined successful host qualification recorded in D5.1 below.

D5 peer-contract regression: legacy and current positive-skin equipment payloads exercise the same existing scoped host reader, preserving base/stat data and rejecting skin on a nonoccupied position. Exact ABI and validation header blobs are identical between pre-D5 host, current host and activated provider. Additional same-base distinct-template skin receipt, ordinary weapon/aquatic armor and wrong weapon-family tests. These are source and synthetic payload compatibility checks, not an assertion that both exact DLLs have run in game. The account-cache benchmark now explicitly applies revision 9 rather than stopping at revision 8; earlier native suites passed 52/52 before the benchmark rejected the version. No runtime source change in this regression checkpoint.

### D5.1 — canonical wardrobe export correction

Wardrobe preview, copy/share and saved Fashion capture use the common retrieved-only wardrobe builder. Its portable projection resolves each semantic exact-template row once, rejects ambiguous duplicate semantic rows, excludes physical supplements and tab-zero rows from appearance, and validates the same row and effective skin it encodes. Explicit Live emptiness cannot resurrect a historical row; incompatible retrieved occupancy/base/skin blocks export, while absent Live appearance preserves compatible retrieved skin and dyes. Existing shared-relic comparison and ordinary equipment display are unchanged. Unknown Live dyes are not turned into removals, and historical dyes are not encoded without their resolved skin. Regression checks the actual projected wardrobe and encoded/decoded link, collection order, template-specific skin/dye data, duplicate and physical supplement handling, and explicit empty and unavailable states.

Exact corrected host runtime `baeda176dc8dc0d124b665f4d9d8ade261d94b6b`, [Windows #1712](https://github.com/abeachco-git/alter_ego/actions/runs/49052043367), [artifact 16648834953](https://github.com/abeachco-git/alter_ego/actions/runs/49052043367/artifacts/16648834953). All five exact-commit workflows passed, including 52/52 native regression cases (loadouts.composable_loadouts passed), ASan/UBSan parser qualification, SQLite benchmark, Windows GCC UCRT build, embedded identity and distribution checks; [lifecycle #133](https://github.com/abeachco-git/alter_ego/actions/runs/49052043370) passed all three jobs. Independently downloaded ZIP 6865940 bytes SHA-256 `8d59dbf57b39ad8fd76793add22beb0e0e649d6baa2616c2bf313853b06643db`, all six member CRCs clean. Actual AlterEgo.dll 10520576 bytes SHA-256 `3ea0e16d1949d33a40fdf17545fe1e6a680177234238a7c0fd1d838c054da076`; PE32+ x64, system/UCRT imports, GetAddonDef export, embedded version 1.1.2.1712, exact commit/run. LICENSE, THIRD_PARTY_NOTICES and Wiki rotations match exact source Git blob IDs after newline normalization. Exact private paired authenticated loader qualification passed both jobs for this host and the unchanged qualified provider; private details stay in the private repository. This combined host qualification includes accepted D7.1 authorization/rollover corrections; it supersedes their pending qualification wording. D5.1 engineering and verified delivery complete, ready for independent lead acceptance. No claim of actual game/Nexus acceptance or publication. Concurrent D8 source changes after this exact runtime remain a separate qualification.

## D8 — inventory and storage source checkpoint

`babff29cb92c39ed65ffb947f6a576c79a8e908e` uses shared presentation helpers for list and selected group: observed unknown quantity remains visible without a numeric count, retrieved API subtotal is labelled separately, and selected-account detail cannot borrow another account's count. `0e0a8065672d524ef0e45bcdd288052d1d6ae29f` stores qualified bag parents before dependent item observations in the same transaction; replacement/explicit empty retires older dependent Live coordinates, qualified smaller extent retires only excluded coordinates, and stale child replies cannot restore retired evidence. An unchanged parent or omitted position does not establish removal. API snapshots are not deleted. Regression cases include scope-specific quantity labels, unknown quantity, parent change, shrink, missing child, stale replay and cancellation. Existing API fallback, demand policy and typed interface remain unchanged.

Remaining audit: incomplete same-item observation must not silently resolve an earlier comparable quantity contradiction. Exact [Windows #1715](https://github.com/abeachco-git/alter_ego/actions/runs/49052517039), [lifecycle #136](https://github.com/abeachco-git/alter_ego/actions/runs/49052517117), actual artifact verification and paired qualification are pending. No complete coverage, owner acceptance or publication asserted.

## D6 — build evidence and retrieved capture integrity

Positive qualified build positions now contradict explicit retrieved empty positions; omitted values remain unknown. The existing active/inactive semantic template owner, receipt fences, API fallback and partial comparison rules are unchanged. Retrieved fixed-layout build links require recorded specialization, trait, terrestrial/aquatic skill and applicable companion coordinates; unknown and unresolved coordinates cannot silently become clears. Saved capture blocks only the owning base or skill component (or complete Loadout) when its fixed representation cannot preserve unknown values. Independent equipment and other component operations remain available. No new acquisition, ABI, persistence schema or cadence. Aquatic, stance-specific and template-specific pet Live fields remain unsupported by the current typed build contract; no inferred values.

Exact combined runtime `40d185afb4c86169107c0a2ecfe00605a4263669`, [Windows #1717](https://github.com/abeachco-git/alter_ego/actions/runs/49052705284), [lifecycle](https://github.com/abeachco-git/alter_ego/actions/runs/49052705299). First explicit-null correction `591c13871db155ab5f71f8dd89db04b60f3b0f1a` passed all five exact workflows, including [Windows #1713](https://github.com/abeachco-git/alter_ego/actions/runs/49052271330). Final combined build, actual artifact verification and exact paired qualification remain open at this checkpoint. No game acceptance or publication.

## D8.1 — quantity correctness and contradiction retention

The existing private coordinate keeps its current occupancy and display quantity. Cache revision 10 adds a foreign-key child with the exact coordinate, item, last comparable positive quantity and observation timestamp for unknown-after-known, or a NULL protective marker for an independently observed incompatible occupancy transition without a new comparable quantity. The child is used only in contradiction reconstruction, never in current Live display or physical stock. Known comparable quantity, explicit empty, replacement, authoritative newer/equal API observation and legitimate parent retirement reconcile evidence without transferring old quantity. Unchanged missing observations do not establish agreement or emptiness. Foreign-key cascade retains transactionality and existing identity/maintenance behavior. Previously erased quantity evidence in a pre-migration unknown row is not reconstructable; no guessed backfill. The concurrent D6.1 migration 11 follows revision 10.

The positional wire intentionally disallows occupied known zero: qualified removal arrives as explicit empty position. Unknown occupied quantity remains visible without numeric count. Material and wallet are semantic aggregate balances and admit known zero; unqualified or omitted values remain unavailable. Material zero overrides older API stock for the same item without manufacturing binding; wallet newer zero replaces positive per currency. Retained API stock is identified in list/group/detail, durable scope contradiction prevents usable stock, transfer and sale eligibility, current material zero is inspectable in Physical or alongside retrieved items, Live-only Wallet Physical and item availability/Find paths admit current qualified observations. Existing stock owner, receipt cadence, API fallback and ABI unchanged.

Exact runtime candidate `b43dca2f399945b8a1e27f3c8573ce96c72b9dad`, [Windows #1722](https://github.com/abeachco-git/alter_ego/actions/runs/49053806609). Earlier #1718 failed test compile and namespace correction is included; no assertion relaxed. Expanded portable/database regressions include unknown retention across reopen, exact/equal/older timestamps, newer API reconciliation, occupancy replacement, movement, multiple bags, rollback, binding rejection, parent cascade, positive-zero-positive material and wallet and stock freshness gating. Existing D8 shrink and cancellation tests retained. Final exact Windows, sanitizer, SQLite benchmark, lifecycle, private interoperability and actual DLL verification remain pending at this checkpoint. Secondary collections, speculative inventory instance metadata and additional Ranger ownership research are owner-deferred. No new capture, ABI, production provisioning, publication or game acceptance.

Exact #1722 native regression, sanitizer executable/step and SQLite benchmark passed; Windows DLL compilation remains in progress and no artifact was listed at checkpoint. Runtime-identical predecessor 3348061 lifecycle #141 initially failed strict MSVC typed-module resource equality (live_module.cpp:400); failed-job rerun passed all three jobs without waiver. Private exact [pair](https://github.com/abeachco-git/live/actions/runs/49053860384) passed both jobs; [foundation](https://github.com/abeachco-git/live/actions/runs/49053860398) passed. Independent changed DLL verification remains open.

Final D8.1 engineering qualification: exact host `b43dca2f399945b8a1e27f3c8573ce96c72b9dad`, [Windows #1722](https://github.com/abeachco-git/alter_ego/actions/runs/49053806609), 52/52 native regressions, ASan/UBSan, SQLite benchmark and GCC UCRT build passed. Independently retrieved [artifact 16650759238](https://github.com/abeachco-git/alter_ego/actions/runs/49053806609/artifacts/16650759238): ZIP 6873442 bytes SHA-256 `02e216fb9caa02be976a11e227ec9ddeac95c794c7b9377fdc18048f047e1e53`, all six member CRCs clean; AlterEgo.dll 10534400 bytes SHA-256 `f3bb6ea20f2d4570624d51d0a48d26110f8f15bed04d4b5561a3978b5b8b95ae`. Actual PE32+ x64, GetAddonDef export, system/UCRT imports, embedded version 1.1.2.1722 and exact commit/run verified. LICENSE, THIRD_PARTY_NOTICES and Wiki rotations match exact Git blob IDs after newline normalization. Runtime-identical predecessor lifecycle #141 passed all three jobs after failed-job rerun; initial resource equality failure retained. Exact private pair #14 and foundation #90 passed; later D6.1 combined #1723 and lifecycle #142 also passed. D8.1 engineering and verified delivery complete; independent lead acceptance pending. No live acceptance or publication claimed.

### D6.1 — retrieved build evidence round-trip

The lead accepted D6's principal comparison/export safeguards and reproduced loss of explicit-empty specialization, trait, terrestrial and aquatic evidence after private-cache restoration. `CharacterBuildCacheCodec.h` is the production encode/decode owner shared with the native database test. AE1C revision 11 adds one nullable bounded mask, after D8.1 revision 10. All historical zeroes without that evidence remain unknown. Explicit flags cannot contradict numeric fields or stand for omitted coordinates. Existing pet/legend/weapon representations, equipment rows, active/inactive tabs, identity and scope clocks are preserved; no native acquisition or ABI changes. Full/incremental transactions and the exact predecessor migration are covered; fixtures check capture, derived native link bytes and positive Live contradiction equivalence before and after restoration, including all four lead cases, mixed unknowns, malformed writes and rollback. Exact combined runtime `d037bc4e54a319986f6dbe697e42f45aed209a57` [Windows #1723](https://github.com/abeachco-git/alter_ego/actions/runs/49053831716), [lifecycle #142](https://github.com/abeachco-git/alter_ego/actions/runs/49053831690). Qualification and actual DLL verification remain pending at this source checkpoint.

D6.1 verification progress: exact final `d037bc4` passed native offline regressions, ASan/UBSan and SQLite benchmark, all auxiliary push workflows, and the lifecycle #142 rerun. First lifecycle attempt failed the unchanged MSVC typed-module before/after handle/thread equality assertion (`live_module.cpp:400`, job 150888948084); exact failed-job retry passed, with both original UCRT jobs already passing. No threshold waived or root cause established. Exact paired private authenticated loader run passed. Intermediate Windows #1721 at `3348061` passed; independently retrieved [artifact 16650947777](https://github.com/abeachco-git/alter_ego/actions/runs/49053760226/artifacts/16650947777), ZIP 6873436 bytes SHA-256 `0b102aae60c7ebdb6df108b3446edd9964b9a1d16d810633e25a283869c50827`, six CRC-clean members; DLL 10534400 bytes SHA-256 `8d07a09bfea92083a0329a245c1207f415d7e49b5fafc35c1ef59a5bc778dab4`, PE32+ x64, exact embedded commit, GetAddonDef export and system/UCRT imports. Notices and Wiki rotations match the source blobs (newline normalization). Final Windows #1723 compilation and artifact retrieval remain open; intermediate binary is not final combined delivery. No live game acceptance.

**D6.1 final delivery:** exact host `d037bc4e54a319986f6dbe697e42f45aed209a57` [Windows #1723](https://github.com/abeachco-git/alter_ego/actions/runs/49053831716) passed all required gates, with lifecycle #142 passing on exact retry and private interoperability #15 passing. Independently retrieved [artifact 16649979768](https://github.com/abeachco-git/alter_ego/actions/runs/49053831716/artifacts/16649979768): ZIP 6873206 bytes SHA-256 `1af62328544be1f8a079436231e186750f5deacc1c5797379ab5b40836f431a5`, six CRC-clean members; DLL 10534400 bytes SHA-256 `3bd77909da1c37c00749004f92f32ae8809dacdb026e619c64894693934cc04a`, PE32+ x64, GetAddonDef, system/UCRT imports, exact commit/version/run embedded in ASCII and UTF-16, license/notices/rotations match source blobs. Supersedes earlier D6/D6.1 pending host delivery entries. Ready for independent lead acceptance; no game acceptance or publication.


## Package D acceptance baseline and D9 opening (2026-12-12)

D1, D2.2, D3.1, D4.8, D5.1, D6.1, D7.1 and D8.1 are independently accepted per the D9 assignment. This supersedes older pending-audit status. Host runtime `d037bc4e54a319986f6dbe697e42f45aed209a57`, [Windows #1723](https://github.com/abeachco-git/alter_ego/actions/runs/49053831716), and previously qualified paired interoperability remain the accepted baseline; account cache revision 11. Retain prior intermittent lifecycle failure evidence for the separate follow-up. D9 is open: additional ordered appearance and build evidence remains conditional on qualified typed observations and exact ownership. Preserve existing retrieved API fallback and do not infer missing values. This is documentation only; no new runtime delivery, game acceptance, publication or main merge.

D9-06 compatible host correction candidate: an explicitly known-zero specialization declaration cannot be treated as an omitted declaration and reconstructed into a positive specialization from its traits. The shared catalog-qualified line resolver now rejects contradictory declarations, retaining independently qualified skills and existing protective conflict evidence. No Live zero semantics are newly admitted; no ABI, schema, polling or provider change. Active/inactive production-helper fixtures cover unknown/matching/mismatched/known-zero declarations, partial projection, comparison, receipt fields and retained contradictions. Exact host qualification and artifact verification pending.

D9-02 compatible retrieved appearance correction candidate: the character equipment tooltip used the count of usable default dye positions as an index limit, hiding valid later positions after a hole. The shared bounded dye-position helper now preserves positive ordered character observations in tooltip and retrieved wardrobe encoding, including duplicates and holes, independently of default layout counts. Saved Fashion applicability continues using the existing position-aware helper, now in the same small core. No new Live dye acquisition, ABI, cache schema, default/removal inference or complete Fashion claim. Exact host qualification and artifact verification pending.

D9-02 retrieved-data admission candidate: shared bounded positional parsing for character API and account cache keeps positive public dye IDs, Dye Remover identity (1), ambiguous null/legacy zero and unavailable/invalid positions separate. Invalid optional dye values do not invalidate independent equipment observations; oversized or non-array fields are unavailable. No account schema change: legacy integer arrays round-trip, with -1 for unavailable positions. Tooltip labels an explicit remover identity separately from positive color swatches without claiming channel applicability. Public endpoint documentation distinguishes optional dyes and nullable positions; neither omitted fields nor null alone establish removal. Existing partial retrieved wardrobe encoding convention is unchanged (not proof of a complete appearance). No new provider capability or negotiated ABI advertised. Exact qualification pending.

D9-02 staged contract synchronization: the public typed 1.3 appearance row preserves the exact 1.2 equipment prefix and appends four ordered channels with separate applicability and positive identity, including explicit remover on a qualified applicable channel. Shared scope/row validation and the existing staged read helper accept the new type; existing manifest negotiation continues admitting only qualified older revisions. One extended scoped equipment operation will replace the older pointer in a future qualified 1.3 table, avoiding duplicate polls. No private implementation, research evidence, or identifiers transferred. No new capability advertised or actual runtime appearance acquisition yet. Exact regression and paired qualification pending.

### D9-02 integrated appearance candidate

ABI 1.3 adds a separately negotiated ordered four-position appearance row; ABI 1.2 layout and behavior remain unchanged. The authenticated exact capability mask is 8063. The equipment worker selects one scoped operation and adapts legacy rows with unknown channels. Public catalog geometry uses coherent default and race/gender override observations. Cache revision 12 preserves historical records and admits individual channels only with the same base and skin receipt; replacement retires incompatible dye facts. Current receipt projection, per-position contradiction reconciliation, tooltip and exact-template wardrobe workflows distinguish positive color, remover, inapplicable and unavailable. Unqualified positions remain unavailable; partial appearance is not complete Fashion coverage. Exact Windows and paired qualification remain pending.

### D9.1 — effective skin and dye fallback protection

The independent lead accepted D9's architecture and reproduced two host-only fallback defects. The canonical effective retrieved skin resolver now uses exact verified public base-item metadata only for the retrieved default convention; null/invalid retrieved skin remains unavailable through the existing nullable cache column, and missing Live skin is never defaulted. Each receipt-qualified dye protects its exact template/slot/base/skin/channel against non-equivalent retrieved fallback, including ambiguous or absent retrieved channels. Unknown retrieved evidence receives an export-only exclusion, separate from positive equipment contradictions and unrelated recognition/fallback. Qualified current colors, removers and inapplicable positions can still be encoded; absent current evidence cannot manufacture removal or revive a protected old color. Durable newer-than-API dye history reconstructs protective exclusions on the existing configuration worker only, with matching retained base/skin dependencies, never a fresh positive projection. Newer authoritative equipment API watermarks supersede history; rejected receipts cannot clear protection. The Characters and Library wardrobe actions share the same projector and unavailable explanation. Legacy retrieved-only wire conventions, ABI, revision 12 schema, polling, and provider runtime remain unchanged. 

Exact runtime `e1a64fde388e1aa6d4d83f3fe9872d3d9dde80c2` passed [Windows #1739](https://github.com/abeachco-git/alter_ego/actions/runs/49063988006) (52/52 native regressions, ASan/UBSan, SQLite benchmark, Windows GCC; all auxiliary workflows passed). Lifecycle #156 passed on runtime-identical `876824b`; final correction affected only database test compilation. Exact final authenticated paired qualification passed both jobs. Independently retrieved [artifact 16654483962](https://github.com/abeachco-git/alter_ego/actions/runs/49063988006/artifacts/16654483962): ZIP 6888853 bytes, SHA-256 `5a42fe8be810f04f6be527c7190df81e16c84352116db046eb6db04cae1ee02b`; six CRC-clean members, DLL 10563584 bytes SHA-256 `cbfdf0bcfd53523079d1c2dcf8290ec6f5b46d98e1ef0127c453bf4e5f4e10c9`; PE32+ x64, GetAddonDef export, system/UCRT imports, exact embedded commit/version 1.1.2.1739/run and notices/rotations verified against source. Both lead reproductions pass: qualified 42 still encodes; subsequent unavailable dye blocks stale 10 or manufactured 1. Engineering qualification complete, independent lead acceptance pending. No production publication or in-game acceptance.

## D10.3 — exclusive manual loading route (source checkpoint)

All host character loading menu actions now require the admitted companion Fast Load capability, including when production trust is unprovisioned. No local dispatch fallback remains. The exact gameplay context and registry target binding are captured at the click and rechecked at confirmation and dispatch; obsolete confirmation approvals are cleared. The existing manual transaction, mode preferences, pending outcome and no-retry contract are retained. The legacy roster sampler is temporarily limited to the Characters view for its existing location tooltip; it is not an alternate load dispatcher. Typed location acquisition and final removal of GameMemory, obsolete dependencies and tests remain open; this is not D10.3 qualification or owner acceptance. No provider contract, trust or publication changes in this checkpoint.

### D10.3 — independent roster location and legacy retirement candidate

Provider ABI 1.4 extends the unchanged 1.3 table with an independent read-only location operation (exact authenticated mask 16255). The host imports only the public headers, negotiates the exact signed ABI, checks ownership of the new function pointer and validates staged replies independently of manual load receipts. A continuous hover interval is scoped to a same-account registry-qualified character, credentials, context and management generation; frame retirement, replacement, expiry, loading and invalidation prevent late publication. The existing one-second gameplay observer schedules at most one location attempt per five seconds on the existing owned worker group, after configuration admission, with no hover-thread provider call. Display receipts expire after ten seconds; positive map IDs use the local public geography cache first and then bounded public map-name retrieval with five-minute retry; numeric fallback is immediate. An in-flight location acquisition returns explicit BUSY to a new manual request before submission rather than running concurrent provider transactions; no automatic retry. Legacy GameMemory headers and obsolete layout-specific regression fixtures removed from the candidate. No production trust, signing, publication, or main merge. Provider source `15005df031939fe9736d2d4609979dbcc1504883` passed private foundation #108; host load-routing source `07690d5778b061d67d8b74c263068abcb23bf147` passed Windows #1761 and lifecycle #176. Final host and paired binary qualification, independent archive verification and later owner-operated in-game location corroboration remain outstanding.

### D10.3 — engineering delivery and residual acquisition audit

Exact host runtime `ae5488f3f04c57c7ec47034ddcd8d2dead346eed` passed [Windows #1763](https://github.com/abeachco-git/alter_ego/actions/runs/49120667571), [lifecycle #178](https://github.com/abeachco-git/alter_ego/actions/runs/49120667633), dependency and both seed verification workflows. [Private paired #28](https://github.com/abeachco-git/live/actions/runs/49120769689) passed the exact host and provider pair, including prior provider and host compatibility. The private provider runtime `15005df031939fe9736d2d4609979dbcc1504883` passed foundation #108; subsequent workflow-only foundation #109 passed. No runtime source change is required for this documentation checkpoint.

Independently downloaded [host artifact 16678827616](https://github.com/abeachco-git/alter_ego/actions/runs/49120667571/artifacts/16678827616): 6,906,936-byte archive SHA-256 `1f1b42111d1b9629cd44e1a1539f15b4da944321c702356ff0bccbb307f9c600`, six CRC-clean members; 10,593,280-byte PE32+ x64 DLL SHA-256 `4c21e9fff7b032ae6a7d5f53badb8e0fca8a3cb5a8eae9ab5b1717a410a4bd81`, GetAddonDef export, UCRT/system imports, embedded exact commit (ASCII/UTF-16), version 1.1.2.1763 and run identity; license, notices and rotations match committed Git blobs. Metrics archive 16679340899 matches SHA-256 `7a2d0a6a3649b58fee095b416546877f16e124c16b1f645fa8855bd31796550a`; all three JSON members identify the exact host. Provider artifact 16678498516: 4,807,721-byte CRC-clean archive SHA-256 `6947dde5a49b66fc9790869b008cab3b1106a76082fea7131a52715ca9a08556`; 295,936-byte DLL SHA-256 `c7373bc04d06e8c590673e6114cec0fc5d4c86a229a7b1dd056ed6a6cf89a303`, exact provider commit and build-info match. Private artifact remains on the private repository.

The exact host tracked-source search in [private workflow #29](https://github.com/abeachco-git/live/actions/runs/49123061031) passed its dedicated audit step; independently downloaded inventory artifact 16679623492 matches SHA-256 `42ff5988b427db4b5fa8ecd32f5a7bf59e559332c886966d8ed09d133a2170f3`. All 54 matching lines reviewed (3 application source, 21 tests, 20 vendored, 8 historical/current documentation, 2 CI). Application matches are authenticated Live module existence/export lookup and installer process lifetime query (PROCESS_QUERY_LIMITED_INFORMATION/SYNCHRONIZE). No retired reader, local dispatch, direct process-memory read/write, remote thread creation or game executable lookup in application source, includes or tests. Historical records are not executable dependencies. Linker map independently corroborates absent legacy symbols and read/write process-memory imports; VirtualProtect/VirtualQuery originate only from MinGW runtime relocation. Existing supported Nexus/MumbleLink integrations remain. No other independent game-memory acquisition path was identified by the tracked-source pattern inventory, entry-point review and binary inspection; this is not a formal proof against arbitrary indirect pointer access. The exact already-qualified host/provider pair is unchanged by the audit-workflow addition. The supplemental workflow's repeated build jobs were still running when the dedicated audit passed; #28 supplies the actual paired qualification.

Engineering implementation, cleanup, artifact delivery and targeted residual acquisition audit complete; ready for independent lead acceptance. Production trust remains unprovisioned. Live-game active/inactive map semantics (including the previously observed roster field), tooltip responsiveness, loading/confirmation transitions, and Nexus unload remain owner-operated Package E acceptance scenarios. No signing, production publication, or main merge.

### D10.3.1 — roster location hover responsiveness source checkpoint

Independent lead accepted D10.3 architecture and reproduced the single-hover receipt defect. The existing location helper now retains the bounded accepted same-account roster, with each row fenced by matching pre- and post-acquisition registry bindings. Unknown/invalid/omitted rows remain distinct; the renderer independently resolves the exact current address. Hover switching and brief exit/re-entry reuse the ten-second receipt; retiring demand revokes late work without clearing already accepted evidence. Context, management, credentials and manual loading hard-cancel the receipt. The existing five-second provider cadence is unchanged and claims are serial-fenced. Map-name resolution uses the existing owned location job, local geography first, deduplicated public batches and five-minute per-ID retry; numeric fallback requires no I/O. No provider ABI/runtime, trust, action authority, production publication or main merge changes. Regression coverage exercises the production demand/cache helpers; final exact qualification and artifact verification remain open. D10.4 owns private qualification infrastructure; preserve its work and coordinate exact host pinning.

**D10.3.1 engineering delivery:** Exact corrected host `3f74611f19a00e2a7a3809f77a613f1ff6a64ef0` passed [Windows #1764](https://github.com/abeachco-git/alter_ego/actions/runs/49125898425), including all 52 native regressions (presentation.selector_context exercised the production location helper), ASan/UBSan, SQLite benchmark and GCC/UCRT distribution gates; [lifecycle #179](https://github.com/abeachco-git/alter_ego/actions/runs/49125898405), dependency and both seed checks passed. [Paired #30](https://github.com/abeachco-git/live/actions/runs/49125963648) and [foundation #112](https://github.com/abeachco-git/live/actions/runs/49125963657) passed; exact unchanged provider runtime `15005df031939fe9736d2d4609979dbcc1504883` and prior compatibility preserved. Independently downloaded [host artifact 16680424265](https://github.com/abeachco-git/alter_ego/actions/runs/49125898425/artifacts/16680424265): 6,915,060-byte archive SHA-256 `5f469db260afb50d58370624fa309d20e8e0a25ce6a0b20911fc897707098e15`, six clean CRCs, 10,604,032-byte PE32+ x64 DLL SHA-256 `62a1f3533972e535de1904eec8895fdc4998f40f43f2f3443240b499d8917d71`, exact ASCII/UTF-16 commit/version 1.1.2.1764/run identity, GetAddonDef and system/UCRT imports. License, notices and Wiki rotations match committed Git blobs. Linker map contains no retired GameMemory/swap/ReadProcessMemory/WriteProcessMemory/CreateRemoteThread symbols. Metrics artifact 16681346461 SHA-256 `b04a6c4c440fc1aa4930c49243d2ccb8f6dddd8aebdb3f7a4e6f83d1f5f0d625`, all three JSON members and exact commit verified. Provider artifact 16678498516 independently retrieved and rechecked: archive SHA-256 `6947dde5a49b66fc9790869b008cab3b1106a76082fea7131a52715ca9a08556`, thirteen CRC-clean members, 295,936-byte DLL SHA-256 `c7373bc04d06e8c590673e6114cec0fc5d4c86a229a7b1dd056ed6a6cf89a303`, exact commit, x64, UCRT, expected export and build-info verified. No private runtime change.

F1 correction engineering-complete and ready for independent lead audit. Existing five-second roster cadence and ten-second receipt lifetime, same-account current-binding presentation, unknown/invalid/missing states, request cancellation, manual action authorization and legacy removal preserved. Public metadata may finish independently on the existing worker; it never extends a location receipt. The source-level/synthetic regression is not a live-game latency measurement. Actual in-game hover responsiveness and map semantics remain owner-operated acceptance. Concurrent D10.4 workflow coordination and later owner-requested revert preserved; no production trust, signing, distribution or main merge changes.

### D10.4.1 — manifest-independent ABI admission checkpoint

Owner-approved GitHub distribution and explicit manual trust replace the proposed independent publisher infrastructure in the forthcoming reconciled installer. This checkpoint separates ABI prefix validation from distribution provenance comparison and introduces a manifest-independent negotiation path: highest supported minor first; only explicit incompatible-ABI status permits a lower-minor probe; malformed successes and other errors are terminal. Retains the reviewed capability masks and pointer-shape checks. Compatibility does not authenticate executable bytes. The existing signed activation adapter is unchanged until the common installation path is reconciled. Portable regressions cover legacy and scoped negotiation, unsupported ABI, malformed success, non-ABI errors and unknown masks. Managed release discovery remains pending agreement on the D10.4.2 contract; no publication or provider changes.

**ArenaNet contract recovery (2026-12-13):** material API records may repeat the same item ID at distinct source positions. Current Live balances cannot supersede such rows without separately qualified correspondence; retain both API records and show Live evidence independently of category. A newer uniquely comparable contradiction fences the affected account/item only, preserving unrelated API stock, transfer and sale eligibility. A malformed duplicate Live selection cannot suppress API fallback. See [recovery ledger](arenanet-contract-recovery.md). Exact integrated qualification pending.

**ArenaNet wallet source recovery (2026-12-13):** the original winner-only persistence (90ff8ed1231b56b2ad4288c5596844ef9ee2d84a) lost valid API balances on Live overwrite or a complete API refresh while a newer Live balance won. Revision 16 retains the displaced independent API observation transactionally, including explicit zero and confirmed omission. Current receipt selection and existing API freshness/permissions remain authoritative; after Live expiry, disablement or identity change, all wallet presentations and affordability use the independently preserved API evidence when qualified. Existing migrated lost values remain unrecoverable until API retrieval, not fabricated zero. No acquisition, cadence, ABI or provider changes. Exact qualification pending.

**ArenaNet recovery delivery:** #1798 includes qualified material, wallet and positional-stock reconciliation corrections; exact Windows, lifecycle, dependency and both seed gates passed, DLL independently verified. Positional agreement retains separately qualified API instance evidence, while genuine item-scoped contradictions protect only affected quantities and dependent socket/bag evidence. Equipment cache recovery of positive socket markers requires exact corroborating API arrays; no Live completeness promotion. See [ledger](arenanet-contract-recovery.md) for evidence and remaining scope. Paired/owner acceptance pending.

**Equipment API follow-up:** positive source recovery #1799 passed exact CI and independent DLL verification. API omission is not universally empty (documented historical endpoint omissions); preserve missing and explicit empty distinctions. Follow-up recovers corroborated explicit empty arrays and restores independent build-only sharing when equipment is ambiguous. Exact follow-up qualification pending; no provider or acquisition changes.

**Inventory detail stability:** storage and wallet receipt metadata travels with the corresponding immutable account publication instead of being sampled independently from an already advanced worker cadence. Preserve exact row stamps, real context, capability and credential checks and hard monotonic receipt age; a successful pending replacement cannot cause the old generation's still-fresh rows to disappear. Actual expiry, invalidation, changes and failed publication remain meaningful. No new cadence or UI workaround. Source candidate requires exact qualification; owner reports current Live display works but intermittent detail flicker remains until verified.


### Staged ABI 1.5 extended observations

The public headers declare ABI 1.5 (288-byte table, unchanged 1.4 prefix) with independently negotiated aquatic skills, Ranger template selections and character-specific ownership, Revenant legend pairs and associated skills, binding for equipment, inventory, shared inventory and bank, and equipment socket applicability. The extended operation retains the corresponding base rows and existing request/context/scope; select it instead of the legacy read for each demand when advertised. Equipment binding and socket applicability share one extended equipment operation. Individual fields distinguish known empty/zero/false, unavailable and independently established inapplicability. A missing optional child does not invalidate the base row. Current binding predicates and acquisition/use policies are independent; a bound name is independently resolved or unavailable, not inferred from the carrying character. Legend order can change on activation: preserve per-legend ordered skill association and compare semantic configuration rather than transient activation. Pet roster ownership is keyed by public pet ID and independent of template and equipped selection; omitted ownership is never false. Socket applicability is distinct from component ID: applicable plus known zero means unused; inapplicable is not unused, and unknown does not establish capacity. Preserve independently positive socket observations even when another is unavailable. Existing ABI 1.0–1.4 negotiation and all consumers remain unchanged in this checkpoint; ABI 1.5 discovery and runtime admission await provider and host implementation and qualification. No private acquisition information is part of this contract.


### D13.3 independent Wizard's Vault (ABI 1.6 handoff)

ABI 1.6 preserves the complete ABI 1.5 prefix and appends one read_independent_vault pointer (296 bytes). GWL_CAP_INDEPENDENT_VAULT requires GWL_CAP_VAULT. The normal request alone fences this read; no expected API objective list or current-period API success is required. Each 64-byte GWL_VaultObservation group summary (objective_id=0) precedes its contiguous objective_count rows, ordered daily, weekly, special. A COMPLETE group with a current independently observed deadline may replace membership, including an explicitly qualified zero-count group; PARTIAL cannot remove omitted IDs; UNKNOWN cannot replace membership. The provider currently does not assert readiness of zero-count native groups. Objective fields remain independently optional, including zero progress and false completed/claimed. Revalidate vault_observations and UTC freshness using vault_current_period before admission/reuse. Unknown or expired period evidence cannot replace current membership. Prevent delayed older API results from superseding a fresh qualified Live group. Keep independent account eligibility, public metadata, and API-owned chest facts; native list presence does not prove entitlement. Use the independent operation instead of the expected-list operation when negotiated; use legacy behavior otherwise. Do not add a worker or polling cadence. No native acquisition details are included. Provider implementation staged, discovery admission and exact paired qualification outstanding.

## D13.4.1 — shared host foundation (source checkpoint)

The module negotiates ABI 1.6 first, then older reviewed interfaces only on explicit incompatibility. Capability/pointer agreement, table extent and module ownership are checked before admission. The existing lease and session/management/account/character fences cover every operation. Older distributions remain compatible. Extensions share base-operation claim, cooldown and suspension; no new polling or freshness owner is introduced.

Use the selected extended build/equipment/bound-storage/pet/Vault worker methods in LiveRuntime.h. One operation serves each demand; if an extension is not advertised, legacy rows are lifted with unknown extension children. An advertised operation's failure never triggers a second legacy acquisition. Observation carries original receipt, result status and selected extension bits; the latter are not evidence of coverage. ProjectObservation retains receipt and provenance across compatibility views. ObservedValue/ObservedFlag preserve zero and false; CompleteEmpty requires accepted OK and no rows. DecodeBinding provides a shared equipment/storage BindingEvidence; InterpretSocket separates applicability, unused, installed and unknown. CurrentCompleteVaultMembership also checks UTC expiry. Publication still requires the existing domain context and freshness checks.

D13.4.2 owns configured aquatic skills, template pet/legend selection, character ownership and equipment socket integration; consume the full extended configuration rows rather than acquiring a second equipment observation. D13.4.3 owns storage/bag/bank/shared and equipment binding projection, persistence and UI, coordinating with D13.4.2 on the same equipment observation and BindingEvidence. D13.4.4 owns independent Vault membership/period/field reconciliation; use ReadVaultSelected with no API expected keys for independent reads, and qualified keys only for legacy providers. The temporary API-keyed compatibility projection does not implement independent membership. Preserve existing entitlement, API-only paths, timestamps and arbitration. Do not edit LiveInterface.h, LiveModule.h, LiveManager.h, LiveFailurePolicy.h or shared LiveRuntime declarations concurrently; coordinate disjoint LiveRuntime.cpp/NativeAccounts.cpp functions and any shared schema changes through the lead.

The provider does not currently prove complete empty native Vault groups; the host contract accepts them only if explicitly complete with a current deadline. Unqualified individual legend, binding-owner and other fields stay unknown. No private implementation is imported. Downstream integration remains outstanding.

**Engineering qualification:** Exact runtime [`9d780974a7e725713a9de763b7092fe04490b5eb`](https://github.com/abeachco-git/alter_ego/commit/9d780974a7e725713a9de763b7092fe04490b5eb) engineering-qualified by [Linux GCC DLL #1861](https://github.com/abeachco-git/alter_ego/actions/runs/49385789323) (52/52 native regression cases including live.live_release_policy, ASan/UBSan, SQLite benchmark, UCRT cross-build and distribution verification), [Linux GCC lifecycle fixture #267](https://github.com/abeachco-git/alter_ego/actions/runs/49385788673) (native Windows compile and execution jobs explicitly skipped), dependency #1892, public seed #1056 and Wiki #672 all successful. Independently downloaded [artifact 16807496269](https://github.com/abeachco-git/alter_ego/actions/runs/49385789323/artifacts/16807496269): 7,021,687-byte ZIP SHA-256 `e42cb816b9170fe1d25e83ef2c1c3584f6b1d764f5b57fbdfe85839a3f879ce9`, six CRC-clean members; 10,767,360-byte PE32+ x64 DLL SHA-256 `a491148adb8c4e69f9b727107d374fdb85e8144dea913ceefff8d9f7a221fce2`, GetAddonDef export, system/UCRT imports, ASCII and UTF-16 exact commit, version 1.1.2.1861 and run identity. License, notices (normalized line endings) and rotations match Git blobs. No provider changes, native Windows execution, publication or in-game acceptance. Independent lead audit remains required before release of D13.4.2–D13.4.4.

### D13.4.2 — equipment source checkpoint (partial)

The configuration watcher now retains the selected extended equipment observation and uses its socket applicability for active and explicitly inspected inactive projections. Legacy-lifted rows continue to use the base collection evidence. The canonical equipment projector distinguishes installed-list coverage from actual socket existence: a known zero alone does not establish an unused socket, an inapplicable position cannot hide an installed component, and independent positive components survive unknown or missing metadata in another position. Verified item/slot bounds and explicit applicability constrain completeness. Existing receipt admission and exact socket capture remain in force. The portable comparison suite adds the aquatic-B trident topology, both single-sigil positions, both occupied, both empty, partial and missing-definition controls, receipt projection, capture and stale retrieved-list selection.

This is an intermediate source checkpoint, not D13.4.2 closure. Configured aquatic skills, template companions, source arbitration/health, exact socket presentation and application-wide consumer and persistence verification remain open. The extended equipment row is retained in the same watcher so D13.4.3 can integrate the shared binding evidence without another acquisition. No provider, Probe, Vault or storage changes.

### D13.4.3 — storage binding integration

Storage demand selects the single bound/legacy operation through D13.4.1. Qualified bags, bank and shared inventory retain independent current predicates, acquisition/use policy and exact owner on the same positional receipt, using the private cache revision 19 foreign-key sidecar. Historical rows migrate without inventing binding. Same-coordinate updates replace the binding sidecar, including missing owner; no new stock quantities are introduced. Matching API quantity is retained while current extension binding overrides API binding for search, detail grouping, physical tooltips, stock eligibility and market calculations. Definition policy is not current binding. The legacy API parser remains unchanged. Equipment binding projection/receipt integration shares the extended equipment operation with D13.4.2. Revision 19 is allocated to storage binding, revision 20 to equipment binding; later coordinated revision 21 preserves both. See the exact qualification record below.

### D13.4.2 — configured build projection checkpoint (partial)

The catalog-qualified extended build projection reuses the base skill/specification helpers, preserves sparse aquatic selections, separate configured pet empty positions, and exact public legend identities. Configured legend comparison can align complete or partially matching pairs independently of observed activation order; no skill association or active-state evidence is manufactured. The build projection is not yet connected to the worker: the existing Live configuration receipt store admits only terrestrial skill coordinates and cannot admit aquatic/pet/legend observations. Cache revision 18 is achievement evidence and 19 is storage binding; coordinate the next shared cache revision and stable field-kind allocation with the other host agents through the lead before wiring the new projection. Do not bypass existing per-field receipt and API watermark admission. The #1862 native compile failure is corrected in the socket regression's signed dye fixture; compiler warnings remain enabled. No qualification or DLL delivery is claimed for this intermediate checkpoint.

The equipment projector additionally consumes extension-qualified amulet enrichments through the existing component receipt; enrichment is not an ordinary infusion or part of infusion totals. Portable fixtures cover terrestrial one-handed sockets, armor rune/infusion independence, and enrichment positive/empty/unknown states. Exact position-specific unused-socket evidence when other positions are unreadable still requires coordinated receipt persistence; a whole-list completeness flag cannot represent it.

### D13.4.4 — independent Vault consumer source checkpoint

The accepted D13.4.1 selected operation now acquires independent membership without expected API keys and without waiting for API work, while older providers retain the qualified expected-list path. Group and row receipts preserve original monotonic age, exact gameplay context, independent coverage and UTC reset deadlines; partial reads cannot silently retire omitted observations or renew their lease. Current complete Live membership controls the display without rejecting successful API responses; the original API rollover rules remain source-specific. Current compatible API rows supplement matching Live objectives independently of other membership differences; independent progress and claim values, including zero and false, outrank applicable API values. Group chest evidence still requires compatible membership. Public catalog metadata is resolved first, with exact-ID account metadata fallback; unavailable fields remain explicitly unknown. The API cache, entitlement and chest evidence remain source-specific. Existing automatic alarm demand uses the same projected membership and period end, preserving suppression/snooze. Owner-reported capture exposed a six-second native daily reset displacement (1797379206000 ms); the host now admits valid unexpired native deadlines for all independent groups, uses those deadlines for receipt identity, countdowns and reminders, retaining the existing 15-second continuous Live cadence. Legacy API-keyed admission remains unchanged. The daily chest lower bound can use coherent API-matched Live rows without inferring the chest claim. Exact-commit qualification and owner retest pending. No shared host interface, provider, Probe or unrelated consumer changes. The combined runtime `4fd464609efff00fdd2b7706a7b0b877a4e98834` [Linux GCC/UCRT DLL #1881](https://github.com/abeachco-git/alter_ego/actions/runs/49414250304) includes the refresh-row correction; 52/52 native regressions, ASan/UBSan, SQLite benchmark, UCRT cross-build and lifecycle #285 passed. The independent lead conditionally accepted the acquisition, concurrency, reset, known-zero/false, stale-membership and reminder contracts at #1881. Focused F1–F3 correction: absent current receipts are not structural failure; unknown progress, reward and claim remain independently unknown, and missing chest evidence is not confirmed. Gameplay tooltips omit per-objective source transcripts; the refresh tooltip retains source coverage. Description lookup permits missing reward only where applicable context and identity facts agree, preserving exact-reward disambiguation. Portable fixtures cover initial missing membership, unique/agreed descriptions without reward, conflicting variants, exact reward/ID resolution and incorrect context. Exact corrected qualification and owner gameplay acceptance pending.

### D13.4.2 — selected build acquisition and fallback checkpoint (partial)

The configuration build watcher now selects the D13.4.1 extended/legacy operation once, projects the base receipt without changing its existing admission semantics, and requests public definitions for positive aquatic/companion/associated-skill IDs in the active and explicitly demanded inactive bodies. The shared comparison fallback fills only unobserved aquatic/pet positions when existing compatible-template checks and overlapping selections permit it; source labels are per-position or mixed for aggregate utilities. Known zero and contradictory overlaps block stale substitutions. Exact extension receipt persistence and admission (including retained protective contradictions) remain dependent on the coordinated schema allocation; no extension fields are published by the watcher yet. Regression fixtures exercise metadata demand scoping and sparse fallback. #1866 stops at D13.4.3's existing storage aggregate initialization compile errors, before these changes can be qualified.


### D13.4.3 — equipment binding receipt checkpoint

The shared extended equipment projector now decodes binding on the same rows used for socket applicability, for active and explicitly demanded inactive tabs. Occupied base fields carry independent nullable predicates, policy and exact owner into the existing admitted configuration transaction. Private cache revision 20 adds an equipment binding sidecar, keyed by exact parent receipt and item; revision 19 remains the storage-only migration. No historical binding may qualify a new occupant, and no restored row establishes current gameplay freshness. The equipment tooltip displays current binding separately from definition policy. The earlier storage GCC aggregate-initializer errors from run 49389393466 were corrected. Inventory/ownership reconciliation and exact qualification are recorded below.

### D13.4.2 — Ranger configured membership checkpoint (partial)

The Ranger collection panel now derives active/inspected tab membership from the same admitted configuration projection and compatible retrieved fallback as Characters/Compare. A newer explicit empty or contradictory selection cannot resurrect a stale API membership; protected unobserved tabs are not represented as current. Individual positive membership positions carry Live/API provenance. Existing permanent roster/manual ownership is independent; the configured membership overlay does not infer summoned pets or roster ownership. Fixtures exercise stale replacement, protected tabs, identity rejection and Live-only tab membership. Revision 20 is now the equipment binding sidecar; the extended configuration/sockets receipt schema still requires the next coordinated allocation (proposed revision 21). Existing revision-20 binding integration and exact shared equipment acquisition are preserved.

### D13.4.3 — active physical equipment inventory association

Inventory admission reuses the existing current configuration receipt for the same linked account and character. Binding augments a uniquely matching active physical equipment slot and item without inserting another ownership row or granting stock. Inactive/slotless/installed and ambiguous records retain independent API evidence. Search facets, selected-item grouping, physical tooltips and acquisition location presentation share this admission. Current Live instance facts override an older API owner only for the qualified current coordinate; absent exact owner is not inferred from the storing character. No additional provider call. The provider does not expose a durable cross-source item-instance identifier, so unqualified associations cannot inherit an API owner. Exact qualification is recorded below.

D13.4.3 qualification correction: #1869 passed native regressions but the disposable SQLite benchmark still recognized only revision 18. Extend its real-schema migration replay through revisions 19 and 20, preserve all predecessor assertions and verify both new sidecars begin empty. #1871 failed compilation because the new Inventory regression lacked the equipment type header; include the owning header. Both gates remain mandatory.


D13.4.3 #1873 exact runtime `4031196872fb8e8377b1a3a9911a54455648d408` passed all five workflows, including native regressions, SQLite migration benchmark and GCC DLL. Independently retrieved archive 16812861757, SHA-256 `e2027d54bcb9044115df8e0ffa3fdce0832b8bcd48f65aa4d4681dd7fdf2c773`, six CRC-clean members; PE32+ x64 DLL SHA-256 `0936fa5ab6bdb1ffc80c795a5874b8e43e47fe568d589f163c46145ffa0bdb98`, embedded exact commit confirmed. Final review adds compact independent definition-policy presentation in equipment and Inventory location/physical/group views and rejects binding association across contradictory known stack quantities. Policy zero remains known none; it never supplies a current binding predicate. No new acquisition or schema. Final changed runtime is qualified below; no lead or game acceptance claimed.

### D13.4.2 — extended receipt admission (revision 21 candidate)

The coordinated cache revision 21 extends the original typed configuration table, preserving revision-20 equipment binding sidecar rows and their exact parent timestamps during migration. New build coordinates admit aquatic skills and pet selections independently, including explicit zero; legend pairs use one atomic per-environment record with independent known mask and public codes (no historical cross-receipt position merge). Five equipment socket coordinate kinds preserve applicable unreadable, unused, installed and inapplicable independently of aggregate lists, tied to the exact admitted item in the same transaction. The production configuration watcher now projects and admits the extended active and demanded inactive builds through the existing credential, API watermark, prior-observation, freshness and scope gates. Retained extended build observations protect contradictory retrieved fallback but never publish fresh values. Equipment tooltip unused counts consume admitted positional evidence even when another position is unreadable. No new provider acquisition or poll cadence; the binding consumer still shares the exact equipment rows. Regression coverage includes revision-20 populated binding preservation, stale/equal rejection, same-item dependency, socket retirement, configured empty selections and order-independent legend comparison. The revision-21 SQLite benchmark replay preserves all earlier migrations. Capture/export, complete-coverage health and final qualification remain open; associated legend skills are not inferred from definition palettes or activation. Baseline #1873 passed; this new candidate requires its own qualification.


### D13.4.3 — engineering qualification and lead handoff (2026-12-14)

Exact D13.4.3 runtime [`efe1c1d3e5648e8721ad126f2328477ee63051df`](https://github.com/abeachco-git/alter_ego/commit/efe1c1d3e5648e8721ad126f2328477ee63051df) passed [Linux GCC/UCRT DLL #1875](https://github.com/abeachco-git/alter_ego/actions/runs/49399358974): 52/52 native regressions, ASan/UBSan, SQLite benchmark including revisions 19 and 20, UCRT cross-build, version and distribution checks. [Linux GCC lifecycle fixture #279](https://github.com/abeachco-git/alter_ego/actions/runs/49399358856) passed; native Windows execution jobs skipped per owner direction. Dependency #1908, public seed #1072 and Wiki #688 passed. Independently downloaded [artifact 16812624693](https://github.com/abeachco-git/alter_ego/actions/runs/49399358974/artifacts/16812624693): ZIP 7,062,583 bytes SHA-256 `885a056c99054004f5bb54ec6dc55e910927681eddc713170b9a04162e82eb8e`, all six CRC-clean members. Actual DLL 10,824,704 bytes SHA-256 `b5819eff814e4f0575b2e0598688c226a2421ef0de6f05b3672bea818225c7ad`, PE32+ x64, GetAddonDef export, system/UCRT imports, exact ASCII/UTF-16 embedded commit and run identity 49399358974, CI version 1.1.2.1875. License, third-party notices and Wiki rotations match exact source Git blobs after newline normalization. Subsequent combined runtime `a20ac0c6a4ab215c1ce7b92f686a6ce739a94f7f` with coordinated D13.4.2 revision 21 passed [DLL #1876](https://github.com/abeachco-git/alter_ego/actions/runs/49399920388) and all four auxiliary workflows; the independently inspected D13.4.3 artifact is #1875, not #1876.

D13.4.3 implementation and exact host artifact delivery are complete for independent lead audit. Current instance predicates, exact character owner and definition policies remain independently optional; an unknown value is not false, and missing owner is not inferred from storage character or item definition. Explicit unbound requires both current predicates false. No extra quantity, second equipment read, polling cadence or provider change. Ambiguous associations and unobserved fields retain independent qualified API evidence only under existing admission rules; no cross-source durable instance identity is claimed. Exact combined host/provider acceptance remains lead-coordinated; owner game testing remains in live acceptance. No native Windows compilation, MSVC, VM qualification, publication or game acceptance is claimed.

### D13.4.2 — configuration coverage and capture candidate

The production comparison separates Live source attribution from complete versus partial relevant-body coverage; known empty slots and specialization tiers qualify, and optional binding, appearance, weapon skills and activation do not independently prevent coverage. Matching unordered configured legend pairs may use independently compatible ordered retrieved first-stance skill associations (same environment and verified elite context); the receipt itself is unchanged, and no association or activation is inferred. The Characters infusion totals use the admitted selected equipment body rather than stale retrieved totals. Save/Share selects the same semantic configuration and accepts only qualified owning-component fields, preserving sparse companion payloads and explicit empty evidence; incomplete exact Live equipment lists or unreadable positions cannot become empty authored gear requirements. The Share popup keeps a single immutable capture instead of attaching a later receipt's link. Revision 21 baseline #1876 passed all workflows. The new source candidate needs CI qualification and remaining review of scope-specific capture coverage and source arbitration. No owner testing or final DLL delivery claimed.

D13.4.2 capture-scope follow-up: exact Live equipment position coverage is evaluated only for the requested owning categories. Known empty rows satisfy position admission; an unreported relic or aquatic position does not block an independent land rune capture. Full captures retain all-category coverage. Explicit empty selected stats do not fall through to definition defaults. Regression fixtures exercise the production scope guard, missing relevant and irrelevant positions, and exact-tab rejection. This is a new runtime candidate, not a qualification claim.

D13.4.2 qualification correction: #1877 found an unqualified helper lookup (corrected in #1878); #1878 native comparison linking exposed a UI/API-owned `SavedBuild::CompanionSlots` dependency in the pure coverage helper. Pass the existing decoded companion coverage mask from the production caller instead, with pure regression fixtures. Visible Save dialog demand renews the same selected inactive build/equipment lease via D13.4.1 helpers, rather than adding a poll. Qualification pending.

D13.4.2 restoration review: #1879 at `9d8aecb4489ee9d538f88322f0f201187190a087` passed all five workflows, 52/52 native regressions, sanitizer and SQLite benchmark, GCC/UCRT DLL. Independently retrieved archive 16816990323 (7,077,855 bytes) SHA-256 `b1ff8eb743c67e7c4d63d9b5769546b2f911362d03aaf10b6cebe49324481c6d`, all six members CRC-clean; PE32+ x64 DLL 10,851,840 bytes SHA-256 `57a9b08925620e2ed79768f69154800c3843fe10f0f044098f2847924d37db69` with GetAddonDef export, system/UCRT imports, exact ASCII and UTF-16 commit/run 49406454541 and version 1.1.2.1879. Final restoration review extends historical protection to complete socket arrays and independent positive socket positions only with matching same-receipt base identity, newer-than-API watermark and exact template. No history becomes current display data; incomplete arrays cannot prove removal. New candidate requires qualification. Shared-infrastructure deficiency for lead: the pre-existing Stat coordinate permits only positive IDs, so a selectable item's qualified zero currently cannot survive EquipmentFields/AdmittedEquipment. Resolving this durably requires a coordinated new cache revision; do not silently alter already-qualified revision 21. Current capture does not derive selectable stat defaults from item definitions. No owner acceptance claimed.

### D13.4.2 — owner-authorized explicit empty stat selection

Owner confirmed that successfully observed zero is valid data. Cache revision 22 widens only the existing stat coordinate from positive-only to count zero or one; the original revision 21 schema is unchanged. The migration preserves every prior configuration coordinate, exact timestamp and equipment-binding sidecar. The same shared equipment receipt now carries qualified empty selectable-stat observations through the existing same-item, exact-tab, timestamp and API watermark gates. Unknown fields emit no stat coordinate. Characters renders an empty selection as "Stats not selected"; comparison against a positive saved requirement reports a verified difference rather than an unknown result. Same-receipt retained stat observations can protect contradictory API fallback but never establish fresh values. An admitted replacement retires dependent empty-stat history. Existing saved gear requirements and fixed-definition stat behavior are unchanged; no additional provider acquisition or validation gate. Regression coverage includes populated revision 21 migration, zero/positive/unobserved transitions, stale/equal receipts, replacement, historical protection and the original socket regressions. Qualification completed at #1881; see final handoff below. #1880 passed all five workflows before this change.

### D13.4.2 — engineering qualification and lead handoff (2026-12-14)

Exact runtime [`4fd464609efff00fdd2b7706a7b0b877a4e98834`](https://github.com/abeachco-git/alter_ego/commit/4fd464609efff00fdd2b7706a7b0b877a4e98834) passed [Linux GCC/UCRT DLL #1881](https://github.com/abeachco-git/alter_ego/actions/runs/49414250304), 52/52 native regressions, ASan/UBSan, SQLite benchmark through revision 22, UCRT cross-build, embedded version and distribution checks; [Linux GCC lifecycle #285](https://github.com/abeachco-git/alter_ego/actions/runs/49414250205), dependency #1915, public seed #1079 and Wiki #695 passed. Independently downloaded [artifact 16820480740](https://github.com/abeachco-git/alter_ego/actions/runs/49414250304/artifacts/16820480740): ZIP 7,079,766 bytes SHA-256 `e85a27719bea6a4777173d71d58428066e6873f049911b5ed1adaf1ba8aa12ba`, six CRC-clean members. DLL 10,860,544 bytes SHA-256 `6787eb40d6088aa7e20a27040c71e982b4bb9bd177885e3b52813ea8b7c039d9`, PE32+ x64, GetAddonDef export, system/UCRT imports and exact ASCII/UTF-16 commit, run 49414250304 and version 1.1.2.1881 verified. LICENSE, THIRD_PARTY_NOTICES and rotations match the exact source Git blobs byte-for-byte.

Engineering implementation and artifact verification complete for independent lead audit. Shared D13.4.1 selected build/equipment operations retained; socket/binding consume the same extended equipment rows. Configured aquatic skills, Ranger template membership (independent of permanent roster), unordered Revenant configured pair identity, positional socket evidence, exact selected-tab capture, Live/API arbitration, comparison coverage and revision 21/22 restoration are integrated. Owner-approved zero-stat handling is qualified. Known limits: unavailable associated Revenant skills/activation are not inferred; compatible retrieved ordered skill associations are used only under existing identity/context checks. Authored saved gear requirements retain their existing format; a Live observed empty stat is not a new saved stat requirement. Retained observations are protection only, not fresh values. No extra provider reads, provider changes, native Windows/MSVC/VM execution, release publication or owner gameplay acceptance.

Outstanding owner live checks: Nul Sul Aquatic B trident (both one-sigil orientations, two installed, empty and unreadable), selectable gear with zero then positive selected stat, active/inactive aquatic build and Ranger pet changes, Revenant pair changes independent of stance switching, same-tab save/share/component capture, and disable/re-enable/restart fallback without stale data resurfacing. Independent lead must audit combined integration; owner testing is not claimed. This documentation-only handoff requires no DLL rebuild.

### D13.4.2.1 — configuration evidence terminology

Independent lead conditionally accepted #1881 and revision 22, subject to focused presentation consistency. Ranger membership uses the admitted companion position mask, not retrieved snapshot existence, to distinguish recorded selections (including zero) from missing observations. Omit repeated absence text; show a neutral contextual note only when filtering by build membership. Capture labels distinguish missing current observations, pending metadata and incomplete required fields from structural mismatch, ambiguity and invalid IDs. Existing capture guards, source arbitration, schema, binding/socket interpretation and comparison semantics unchanged.

Exact runtime [`e3bf64d8d36ed1cb1b5857688ee274e627030f97`](https://github.com/abeachco-git/alter_ego/commit/e3bf64d8d36ed1cb1b5857688ee274e627030f97) passed [Linux GCC/UCRT DLL #1883](https://github.com/abeachco-git/alter_ego/actions/runs/49425592766), 52/52 native regressions, ASan/UBSan, SQLite benchmark, UCRT cross-build and distribution checks. Lifecycle #287, dependency #1918, public seed #1082 and Wiki #698 passed. Independently downloaded [artifact 16826902136](https://github.com/abeachco-git/alter_ego/actions/runs/49425592766/artifacts/16826902136): ZIP 7,079,944 bytes SHA-256 `029ce0e6c7c0c70a20a0766451a965b600db963c1e385c55c7d6b0615c8540af`, six CRC-clean members. DLL 10,861,568 bytes SHA-256 `63fbe0a3aac1ef431989425e0e7e488bf56574f2d18a110e5af5f2b07baae067`; PE32+ x64, GetAddonDef export, system/UCRT imports, exact ASCII and UTF-16 commit, run 49425592766 and version 1.1.2.1883 verified. License, notices and rotations match exact source Git blobs byte-for-byte.

D13.4.2.1 engineering and artifact verification complete for independent lead review. No source-admission, persistence, acquisition, comparison or capture guard changes. Concurrent D13.4.4.1 was preserved in the qualified runtime; subsequent Live health changes remain separately owned and are not claimed qualified by #1883. Owner live testing remains separate; no native Windows/MSVC/VM execution or publication claimed. Documentation-only closure.

### D13-R1 implementation checkpoints (historical)

The entries below record incremental recovery history; outstanding items in earlier entries are superseded by later checkpoints and the [current R1 recovery ledger](development-status.md#d13-r1--independent-source-authority-recovery). The independent lead subsequently accepted principal R1A at [#1914](https://github.com/abeachco-git/alter_ego/actions/runs/49561815392), runtime `1aab503f8d92469bedc1810ccc3d8d97fbb5e7b1`, including independent artifact and wallet-deletion verification. These historical entries do not define the current outstanding work.

D13-R1 configuration publication checkpoint: API character revisions no longer abort the independently context-qualified configuration read, persistence or publication, and changed retrieved inputs clear derived comparison masks rather than current receipts. Current build and equipment observations are exposed across unrelated or conflicting API revisions with original receipt age and serial; changed retrieved input comparison uses current admitted fields against the matching immutable retrieved body. Account/character/context and management boundaries remain. Endpoint permission flags no longer gate the already verified character's configuration acquisition. Exact qualification pending; metadata-dependent configuration projection and remaining independent storage/wallet acquisition permissions, scheduling and health are still under review.

D13-R1 scheduling and permission checkpoint: visible wallet, storage and pets use independent bounded single-flight jobs in the existing Background worker group, not the API account worker's busy flag. Manual preflight coalesces with each local lane. API and local demand can start together; credential, identity, serialized commits, demand retirement and all existing intervals remain unchanged. Local current receipt admission no longer requires unrelated inventories/wallet/equipment endpoint permission. Stored API scope authorization is unchanged. R2 should use PublishedItemAdmission/SelectLiveStock and the existing exact receipt matching rather than reintroducing endpoint permission on Live fields. CI qualification pending.

D13-R1 metadata checkpoint: public ID admission is independent of definitions for wallet, materials, storage and equipment base/stat/skin/installed socket positions. Unknown equipment definitions no longer suppress binding. Metadata-dependent socket completeness and appearance geometry remain distinct; known wire IDs survive incomplete definitions. Successful storage/material reads request missing item details through the existing public owner; wallet definitions are requested by a separate coalesced public metadata job. Manual Live receipts publish before unrelated API requests complete. Removed obsolete public-catalog admission helpers. Build/trait/pet catalogue gates and health still require reconciliation. Qualification pending.

D13-R1 further metadata checkpoint: explicitly exported specialization IDs, associated trait IDs and public skill IDs survive absent or differing catalog definitions; parent inference from traits still requires actual verified tier relationship. Configured Ranger pet IDs and Revenant public legend codes persist without display definitions. The pet roster acquisition no longer requires a downloaded pet catalog; known positive ownership reaches the existing durable owner, with missing metadata requested separately. This does not yet represent negative roster observations as a distinct current ownership fact; that requires review of the existing positive-history/manual-choice model. An independently exported positive trait with no established parent also still needs review of anonymous tier persistence and consumers. Updated equipment metadata regression fixtures and currency metadata owner test. Qualification pending.

D13-R1 health checkpoint: the existing per-operation diagnostic now distinguishes provider acceptance awaiting host processing, accepted without admitted fields, host withholding, and admitted facts for configuration, storage, materials, wallet and pets. Request identity fences only the diagnostic update, not observations. No provider failure counters, source selection, cooldowns, title-bar colors, notifications or ordinary tooltips were changed. Actual displayed API fallback remains the owning view's decision. This tracks host admission, not proof of every field's downstream rendering. Qualification pending.

D13-R1 pet ownership checkpoint: explicitly reported true/false roster facts use the existing context/age cadence and a session-local current projection; history/manual ownership is retained and resumes when current evidence expires or Live is disabled. Only actual roster negatives are published; unknown and omitted IDs never become false. The visible Pets panel requests Live before public catalog availability and uses presentation-only Pet #ID rows for observed membership/ownership with pending names. No persistent schema change or new polling. Compile corrections for optional bag IDs and removed callback included in preceding checkpoint. Qualification pending.

D13-R1 anonymous trait checkpoint: account-cache revision 23 extends existing anonymous specialization coordinate (kind 16) to preserve independently observed positive traits without inventing a parent. Migration keeps all revision 22 values and binding sidecars; same-parent retirement clears both the retired tier value and its age, other anonymous tiers retain their own age. Projection, exact receipt admission and comparison preserve direct public trait IDs even while parent inference is pending. Full build capture remains dependent on an established specialization. Qualification pending.

D13-R1 partial bag checkpoint: canonical item positions in a partial provider reply no longer require same-reply bag capacity. Explicit incompatible same-reply geometry remains structural; missing capacity only prevents claiming complete extent. Storage quantity-protection history is retained independently of API watermark, with API chronology used only when evaluating historical fallback. Regression fixture isolates the skill disagreement test from the newly admitted anonymous trait disagreement. Qualification pending.

D13-R1 manual scheduling and material authority checkpoint: explicit refresh submits eligible local wallet/storage work before and independently of API worker admission. Manual configuration uses the same managed configuration claim and worker group rather than blocking the API worker. Existing intervals, manual scope selection and credential/context fences are retained. A current semantic material balance supersedes the API quantity for its ID regardless of duplicate API display coordinates; the historical comparison flag remains only for fallback/position mapping. Physical material grid mapping and position-level stock reconciliation remain R2 scope. Qualification pending.


### D13-R1B — independent position and progress contracts

For inventory, bank and shared storage, GWL_OK establishes the complete independently qualified positional extent, including explicit empty positions. GWL_PARTIAL establishes only the independently qualified returned coordinates; same-reply capacity is not required to admit a partial item coordinate. An unknown occupied quantity, missing binding/owner or public metadata is not a reason to invalidate positional coverage. Geometry, identity and committed exact-receipt checks remain. The storage owner keeps API and Live evidence separate; a complete extent retires older omitted coordinates, and an explicit empty supersedes the former occupant. `LiveItemAdmission::CompleteScope` and `LiveStockSelection::Replaces` refer to position coverage; `LiveQuantityKnown` and `CompleteQuantities` provide independent quantity coverage. Matching API quantity remains independent fallback for an unknown Live count; neither full positions nor full quantities establish usable stock or binding. `PublishedItemAdmission`, `SelectLiveStock`, `CurrentItemLocations`, and `PhysicalItemQuantity` remain shared consumers for R2. No new schema, API agreement, receipt-age gate or schedule.

Vault legacy expected-objective and independent observation validation allow all nonzero uint32 targets, with zero/false progress/claim preserved. Objective counters are signed 64-bit internally, so UINT32_MAX is exact through projection, reset comparison, display and persisted API fallback. The legacy uint32 conversion checks the representation boundary before conversion; independent native period identity and original API rollover protections remain unchanged. The 15-second cadence and ABI are unchanged. R3.1 header content is identical. Exact runtime qualification and R2 handoff are tracked in the [R1B ledger](development-status.md#d13-r1b--storage-extent-and-vault-numeric-contract-implementation-candidate).


### D13-R4 — capture arbitration and current evidence continuity

[Qualified R4 ledger](package-d13-r4-acquisition.md) records the exact #1922 runtime and independent artifact checks. The existing managed workers share FIFO native capture admission; render Fast Load remains nonblocking. The one-second busy retry does not consume an ordinary full cadence or restamp the current receipt. API transport and map-name metadata do not hold the capture gate. The global API automatic switch does not suppress independently demanded Live reads; explicit dataset exclusions remain pending owner interpretation. HasCapability expresses evidence eligibility; CanAcquire and final Claim/Available enforce acquisition cooldown. Existing suspension, context, identity and hard expiry boundaries are unchanged. Current receipt validity does not depend on nonempty contents, positive item IDs or quantities, or true predicates. Explicit empty/null/zero/false supersede older conflicting evidence through the owning domain; omission is not an observed empty. Diagnostics distinguish historical provider acceptance from current admitted/published evidence and active demand; they do not create additional source rejection. See the ledger for cross-owner findings and owner/lead checks. No ABI or provider change in R4.
