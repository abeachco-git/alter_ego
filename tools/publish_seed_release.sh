#!/usr/bin/env bash
# Existing release asset transaction. Source policy supplies profiles and its native verifier.
set -euo pipefail
tag="$1"
asset_prefix="$2"
shift 2
profile_names=("$@")
(( ${#profile_names[@]} > 0 ))
[[ "$asset_prefix" =~ ^[a-z0-9-]+$ ]]
for profile in "${profile_names[@]}"; do [[ "$profile" =~ ^[a-z0-9-]+$ ]]; done
suffix="$GITHUB_RUN_ID-$GITHUB_RUN_ATTEMPT"
notes="$AE_RELEASE_NOTES Seed generation: $suffix. Generation and diagnostics: https://github.com/$GITHUB_REPOSITORY/actions/runs/$GITHUB_RUN_ID"
# Resolve the published release by tag; the initial draft already exists.
api() {
  curl --fail-with-body --silent --show-error --connect-timeout 15 --max-time 120 \
    --header "Authorization: Bearer $GH_TOKEN" \
    --header 'Accept: application/vnd.github+json' \
    --header 'X-GitHub-Api-Version: 2022-11-28' "$@"
}
base="https://api.github.com/repos/$GITHUB_REPOSITORY"
release_id=$(api "$base/releases/tags/$tag" | jq -er '.id' || true)
if ! [[ "$release_id" =~ ^[0-9]+$ ]] && [[ "${AE_RELEASE_FALLBACK_ID:-}" =~ ^[0-9]+$ ]]; then
  release_id=$(api "$base/releases/$AE_RELEASE_FALLBACK_ID" | jq -er --arg tag "$tag" 'select(.tag_name == $tag) | .id' || true)
fi
# Stage both new assets before touching either existing public URL.
# Keep previous assets until both replacements are in place.
assets() { api "$base/releases/$release_id/assets?per_page=100" | jq -r '.[] | [.name, (.id|tostring)] | @tsv'; }
asset_id() { assets | awk -F '\t' -v n="$1" '$1==n {print $2}'; }
rename_asset() { api -X PATCH -H 'Content-Type: application/json' -d "$(jq -nc --arg name "$2" '{name:$name}')" "$base/releases/assets/$1" >/dev/null; }
delete_asset() { api -X DELETE "$base/releases/assets/$1" >/dev/null; }
# Public canonical asset renames can be briefly cached by GitHub's delivery
# layer. Retry a bounded GET/byte comparison at the exact client-facing URL.
# Never relax equality, bypass the native verifier, or retry a rejected import.
fetch_equal_public() {
  local asset_name="$1" expected="$2" downloaded="$3" limit="$4" delay
  for delay in 0 5 10 20 40; do
    if (( delay > 0 )); then sleep "$delay"; fi
    rm -f "$downloaded"
    if curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
      --header 'Cache-Control: no-cache' --connect-timeout 15 --max-time 180 --max-filesize "$limit" --retry 2 \
      "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$asset_name" -o "$downloaded"; then
      if cmp -s "$expected" "$downloaded"; then return 0; fi
      echo "::warning::Served bytes differ for $asset_name; expected $(sha256sum "$expected" | cut -d' ' -f1), received $(sha256sum "$downloaded" | cut -d' ' -f1)" >&2
    else
      echo "::warning::Public download failed for $asset_name" >&2
    fi
  done
  echo "::error::Public asset did not converge to exact qualified bytes: $asset_name" >&2
  return 1
}
# Validate bytes served by GitHub, not merely the upload response.
verify_download() {
  local asset_name="$1" local_file="$2" profile="$3" downloaded
  downloaded=$(mktemp)
  echo "Verifying served archive $asset_name"
  if ! fetch_equal_public "$asset_name" "$local_file" "$downloaded" 67108864; then
    rm -f "$downloaded"
    return 1
  fi
  if ! python3 "$AE_SEED_DOWNLOAD_VERIFIER" download "$AE_SEED_VERIFIER" "$downloaded" "verified-manifests/$profile/manifest.json" "$profile" production-import-reports --benchmark; then
    echo "::error::Native served-archive verification failed for $asset_name" >&2
    rm -f "$downloaded"
    return 1
  fi
  rm -f "$downloaded"
}
# A release-body generation marker is committed only after both
# public URLs verify. Backup names permit recovery after runner loss.
committed() {
  api "$base/releases/$release_id" | jq -er '.body // ""'
}
# First publication has no prior generation to restore. Only the expressly
# authorized separate Wiki release may enter this path. A draft is not
# committed; even a lost runner after exposing the URLs cannot advance cadence.
upload_asset() {
  local file="$1" name="$2" type="$3" id expected
  id=$(curl --fail-with-body --silent --show-error --connect-timeout 15 --max-time 180 --request POST \
    --header "Authorization: Bearer $GH_TOKEN" \
    --header 'Accept: application/vnd.github+json' \
    --header "Content-Type: $type" \
    --data-binary "@$file" \
    "https://uploads.github.com/repos/$GITHUB_REPOSITORY/releases/$release_id/assets?name=$name" | jq -er '.id') || return
  [[ "$id" =~ ^[0-9]+$ ]] || return 1
  expected="sha256:$(sha256sum "$file" | cut -d' ' -f1)"
  api "$base/releases/assets/$id" | jq -e --arg digest "$expected" --argjson size "$(stat -c%s "$file")" \
    '.state == "uploaded" and .digest == $digest and .size == $size' >/dev/null || return
  printf '%s\n' "$id"
}

initial_publish() {
  [[ ( "$tag" == wiki-reference-v1 || "$tag" == wiki-reference-v2 ) && "$asset_prefix" == wiki &&
     "${profile_names[*]}" == reference && "$AE_RELEASE_CANDIDATE" == true &&
     "$GITHUB_REF" == refs/heads/main && -z "${AE_BASELINE_GENERATION:-}" ]]
  local name=wiki-reference.zip profile=reference manifest proof checksum digest payload old_body
  local file="packages/$name"
  manifest="verified-manifests/$profile/manifest.json"
  proof="$asset_prefix-$profile.manifest-$suffix.json"
  checksum="$asset_prefix-$profile.archive-sha256-$suffix.txt"
  digest=$(sha256sum "$file" | cut -d' ' -f1)
  initial_pending="Uncommitted initial Wiki seed: $digest."
  # Verify locally before creating a draft or modifying any release.
  python3 "$AE_SEED_DOWNLOAD_VERIFIER" download "$AE_SEED_VERIFIER" "$file" "$manifest" "$profile" production-import-reports --benchmark
  # Do not turn access/transport failure into permission to replace a release.
  # Authenticated list includes drafts, unlike lookup by tag.
  release_id=$(api "$base/releases?per_page=100" | jq -er --arg tag "$tag" '[.[] | select(.tag_name == $tag)] | if length > 1 then error("Ambiguous release") elif length == 1 then .[0].id else "" end')
  if [[ -n "$release_id" ]]; then
    [[ "$release_id" =~ ^[0-9]+$ ]]
    old_body=$(committed)
    [[ "$old_body" == "$initial_pending" ]]
    # A previously interrupted attempt of precisely the same candidate has no
    # committed generation. Retire that release before starting a clean draft.
    api -X DELETE "$base/releases/$release_id" >/dev/null
  fi
  payload=$(jq -nc --arg tag "$tag" --arg commit "$GITHUB_SHA" --arg body "$initial_pending" \
    '{tag_name:$tag,target_commitish:$commit,name:(if $tag == "wiki-reference-v2" then "Wiki Reference seed (Rev 1, reader contract 2)" else "Wiki Reference seed (Rev 1)" end),body:$body,draft:true,prerelease:true,make_latest:"false"}')
  release_id=$(api -X POST -H 'Content-Type: application/json' -d "$payload" "$base/releases" | jq -er '.id')
  [[ "$release_id" =~ ^[0-9]+$ ]]
  rollback_initial() {
    local status=$?
    if (( status != 0 )); then
      set +e
      # Never delete a committed generation if the final response was lost.
      if [[ "$(committed)" == "$initial_pending" ]]; then
        api -X DELETE "$base/releases/$release_id" >/dev/null || true
      fi
    fi
  }
  trap rollback_initial EXIT
  trap 'exit 130' INT
  trap 'exit 143' TERM
  upload_asset "$file" "$name" application/zip >/dev/null
  upload_asset "$manifest" "$proof" application/json >/dev/null
  (cd packages && sha256sum "$name" > "$checksum")
  upload_asset "packages/$checksum" "$checksum" text/plain >/dev/null
  api -X PATCH -H 'Content-Type: application/json' -d '{"draft":false,"prerelease":true,"make_latest":"false"}' "$base/releases/$release_id" >/dev/null
  fetch_equal_public "$proof" "$manifest" "packages/$proof.served" 33554432
  fetch_equal_public "$checksum" "packages/$checksum" "packages/$checksum.served" 4096
  verify_download "$name" "$file" "$profile"
  # Anchor the next cycle only after public bytes and native imports verify.
  notes="$notes Verified publication UTC epoch: $(date +%s)."
  payload=$(jq -nc --arg notes "$notes" '{body:$notes}')
  api -X PATCH -H 'Content-Type: application/json' -d "$payload" "$base/releases/$release_id" >/dev/null
  [[ "$(committed)" == "$notes" ]]
  trap - EXIT INT TERM
  api "$base/releases/$release_id" | jq -e '{html_url, draft, tag_name, assets: [.assets[] | {name, size, browser_download_url}]} | select(.draft == false)'
}
if [[ "${AE_INITIAL_PUBLICATION:-false}" == true ]]; then
  initial_publish
  exit 0
fi
# Existing production replacement remains fail-closed.
[[ "$release_id" =~ ^[0-9]+$ ]]
echo "Publishing to release ID $release_id"
api "$base/releases/$release_id" | jq -e --arg tag "$tag" '.tag_name == $tag and .immutable != true and .draft == false'

recover_interrupted() {
  local body snapshot old_suffix profile name backup current pending id prefix
  local -a generations
  body=$(committed)
  snapshot=$(assets)
  mapfile -t generations < <(
    for profile in "${profile_names[@]}"; do
      prefix="$asset_prefix-$profile.zip.previous-"
      awk -F '\t' -v prefix="$prefix" 'index($1, prefix)==1 {value=substr($1, length(prefix)+1); if (value ~ /^[0-9]+-[0-9]+$/) print value}' <<< "$snapshot"
    done | sort -u
  )
  # Never guess between competing older transactions.
  if (( ${#generations[@]} > 1 )); then
    echo "::error::Multiple incomplete publication generations require reconciliation"
    return 1
  fi
  if (( ${#generations[@]} == 1 )); then
    old_suffix="${generations[0]}"
    # Preflight both names before touching either backup. A missing
    # committed URL or ambiguous interrupted state needs intervention.
    for profile in "${profile_names[@]}"; do
      name="$asset_prefix-$profile.zip"
      backup=$(asset_id "$name.previous-$old_suffix")
      current=$(asset_id "$name")
      pending=$(asset_id "$name.staged-$old_suffix")
      if [[ "$body" == *"Seed generation: $old_suffix."* ]]; then
        [[ -n "$current" ]]
      elif [[ -n "$backup" ]]; then
        [[ -z "$current" || -z "$pending" ]]
      else
        [[ -n "$current" ]]
      fi
    done
    for profile in "${profile_names[@]}"; do
      name="$asset_prefix-$profile.zip"
      backup=$(asset_id "$name.previous-$old_suffix")
      current=$(asset_id "$name")
      pending=$(asset_id "$name.staged-$old_suffix")
      if [[ "$body" == *"Seed generation: $old_suffix."* ]]; then
        # Last run committed the verified pair but did not clean up.
        [[ -n "$current" ]]
        if [[ -n "$backup" ]]; then delete_asset "$backup"; fi
      elif [[ -n "$backup" ]]; then
        # Last run did not commit: restore the previous asset.
        if [[ -n "$current" ]]; then
          [[ -z "$pending" ]]
          rename_asset "$current" "$name.staged-$old_suffix"
        fi
        rename_asset "$backup" "$name"
      else
        [[ -n "$current" ]]
      fi
    done
  fi
  # Require both original public names before touching any of them.
  for profile in "${profile_names[@]}"; do
    [[ -n "$(asset_id "$asset_prefix-$profile.zip")" ]]
  done
  # Orphan staged uploads are never the committed pair. Remove them
  # only after recovery has established both canonical names.
  snapshot=$(assets)
  while IFS=$'\t' read -r name id; do
    for profile in "${profile_names[@]}"; do
      prefix="$asset_prefix-$profile.zip.staged-"
      if [[ "$name" == "$prefix"* && "${name#"$prefix"}" =~ ^[0-9]+-[0-9]+$ ]]; then delete_asset "$id"; fi
    done
  done <<< "$snapshot"
}
recover_interrupted
if [[ "$AE_RELEASE_CANDIDATE" != "true" ]]; then exit 0; fi
if [[ -n "$AE_BASELINE_GENERATION" ]]; then
  body=$(committed)
  [[ "$body" == *"Seed generation: $AE_BASELINE_GENERATION."* ]]
fi
declare -A previous staged
rollback() {
  status=$?
  if (( status != 0 )); then
    set +e
    # If the final PATCH succeeded despite a lost response, the
    # pair is already committed. If GitHub cannot be reached,
    # retain backups for the next invocation instead of guessing.
    body=$(committed) || return "$status"
    if [[ "$body" == *"Seed generation: $suffix."* ]]; then return "$status"; fi
    for profile in "${profile_names[@]}"; do
      name="$asset_prefix-$profile.zip"
      if [[ -n "${staged[$profile]:-}" ]]; then
        rename_asset "${staged[$profile]}" "$name.staged-$suffix"
      fi
      if [[ -n "${previous[$profile]:-}" ]]; then
        rename_asset "${previous[$profile]}" "$name"
      fi
    done
  fi
}
trap rollback EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
# Optional maintainer report: publish only after the seed generation commits.
# A stale report is identifiable by its generation name and cannot affect
# the canonical archive/manifest transaction.
publish_difference_report() {
  local file="${AE_DIFFERENCE_REPORT:-}" owner profile digest body name id downloaded snapshot old_name old_id
  [[ -n "$file" ]] || return 0
  [[ -f "$file" && ! -L "$file" ]] || return 1
  [[ "$(stat -c%s "$file")" -le 5242880 ]] || return 1
  body=$(committed) || return 1
  [[ "$body" == *"Seed generation: $suffix."* ]] || return 1
  owner=$("$AE_SEED_VERIFIER" --seed-contract | jq -er '.database') || return 1
  jq -e --arg owner "$owner" '.format == 1 and .owner == $owner and .outcome == "candidate" and .report_error != true' "$file" >/dev/null || return 1
  for profile in "${profile_names[@]}"; do
    digest=$(jq -er '.sha256' "verified-manifests/$profile/manifest.json") || return 1
    jq -e --arg profile "$profile" --arg digest "$digest" '.profiles[$profile] == $digest' "$file" >/dev/null || return 1
  done
  name="$asset_prefix-difference-$suffix.json"
  id=$(upload_asset "$file" "$name" application/json) || return 1
  downloaded=$(mktemp) || return 1
  if ! curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
    --connect-timeout 15 --max-time 120 --max-filesize 5242880 --retry 2 \
    "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$name" -o "$downloaded" ||
    ! cmp -s "$file" "$downloaded"; then
    rm -f "$downloaded"
    delete_asset "$id" || true
    return 1
  fi
  rm -f "$downloaded"
  snapshot=$(assets) || return 1
  while IFS=$'\t' read -r old_name old_id; do
    if [[ "$old_name" != "$name" && "$old_name" == "$asset_prefix-difference-"* &&
          "${old_name#"$asset_prefix-difference-"}" =~ ^[0-9]+-[0-9]+\.json$ ]]; then
      delete_asset "$old_id" || echo "::warning::Older difference report retained for $old_name"
    fi
  done <<< "$snapshot"
  return 0
}
for profile in "${profile_names[@]}"; do
  name="$asset_prefix-$profile.zip"
  stage="$name.staged-$suffix"
  staged[$profile]=$(upload_asset "packages/$name" "$stage" application/zip)
  proof="$asset_prefix-$profile.manifest-$suffix.json"
  manifest="verified-manifests/$profile/manifest.json"
  upload_asset "$manifest" "$proof" application/json >/dev/null
  fetch_equal_public "$proof" "$manifest" "packages/$proof" 33554432
  # External checksum is generation-scoped just like the proof manifest.
  # Verify its actual public bytes before replacing any canonical archive.
  checksum="$asset_prefix-$profile.archive-sha256-$suffix.txt"
  (cd packages && sha256sum "$name" > "$checksum")
  upload_asset "packages/$checksum" "$checksum" text/plain >/dev/null
  fetch_equal_public "$checksum" "packages/$checksum" "packages/$checksum.served" 4096
  previous[$profile]=$(asset_id "$name")
done
for profile in "${profile_names[@]}"; do
  name="$asset_prefix-$profile.zip"
  if [[ -n "${previous[$profile]}" ]]; then
    echo "Preserving $name as previous generation (asset ${previous[$profile]})"
    rename_asset "${previous[$profile]}" "$name.previous-$suffix"
  fi
  echo "Promoting $name (asset ${staged[$profile]})"
  rename_asset "${staged[$profile]}" "$name"
done
for profile in "${profile_names[@]}"; do
  name="$asset_prefix-$profile.zip"
  verify_download "$name" "packages/$name" "$profile"
done
previous_body=$(committed)
previous_generation=$(grep -oE 'Seed generation: [0-9]+-[0-9]+\.' <<< "$previous_body" | sed -E 's/Seed generation: ([0-9]+-[0-9]+)\./\1/' || true)
if [[ "$tag" == wiki-reference-v1 || "$tag" == wiki-reference-v2 ]]; then notes="$notes Verified publication UTC epoch: $(date +%s)."; fi
payload=$(jq -nc --arg notes "$notes" '{draft:false,prerelease:true,make_latest:"false",body:$notes}')
api -X PATCH -H 'Content-Type: application/json' -d "$payload" "$base/releases/$release_id" >/dev/null
# Do not remove any previous valid assets until BOTH public URLs
# independently serve the expected, internally verified ZIP bytes.
trap - EXIT INT TERM
for profile in "${profile_names[@]}"; do
  if [[ -n "${previous[$profile]}" ]]; then
    delete_asset "${previous[$profile]}" || echo "::warning::Previous asset retained for $profile"
  fi
done
snapshot=$(assets)
while IFS=$'\t' read -r name id; do
  for profile in "${profile_names[@]}"; do
    for kind in manifest archive-sha256; do
      prefix="$asset_prefix-$profile.$kind-"
      extension=json
      if [[ "$kind" == "archive-sha256" ]]; then extension=txt; fi
      if [[ "$name" == "$prefix"* && "${name#"$prefix"}" =~ ^([0-9]+-[0-9]+)\.$extension$ ]]; then
        generation="${BASH_REMATCH[1]}"
        if [[ "$generation" != "$suffix" && "$generation" != "$previous_generation" ]]; then
          delete_asset "$id" || echo "::warning::Older verification proof retained for $name"
        fi
      fi
    done
  done
done <<< "$snapshot"
if ! publish_difference_report; then
  echo "::warning::Difference report unavailable; the verified seed generation remains committed"
fi
api "$base/releases/$release_id" | jq -e '{html_url, draft, tag_name, assets: [.assets[] | {name, size, browser_download_url}]} | select(.draft == false)'
