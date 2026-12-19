# Repository workflow — local Git and authenticated GitHub connector

This guide implements the repository access and delivery rules in [AGENTS.md](../AGENTS.md). It does not grant new implementation, branch, merge, workflow-dispatch, seed publication or DLL release authority. For Alter Ego, the repository is `abeachco-git/alter_ego` and routine development targets `experiment/composable-loadouts`; resolve the authorized branch at the start of each assignment.

## Choose an available access method

Discover and use the authenticated GitHub connector first. Local cloning, credentials, network access and compilers are expected to be unavailable in many agent environments; do not treat this as a blocker or spend time establishing a checkout when authenticated operations suffice. The connector supports source reads, Git object creation, ref updates, Actions inspection and artifact downloads in supported environments. Use established CI for compilation and verification when local tooling is unavailable. A full checkout is not a prerequisite to a coordinated multi-file change. Do not ask the owner to supply credentials or upload the repository merely because cloning fails when equivalent authorized access exists.

A readily available conventional authenticated local checkout may be used where helpful. Inspect the remote, current branch, HEAD and working tree; preserve existing local changes. Do not assume the checkout is current.

Do not put access tokens, private account databases, API keys, logs with private data or local secrets into the repository or tool output. Respect the connection's permissions and branch protections. Do not bypass them.

## Pin the source snapshot

1. Read the authorized branch ref and record its commit SHA (HEAD).
2. Read that commit's tree SHA and inspect the tree, relevant build files, tests and documentation.
3. Fetch complete affected files at the recorded commit, not at a moving branch name. For long files use line ranges and confirm completeness before editing. Code search may cover only the default branch; verify results against the pinned commit and inspect actual callers.
4. Keep existing file modes and unrelated files. Fetch binary content with a supported byte-preserving operation if needed; do not treat binary content as UTF-8. Inspect tool output for truncation or missing data, including truncated recursive trees. Traverse smaller subtrees when necessary.

Example GitHub REST read endpoints (through the connector's authenticated `fetch` operation, not an unauthenticated shell request):

- `GET /repos/abeachco-git/alter_ego/git/ref/heads/experiment/composable-loadouts`
- `GET /repos/abeachco-git/alter_ego/git/commits/<HEAD>`
- `GET /repos/abeachco-git/alter_ego/git/trees/<TREE>?recursive=1`
- `GET /repos/abeachco-git/alter_ego/contents/<PATH>?ref=<HEAD>`

In the ChatGPT tool environment, inspect available tools and their current argument schemas (for example, search the tool catalog for GitHub operations). Names below refer to the connector methods; some environments expose them as `mcp__GitHub__<method>`. Do not invent tool names or assume schemas from another environment.

## Prepare a complete change

Implement the approved scope and update affected tests and references together. Prefer targeted transformations of complete pinned source files to manually reconstructing unrelated content. Preserve encoding, line endings, binary assets and modes. Verify replacement anchors match the intended source; do not silently skip a failed edit. Where supported, run focused local compilation and regressions.

Review the proposed changes before creating a commit. An incomplete design or a known-broken partial implementation is not ready to advance the shared branch. Lack of a local compiler is not proof of a build failure; exact-commit CI is the required verification path.

## Commit through GitHub without a checkout

The Git data API allows one atomic multi-file commit, preserving unchanged paths. Use it rather than a sequence of independent file commits for coordinated changes.

| Method | Purpose / key arguments |
| --- | --- |
| `fetch` | Read ref, commit, tree and contents; `url` |
| `fetch_file` | Read file: `repository_full_name`, `path`, `ref` (exact SHA), optional line ranges |
| `create_blob` | Upload complete modified/new file: `repository_full_name`, `content`, `encoding` (UTF-8 or base64) |
| `create_tree` | Assemble entries: `repository_full_name`, `base_tree_sha`, `tree_elements` |
| `create_commit` | Create commit: `repository_full_name`, `message`, `tree_sha`, `parent_sha` |
| `compare_commits` | Verify candidate against base: `repo_full_name`, `base`, `head` |
| `fetch_commit` | Inspect metadata and diff: `repo_full_name`, `commit_sha` |
| `update_ref` | Advance authorized branch: `repository_full_name`, `branch_name`, `sha`, `expected_sha`, `force` |

Illustrative connector calls (use the actual discovered tool interface and real values):

```js
const repo = "abeachco-git/alter_ego";
const branch = "experiment/composable-loadouts";
// HEAD and BASE_TREE come from the pinned ref and commit reads.
// changes contains complete reviewed file contents and existing/new file modes.
const entries = [];
for (const change of changes) {
    const blob = await create_blob({
        repository_full_name: repo,
        content: change.content,
        encoding: "utf-8"
    });
    entries.push({
        path: change.path,
        mode: change.mode, // e.g. "100644" for an ordinary source file
        type: "blob",
        sha: blob.result.sha
    });
}
const tree = await create_tree({
    repository_full_name: repo,
    base_tree_sha: BASE_TREE,
    tree_elements: entries
});
const commit = await create_commit({
    repository_full_name: repo,
    parent_sha: HEAD,
    tree_sha: tree.result.sha,
    message: "Describe the approved change"
});
const candidate = commit.result.sha;
```

These calls create Git objects but do not advance the branch. For binary files use base64 and preserve bytes; for authorized deletions use a tree entry with a null SHA and the correct existing type/mode. Never construct a replacement tree from scratch for routine edits.

Review the actual candidate diff and changed-path list against the pinned parent, including additions/deletions and unintended behavior changes. If the compare response is truncated, inspect complete affected files and the relevant tree entries. Confirm the candidate has the intended parent and preserves unrelated files.

Re-read branch HEAD. If unchanged, advance with expected-HEAD protection and a non-forced fast-forward update where supported:

```js
await update_ref({
    repository_full_name: repo,
    branch_name: branch,
    sha: candidate,
    expected_sha: HEAD,
    force: false
});
```

Discover the current tool schema and enforce the equivalent safe contract if its argument names differ. Never use an unconditional forced update. Re-fetch the remote ref and verify that it contains the intended commit; a tool's success response alone is not verification.

## Concurrent development and rejected updates

Other agents can advance the same branch while work is underway. If the ref no longer equals the pinned parent or an update is rejected:

- Inspect the intervening commits and affected paths, including documentation and tests.
- Reapply the approved changes to the new source snapshot, resolving overlapping changes without dropping another agent's work.
- Recreate the tree from the new base tree and the commit with the new parent. Repeat review and protected update.
- If a material scope conflict requires owner direction, report the conflict and preserve both sets of work.

With local Git, follow the same rules: review the diff, reconcile the current remote history before pushing and use an ordinary fast-forward push. Do not reset or overwrite another agent's work, force-push stale history or switch to main to evade a conflict.

## Exact-commit CI and artifact delivery

Follow [regression testing](regression-testing.md), [CI maintenance](ci.md) and [AGENTS.md](../AGENTS.md) for required checks. Local native checks are valuable when feasible but do not substitute for the exact-commit Windows gate. Use the existing workflows after a normal authorized push; do not add or weaken workflows or trigger live acquisition merely to compensate for the execution environment.

| Connector method | Purpose |
| --- | --- |
| `fetch_commit_workflow_runs` | Find runs for the exact commit SHA and event (normally `push`) |
| `fetch_workflow_run_jobs` | Check required jobs and steps, investigate failures |
| `fetch_workflow_run_artifacts` | Find matching binary artifact ID, size, digest and expiry |
| `download_workflow_artifact` | Independently retrieve the ZIP by artifact ID |

Confirm the run's head SHA, branch, run ID/number, attempt and required gates. A successful build for a different commit, an earlier attempt's artifact, or a newer concurrent build is not a substitute. Diagnose failed checks and correct within scope; re-run verification for the corrected commit. For documentation-only work, no DLL is required unless requested.

For runtime delivery, retrieve the artifact itself (not just metadata). In a container-backed environment locate the actual returned/mounted file; never invent a download path. Validate the archive and compare its SHA-256 to GitHub's published artifact digest when available. Inspect archive members before extraction; extract only expected safe entries. Verify the actual DLL is PE32+ x64/UCRT with the expected addon export, version and commit/run identity, and check the matching license and third-party notices. Calculate and report DLL SHA-256 and size. Use the established binary checks and embedded build identity, not just the archive name or a CI log. If an identity or digest cannot be verified, state the limitation and do not claim full verification.

Deliver the actual accessible binary and notices with exact commit and workflow links. Artifact delivery is not a release: do not publish, promote, merge or regenerate public seeds without the separate required authorization.

## Genuine blockers

Before reporting an environment blocker, discover available capabilities and attempt applicable authenticated operations. Check whether a missing full checkout can be replaced by exact-commit file/tree reads, whether a missing compiler can be replaced by established CI, and whether an inaccessible artifact URL can be retrieved through the authenticated artifact operation.

Report the specific missing permission, unsupported operation, inaccessible file, tool error or failed verification and what alternatives were attempted. Preserve verified partial work and continue feasible authorized work. Do not invent results, claim that queued CI passed, promise unsupported background execution or mark delivery complete without the required evidence.

A local checkout is a convenience, not an independent completion gate.
