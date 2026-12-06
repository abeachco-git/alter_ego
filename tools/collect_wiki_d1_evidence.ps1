#requires -Version 5.1
<#
.SYNOPSIS
    Bounded, read-only D1 Wiki source evidence collection.
.DESCRIPTION
    Without -Collect, print the plan without making any requests.
    With -Collect, write one ZIP for offline review, even after partial failure.
    No game account, API key, credentials, installs, cache changes or uploads.
#>
[CmdletBinding()]
param(
    [switch]$Collect,
    [switch]$VendorPilot,
    [switch]$SourceContract,
    [switch]$SelfTest,
    [ValidateRange(0,1)][int]$PriorPilotAttempts = 0,
    [string]$OutputDirectory = (Join-Path $HOME 'AlterEgo-Evidence')
)

$ErrorActionPreference = 'Stop'
$Endpoint = 'https://wiki.guildwars2.com/api.php'
$MaxRequests = 6
$TimeoutSeconds = 20
$MaxBodyBytes = 2 * 1024 * 1024
$MinDelayMs = 2000
$MaxDependencyTitles = 20
$MaxDiscoveredDependencies = 512
$MaxUriChars = 8192
$VendorPages = @('Acolyte of Balance Dexx', 'Basic Magnetite Exchange Operative')

# Exact requested titles; a missing candidate is evidence, not a reason to
# search for another spelling. Redirect resolution is performed by MediaWiki.
$VendorRoots = @(
    'Template:Vendor table row', 'Template:Vendor table row/doc',
    'Template:Vendor table header', 'Template:Vendor table header/doc',
    'Property:Has item cost', 'Property:Has item currency',
    'Property:Has item value', 'Property:Has game id',
    'Property:Has context', 'Property:Has availability',
    'Property:Has item quantity', 'Property:Has fields',
    'Guild Wars 2 Wiki:NPC formatting'
) + $VendorPages
$ClassRoots = @(
    'Template:Currency', 'Template:Currency/doc',
    'Template:Currency infobox', 'Template:Currency infobox/doc',
    'Template:Item infobox', 'Template:Item infobox/doc',
    'Currency', 'Item', 'Coin', 'Gold', 'Magnetite Shard', 'Chak Egg',
    'Guild Wars 2 Wiki:Item formatting', 'Guild Wars 2 Wiki:Copyrights'
)

if ($VendorPilot -and $SourceContract) { throw 'Choose only one mode.' }
# The current approved collection is the vendor pilot; the old source mode is explicit only.
$VendorPilot = -not $SourceContract
if ($PriorPilotAttempts -and -not $VendorPilot) { throw 'PriorPilotAttempts requires VendorPilot.' }
$PilotGlobal = '[[Sells item::+]][[Has vendor::+]]'
$PilotFields = '|?Sells item|?Sells item.Has game id=Item ID|?Has vendor|?Has vendor.Located in=Location|?Has vendor.Has availability=Vendor availability|?Has availability=Offer availability|?Has item quantity|?Has item cost|?Has vendor section|?Has requirement|?Is purchasable during collection|?Has daily purchase cap|?Has weekly purchase cap|?Has seasonal purchase cap|?Has character purchase cap|?Has total purchase cap'
$PilotTitles = @('Currency','Trade Contract','Trade Contracts','Magnetite Shard','Chak Egg','Template:Vendor table row','Guild Wars 2 Wiki:Copyrights')
$Plan = [ordered]@{
    endpoint = $Endpoint
    maximum_requests = $MaxRequests
    maximum_titles_per_dependency_batch = $MaxDependencyTitles
    maximum_discovered_dependencies = $MaxDiscoveredDependencies
    timeout_seconds_per_request = $TimeoutSeconds
    maximum_response_bytes = $MaxBodyBytes
    overflow_probe_bytes_per_request = 1
    maximum_total_response_bytes = $MaxRequests * $MaxBodyBytes
    minimum_delay_after_previous_request_ms = $MinDelayMs
    vendor_source_titles = $VendorRoots
    resource_class_titles = $ClassRoots
    vendor_render_titles = $VendorPages
    dependency_batches = 2
    application_retries = 0
    automatic_http_redirects = 0
    pagination = $false
}
if ($VendorPilot) {
    $Plan = [ordered]@{
        endpoint=$Endpoint; mode='vendor-pilot'; maximum_requests=$MaxRequests
        prior_attempts=$PriorPilotAttempts
        prior_attempt_detail=$(if ($PriorPilotAttempts) {'GET 1: DNS failure; no HTTP response; GET 2 unavailable'})
        maximum_remaining_attempts=($MaxRequests-$PriorPilotAttempts)
        timeout_seconds_per_request=$TimeoutSeconds; maximum_response_bytes=$MaxBodyBytes
        maximum_total_response_bytes=($MaxRequests*$MaxBodyBytes); maximum_url_chars=$MaxUriChars
        minimum_delay_after_previous_request_ms=$MinDelayMs; application_retries=0; automatic_http_redirects=0
        global_query=$PilotGlobal; printouts=$PilotFields; limit=50
        scopes=@('1 global offset 0','2 returned progressing offset only','3 global repeat offset 0','4 Dexx offset 0','5 Magnetite offset 0','6 revision titles')
        vendor_pages=$VendorPages; revision_titles=$PilotTitles
    }
}
if ($SelfTest -and $Collect) { throw 'SelfTest never makes network requests.' }
if (-not $Collect -and -not $SelfTest) {
    $Plan | ConvertTo-Json -Depth 8
    Write-Host 'Plan only. Add -Collect to authorize this one bounded run.'
    return
}

Add-Type -AssemblyName System.Net.Http
try { Add-Type -AssemblyName System.IO.Compression.FileSystem }
catch { Add-Type -AssemblyName System.IO.Compression.ZipFile }
$Utf8 = [System.Text.UTF8Encoding]::new($false)
$RunId = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8)
$Stage = Join-Path ([IO.Path]::GetTempPath()) ('alter-ego-d1-' + $RunId)
$null = [IO.Directory]::CreateDirectory($Stage)
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$null = [IO.Directory]::CreateDirectory($OutputDirectory)
$ZipPath = Join-Path $OutputDirectory (('AlterEgo-D1-' + $(if ($VendorPilot) {'Vendor-Pilot-'} else {'Wiki-Evidence-'}) + $RunId + '.zip'))
$script:Records = [System.Collections.Generic.List[object]]::new()
$script:Seen = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$script:Candidates = [System.Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
$script:Revisions = [System.Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
$script:Aliases = [System.Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
$script:Skipped = [System.Collections.Generic.List[object]]::new()
$script:StopReason = $null
$script:OmittedDependencies = 0
$script:OmittedSkipped = 0
$script:Started = [DateTime]::UtcNow.ToString('o')
$ResourcePattern = '(?i)vendor|currenc|coin|cost|price|exchange|trade|item|infobox|availab|require|condition|semantic|smw'

function Field($Object, [string]$Name) {
    if ($null -ne $Object) {
        $p = $Object.PSObject.Properties[$Name]
        if ($null -ne $p) { return $p.Value }
    }
}
function Title-Key([string]$Title) {
    $t = ($Title.Replace('_',' ').Trim() -replace '\s+', ' ')
    if ($t.Length -eq 0) { return '' }
    # MediaWiki first-letter normalization, not case folding the whole title.
    $i = $t.IndexOf(':')
    if ($i -lt 0) { return $t.Substring(0,1).ToUpperInvariant() + $t.Substring(1) }
    $ns = $t.Substring(0,$i).Trim()
    $rest = $t.Substring($i+1).Trim()
    if ($rest.Length -eq 0) { return $t }
    return $ns.Substring(0,1).ToUpperInvariant() + $ns.Substring(1) + ':' +
        $rest.Substring(0,1).ToUpperInvariant() + $rest.Substring(1)
}
function Add-Dependency([string]$Title, [string]$Source, [string]$Relation, [int]$Priority) {
    $t = Title-Key $Title
    if ($t.Length -eq 0 -or $t.Length -gt 180 -or $t -match '[\x00-\x1f\[\]{}|<>#?]' -or
        $t -notmatch '^(Template|Module):[^:]+$') {
        if ($script:Skipped.Count -lt 128) {
            $script:Skipped.Add([ordered]@{ title=$Title; source=$Source; reason='unsupported literal title' })
        } else { $script:OmittedSkipped++ }
        return
    }
    if ($t -match '^(?i:template):') { $t = 'Template:' + $t.Substring(9) }
    elseif ($t -match '^(?i:module):') { $t = 'Module:' + $t.Substring(7) }
    if ($script:Seen.Contains($t)) { return }
    if (-not $script:Candidates.ContainsKey($t) -and $script:Candidates.Count -ge $MaxDiscoveredDependencies) {
        $script:OmittedDependencies++
        return
    }
    if (-not $script:Candidates.ContainsKey($t) -or $Priority -lt $script:Candidates[$t].priority) {
        $script:Candidates[$t] = [pscustomobject]@{
            title=$t; source=$Source; relation=$Relation; priority=$Priority
        }
    }
}
function Find-LiteralDependencies([string]$Text, [string]$Source, [bool]$Core) {
    if (-not $Text) { return }
    foreach ($m in [regex]::Matches($Text, '(?i)(?<!\{)\{\{(?!\{)\s*#invoke\s*:\s*([^|{}\r\n]+)')) {
        $module = $m.Groups[1].Value.Trim()
        if ($module -notmatch '^(?i:Module):') { $module = 'Module:' + $module }
        Add-Dependency $module $Source 'literal #invoke' 0
    }
    foreach ($m in [regex]::Matches($Text, '(?i)\b(?:require|mw\.loadData|mw\.loadJsonData)\s*\(?\s*[''"]((?:Module:)[^''"\r\n]+)[''"]')) {
        Add-Dependency $m.Groups[1].Value $Source 'literal Lua dependency' 0
    }
    foreach ($m in [regex]::Matches($Text, '(?<!\{)\{\{(?!\{)\s*([^{}|\r\n]+?)\s*(?=\||\}\})')) {
        $name = $m.Groups[1].Value.Trim()
        if ($name -match '^[#!]' -or $name -match '^[A-Z_0-9]+$' -or $name -match '^(?i:subst|safesubst|msgnw):') { continue }
        if ($name -notmatch ':') { $name = 'Template:' + $name }
        if ($name -notmatch '^(?i:Template|Module):') { continue }
        if ($Core -or $name -match $ResourcePattern) {
            Add-Dependency $name $Source 'literal template transclusion' 1
        }
    }
}
function Query-Uri($Parameters) {
    $parts = foreach ($key in $Parameters.Keys) {
        [Uri]::EscapeDataString([string]$key) + '=' + [Uri]::EscapeDataString([string]$Parameters[$key])
    }
    $url = $Endpoint + '?' + ($parts -join '&')
    if ($url.Length -gt $MaxUriChars) { throw 'Request URL exceeds fixed limit.' }
    return $url
}
function Wait-Result($Task, $Clock, $Cancellation) {
    $remaining = [int][Math]::Floor(1000 * $TimeoutSeconds - $Clock.Elapsed.TotalMilliseconds)
    if ($remaining -le 0 -or -not $Task.Wait($remaining)) {
        $Cancellation.Cancel()
        throw [TimeoutException]::new('Whole-request deadline exceeded.')
    }
    return $Task.GetAwaiter().GetResult()
}
# Serialize explicitly, verify nonempty parseable bytes, and never replace
# the diagnostic stage with a ZIP containing an empty/corrupt manifest.
function Write-CheckedJson([string]$Path, $Document) {
    $encoded = ConvertTo-Json -InputObject $Document -Depth 24 -ErrorAction Stop
    if ($encoded -isnot [string] -or [string]::IsNullOrWhiteSpace($encoded)) {
        throw 'JSON serialization returned no document.'
    }
    $decoded = ConvertFrom-Json -InputObject $encoded -ErrorAction Stop
    if ($null -eq $decoded) { throw 'JSON round-trip produced no object.' }
    [IO.File]::WriteAllText($Path,$encoded,$Utf8)
    if ((Get-Item -LiteralPath $Path).Length -le 0) { throw 'Empty JSON output.' }
    return $decoded
}
# Use explicit file streams and verify actual archived member bytes, not provider metadata.
function File-Sha256([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $hasher = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = ([BitConverter]::ToString($hasher.ComputeHash($stream))).Replace('-','').ToLowerInvariant()
        if ($hash -notmatch '^[0-9a-f]{64}$') { throw 'Invalid SHA-256.' }
        return $hash
    } finally { $hasher.Dispose(); $stream.Dispose() }
}
function Write-VerifiedArchive([string]$Directory,[string]$ArchivePath) {
    $files = @([IO.Directory]::GetFiles($Directory))
    $expected = @{}
    foreach ($path in $files) { $expected[[IO.Path]::GetFileName($path)] = File-Sha256 $path }
    if (-not $expected.ContainsKey('retrieval-manifest.json') -or -not $expected.ContainsKey('manifest.sha256')) {
        throw 'Missing manifest or digest.'
    }
    $manifestPath = Join-Path $Directory 'retrieval-manifest.json'
    $manifestHash = $expected['retrieval-manifest.json']
    if ([IO.File]::ReadAllText((Join-Path $Directory 'manifest.sha256')).Trim() -cne ($manifestHash + '  retrieval-manifest.json')) {
        throw 'Manifest digest file mismatch.'
    }
    $null = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($manifestPath)) -ErrorAction Stop
    [IO.Compression.ZipFile]::CreateFromDirectory($Directory,$ArchivePath,[IO.Compression.CompressionLevel]::Optimal,$false)
    $archive = [IO.Compression.ZipFile]::OpenRead($ArchivePath)
    try {
        if ($archive.Entries.Count -ne $expected.Count) { throw 'Archive member count mismatch.' }
        $seen = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($entry in $archive.Entries) {
            if (-not $expected.ContainsKey($entry.FullName) -or -not $seen.Add($entry.FullName)) { throw 'Unexpected archive member.' }
            $stream = $entry.Open()
            $hasher = [Security.Cryptography.SHA256]::Create()
            try {
                $digest = ([BitConverter]::ToString($hasher.ComputeHash($stream))).Replace('-','').ToLowerInvariant()
                if ($digest -cne $expected[$entry.FullName]) { throw 'Archive member digest mismatch.' }
            } finally { $hasher.Dispose(); $stream.Dispose() }
        }
    } finally { $archive.Dispose() }
}
# Exercise the real manifest serialization, hashing and ZIP path before spending a GET.
$preflight = $Stage + '-preflight'
$preflightZip = $preflight + '.zip'
$null = [IO.Directory]::CreateDirectory($preflight)
try {
    $m = Join-Path $preflight 'retrieval-manifest.json'
    $doc = [pscustomobject]@{format=1; collector_version='1.3'; plan=$Plan; requests_attempted=1; requests=@([pscustomobject]@{number=1; body_bytes=2; outcome='synthetic'})}
    $checked = Write-CheckedJson $m $doc
    if ($checked.requests_attempted -ne 1 -or @($checked.requests).Count -ne 1) { throw 'Preflight round-trip mismatch.' }
    $hash = File-Sha256 $m
    [IO.File]::WriteAllText((Join-Path $preflight 'manifest.sha256'),($hash + '  retrieval-manifest.json' + [Environment]::NewLine),$Utf8)
    Write-VerifiedArchive $preflight $preflightZip
    Write-Host 'Offline manifest/ZIP preflight passed.'
} finally {
    if ([IO.File]::Exists($preflightZip)) { [IO.File]::Delete($preflightZip) }
    if ([IO.Directory]::Exists($preflight)) { [IO.Directory]::Delete($preflight,$true) }
}
if ($SelfTest) { [IO.Directory]::Delete($Stage,$true); return }

function Invoke-EvidenceGet([string]$Name, $Parameters, [string[]]$Titles) {
    if ($script:StopReason) { return }
    if ($script:Records.Count + $PriorPilotAttempts -ge $MaxRequests) {
        $script:StopReason = 'request budget exhausted'
        return
    }
    $url = Query-Uri $Parameters
    if ($script:Records.Count -gt 0) { Start-Sleep -Milliseconds $MinDelayMs }
    $n = $script:Records.Count + 1
    $record = [ordered]@{
        number=$n; purpose=$Name; method='GET'; url=$url; requested_titles=@($Titles)
        requested_oldid=$Parameters['oldid']; started_utc=[DateTime]::UtcNow.ToString('o')
        headers_received_utc=$null; finished_utc=$null; elapsed_ms=$null
        http_status=$null; content_type=$null; content_encoding=$null
        content_length=$null; server_date=$null; retry_after=$null; etag=$null
        body_file=$null; body_bytes=0; body_complete=$false; sha256=$null
        outcome='started'; error_type=$null; revisions=@(); normalized=@(); redirects=@()
        rendered_revision_id=$null; warnings=$null; offset=$null; result_count=$null; result_keys=@(); continuation=$null
    }
    $script:Records.Add($record)
    foreach ($title in $Titles) { [void]$script:Seen.Add((Title-Key $title)) }
    Write-Host ("Request {0}/{1}: {2}" -f $n,$MaxRequests,$Name)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $cancel = [Threading.CancellationTokenSource]::new()
    $cancel.CancelAfter([TimeSpan]::FromSeconds($TimeoutSeconds))
    $memory = [IO.MemoryStream]::new()
    $request = $null
    $response = $null
    $stream = $null
    $json = $null
    try {
        $request = [Net.Http.HttpRequestMessage]::new([Net.Http.HttpMethod]::Get, $url)
        $response = Wait-Result ($Client.SendAsync($request,[Net.Http.HttpCompletionOption]::ResponseHeadersRead,$cancel.Token)) $clock $cancel
        $record.headers_received_utc = [DateTime]::UtcNow.ToString('o')
        $record.http_status = [int]$response.StatusCode
        $record.content_type = [string]$response.Content.Headers.ContentType
        $record.content_encoding = @($response.Content.Headers.ContentEncoding) -join ','
        $record.content_length = $response.Content.Headers.ContentLength
        $record.server_date = [string]$response.Headers.Date
        $record.retry_after = [string]$response.Headers.RetryAfter
        $record.etag = [string]$response.Headers.ETag
        $stream = Wait-Result ($response.Content.ReadAsStreamAsync()) $clock $cancel
        $buffer = [byte[]]::new(16384)
        while ($true) {
            # Read at most one byte beyond the archival cap to detect overflow.
            $want = [int][Math]::Min($buffer.Length, $MaxBodyBytes - $memory.Length + 1)
            $got = Wait-Result ($stream.ReadAsync($buffer,0,$want,$cancel.Token)) $clock $cancel
            if ($got -eq 0) { $record.body_complete = $true; break }
            $keep = [int][Math]::Min($got,$MaxBodyBytes - $memory.Length)
            if ($keep -gt 0) { $memory.Write($buffer,0,$keep) }
            if ($got -gt $keep) { $record.outcome = 'body_limit'; break }
        }
        if (-not $record.body_complete) { $script:StopReason = 'response size limit exceeded' }
        elseif ($record.http_status -ne 200) {
            $record.outcome = 'http_error'
            $script:StopReason = 'HTTP ' + $record.http_status + '; no retry or redirect'
        }
        elseif ($record.content_encoding -and $record.content_encoding -ne 'identity') {
            $record.outcome = 'unsupported_encoding'
            $script:StopReason = 'non-identity encoded response; raw bytes retained'
        }
        else {
            $json = $Utf8.GetString($memory.ToArray()) | ConvertFrom-Json -ErrorAction Stop
            $record.warnings = Field $json 'warnings'
            if ($null -eq $json -or (Field $json 'error') -or (Field $json 'errors') -or (Field $json 'continue')) {
                $record.outcome = 'api_error_or_continuation'
                $script:StopReason = 'API error or unexpected continuation; no pagination'
            }
            elseif (Field $json 'warnings') {
                $record.outcome = 'api_warning'
                $script:StopReason = 'API warning; raw response retained for review'
            }
            else { $record.outcome = 'captured' }
        }
    }
    catch {
        $record.outcome = 'request_or_decode_failure'
        $record.error_type = $_.Exception.GetType().FullName
        $script:StopReason = 'transport, timeout or response decoding failure; no retry'
    }
    finally {
        $clock.Stop()
        $record.finished_utc = [DateTime]::UtcNow.ToString('o')
        $record.elapsed_ms = [long]$clock.Elapsed.TotalMilliseconds
        if ($null -ne $response -or $memory.Length -gt 0) {
            $file = '{0:D2}-{1}.raw.json' -f $n,$Name
            $path = Join-Path $Stage $file
            [IO.File]::WriteAllBytes($path,$memory.ToArray())
            $record.body_file = $file
            $record.body_bytes = (Get-Item -LiteralPath $path).Length
            $record.sha256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        if ($null -ne $stream) { $stream.Dispose() }
        if ($null -ne $response) { $response.Dispose() }
        if ($null -ne $request) { $request.Dispose() }
        $memory.Dispose()
        $cancel.Dispose()
        # Independent per-request journal before revision/dependency processing.
        # The raw response is authoritative for returned revision metadata.
        # If final aggregation fails, the stage still contains these records.
        $journal = Join-Path $Stage ('{0:D2}-{1}.request.json' -f $n,$Name)
        try {
            $check = Write-CheckedJson $journal ([pscustomobject]$record)
            if ($check.number -ne $n -or $check.sha256 -ne $record.sha256) {
                throw 'Request journal round-trip mismatch.'
            }
        }
        catch {
            $script:StopReason = 'request journal serialization failed; no more requests'
            throw
        }
    }
    # Even rejected bodies remain in the archive. Never follow their hints.
    if ($record.outcome -eq 'captured') { return [pscustomobject]@{ Json=$json; Record=$record } }
}
function Read-RevisionBatch([string]$Name,[string[]]$Titles) {
    if ($script:StopReason -or $Titles.Count -eq 0) { return }
    $p = [ordered]@{
        action='query'; format='json'; formatversion='2'; maxlag='5'
        prop='revisions'; rvprop='ids|timestamp|content'; rvslots='main'
        redirects='1'; titles=($Titles -join '|')
    }
    $result = Invoke-EvidenceGet $Name $p $Titles
    if ($null -eq $result) { return }
    $query = Field $result.Json 'query'
    $pages = @(Field $query 'pages')
    if ($pages.Count -eq 0) {
        $result.Record.outcome = 'unexpected_revision_envelope'
        $script:StopReason = 'missing revision page array'
        return
    }
    $result.Record.normalized = @(Field $query 'normalized')
    $result.Record.redirects = @(Field $query 'redirects')
    foreach ($link in ($result.Record.normalized + $result.Record.redirects)) {
        $from = Title-Key ([string](Field $link 'from'))
        $to = Title-Key ([string](Field $link 'to'))
        if ($from -and $to) {
            $script:Aliases[$from] = $to
            [void]$script:Seen.Add($from)
            [void]$script:Seen.Add($to)
        }
    }
    $metadata = [System.Collections.Generic.List[object]]::new()
    foreach ($page in $pages) {
        $title = [string](Field $page 'title')
        $key = Title-Key $title
        if ($key) { [void]$script:Seen.Add($key) }
        $revs = @(Field $page 'revisions')
        $rev = $null
        if ($revs.Count -eq 1) { $rev = $revs[0] }
        $missing = ($null -ne (Field $page 'missing')) -or ($null -ne (Field $page 'invalid'))
        $meta = [ordered]@{
            title=$title; namespace=(Field $page 'ns'); page_id=(Field $page 'pageid')
            revision_id=(Field $rev 'revid'); parent_revision_id=(Field $rev 'parentid')
            revision_timestamp=(Field $rev 'timestamp'); missing=$missing
            revision_count=$revs.Count
        }
        $metadata.Add($meta)
        if ($missing -or -not $key -or [string]$meta.revision_id -notmatch '^[1-9][0-9]{0,18}$' -or
            [string]$meta.page_id -notmatch '^[1-9][0-9]{0,18}$') { continue }
        $script:Revisions[$key] = $meta
        $main = Field (Field $rev 'slots') 'main'
        $source = Field $main 'content'
        if ($null -eq $source) { $source = Field $main '*' }
        if ($null -eq $source) { $source = Field $rev '*' }
        $core = ($meta.namespace -in @(10,828)) -and $title -notmatch '/doc$'
        if ($core -or $VendorPages -ccontains $title) {
            Find-LiteralDependencies ([string]$source) $title $core
        }
    }
    $result.Record.revisions = $metadata.ToArray()
}
function Find-PinnedRevision([string]$Title) {
    $key = Title-Key $Title
    $visited = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    while ($script:Aliases.ContainsKey($key) -and $visited.Add($key)) { $key = $script:Aliases[$key] }
    if ($script:Revisions.ContainsKey($key)) { return $script:Revisions[$key] }
}
function Read-VendorRender([string]$Title,[string]$Name) {
    if ($script:StopReason) { return }
    $meta = Find-PinnedRevision $Title
    if ($null -eq $meta) {
        $script:Skipped.Add([ordered]@{ title=$Title; reason='no returned revision for pinned render' })
        return
    }
    $p = [ordered]@{
        action='parse'; format='json'; formatversion='2'; maxlag='5'
        oldid=[string]$meta.revision_id; prop='text|templates|revid'
    }
    $result = Invoke-EvidenceGet $Name $p @($Title)
    if ($null -eq $result) { return }
    $parse = Field $result.Json 'parse'
    $result.Record.rendered_revision_id = Field $parse 'revid'
    if ($result.Record.rendered_revision_id -ne $meta.revision_id -or
        (Field $parse 'pageid') -ne $meta.page_id) {
        $result.Record.outcome = 'unexpected_render_identity'
        $script:StopReason = 'rendered page/revision mismatch'
        return
    }
    foreach ($template in @(Field $parse 'templates')) {
        $t = Field $template 'title'
        if (-not $t) { $t = Field $template '*' }
        if (-not $t -and $template -is [string]) { $t = $template }
        if ($t -and $t -match $ResourcePattern) {
            Add-Dependency ([string]$t) $Title 'rendered transclusion list' 2
        }
    }
}
function Read-PilotAsk([string]$Name,[string]$Scope,[int]$Offset,[string[]]$PreviousKeys=@()) {
    if ($script:StopReason) { return }
    $p = [ordered]@{ action='ask'; format='json'; query=($Scope+$PilotFields+'|limit=50|offset='+$Offset) }
    $result = Invoke-EvidenceGet $Name $p @()
    if ($null -eq $result) { return }
    $record = $result.Record
    $record.offset = $Offset
    $query = Field $result.Json 'query'
    $rows = Field $query 'results'
    $next = Field $result.Json 'query-continue-offset'
    $keys = @()
    if ($null -ne $rows) {
        if ($rows -is [array]) {
            if ($rows.Count -ne 0) { $script:StopReason='unexpected nonempty result array' }
        } else { $keys = @($rows.PSObject.Properties | ForEach-Object { $_.Name } | Sort-Object -CaseSensitive) }
    }
    $record.result_keys=$keys; $record.result_count=$keys.Count; $record.continuation=$next
    $declared = Field $query 'count'
    if ($null -eq $query -or $null -eq $rows -or $keys.Count -gt 50 -or
        ($null -ne $declared -and [string]$declared -ne [string]$keys.Count)) {
        $script:StopReason='unexpected SMW result envelope or count'
    }
    foreach ($key in $keys) {
        if ([string]::IsNullOrWhiteSpace($key) -or $PreviousKeys -ccontains $key) {
            $script:StopReason='invalid or overlapping traversal key'; break
        }
        $row = Field $rows $key
        if ($null -eq (Field $row 'printouts')) { $script:StopReason='missing row printouts'; break }
    }
    if ($null -ne $next -and ([string]$next -notmatch '^[1-9][0-9]{0,8}$' -or
        [long]$next -ne ([long]$Offset+$keys.Count) -or $keys.Count -ne 50)) {
        $script:StopReason='suspect SMW continuation; do not follow'
    }
    if ($script:StopReason) { $record.outcome='rejected_traversal'; return }
    return $result
}
function Pending-Dependencies {
    $script:Candidates.Values | Where-Object { -not $script:Seen.Contains($_.title) } |
        Sort-Object priority,title
}

# Disable cookies, automatic HTTP redirects, automatic decompression and
# implicit default credentials. MediaWiki title redirects stay within API JSON.
$Handler = [Net.Http.HttpClientHandler]::new()
$Handler.AllowAutoRedirect = $false
$Handler.UseCookies = $false
$Handler.UseDefaultCredentials = $false
$Handler.AutomaticDecompression = [Net.DecompressionMethods]::None
$Client = [Net.Http.HttpClient]::new($Handler)
$Client.Timeout = [TimeSpan]::FromSeconds($TimeoutSeconds)
$Client.DefaultRequestHeaders.UserAgent.ParseAdd('AlterEgo-D1-Evidence/1.2 (+https://github.com/abeachco-git/alter_ego)')
$Client.DefaultRequestHeaders.Accept.ParseAdd('application/json')
$Client.DefaultRequestHeaders.AcceptEncoding.ParseAdd('identity')
try {
    if ($VendorPilot) {
        if (-not $PriorPilotAttempts) {
            $first = Read-PilotAsk 'pilot-1-global' $PilotGlobal 0
            if ($null -ne $first -and $null -ne $first.Record.continuation) {
                $null = Read-PilotAsk 'pilot-2-continuation' $PilotGlobal ([int]$first.Record.continuation) $first.Record.result_keys
            } else { $script:Skipped.Add([ordered]@{purpose='pilot-2-continuation';reason='no qualified progressing continuation'}) }
        } else {
            $script:Skipped.Add([ordered]@{purpose='pilot-1-global';reason='prior attempted DNS failure; no retry'})
            $script:Skipped.Add([ordered]@{purpose='pilot-2-continuation';reason='no returned continuation'})
        }
        $null = Read-PilotAsk 'pilot-3-repeat' $PilotGlobal 0
        $null = Read-PilotAsk 'pilot-4-dexx' '[[Sells item::+]][[Has vendor::Acolyte of Balance Dexx]]' 0
        $null = Read-PilotAsk 'pilot-5-magnetite' '[[Sells item::+]][[Has vendor::Basic Magnetite Exchange Operative]]' 0
        Read-RevisionBatch 'pilot-6-revisions' $PilotTitles
    } else {
    Read-RevisionBatch 'vendor-contract' $VendorRoots
    $unseenRoots = @($ClassRoots | Where-Object { -not $script:Seen.Contains((Title-Key $_)) })
    Read-RevisionBatch 'resource-classes' $unseenRoots
    Read-VendorRender $VendorPages[0] 'dexx-render'
    Read-VendorRender $VendorPages[1] 'magnetite-render'
    for ($wave=1; $wave -le 2; $wave++) {
        if ($script:StopReason) { break }
        $pending = @(Pending-Dependencies | Select-Object -First $MaxDependencyTitles)
        if ($pending.Count -eq 0) { break }
        $titles = @($pending | ForEach-Object { $_.title })
        # Keep the batch inside the URL cap without silently dropping titles.
        # Shorter batches leave the remaining titles visible in the manifest.
        while ($titles.Count -gt 0) {
            $probe = [ordered]@{ action='query'; format='json'; formatversion='2'; maxlag='5'; prop='revisions'; rvprop='ids|timestamp|content'; rvslots='main'; redirects='1'; titles=($titles -join '|') }
            try { $null = Query-Uri $probe; break }
            catch { $titles = @($titles | Select-Object -First ($titles.Count-1)) }
        }
        if ($titles.Count -eq 0) { break }
        Read-RevisionBatch ('dependencies-' + $wave) $titles
    }
    }
}
catch {
    if (-not $script:StopReason) { $script:StopReason = 'collector failure: ' + $_.Exception.GetType().FullName }
}
finally {
    $Client.Dispose()
}
$manifest = [ordered]@{
    format=1; purpose='D1 development source evidence, not qualified seed data'
    collector_version='1.2'; collector_sha256=(Get-FileHash -LiteralPath $PSCommandPath -Algorithm SHA256).Hash.ToLowerInvariant()
    started_utc=$script:Started; finished_utc=[DateTime]::UtcNow.ToString('o')
    plan=$Plan; requests_attempted=$script:Records.Count; total_pilot_attempts=($script:Records.Count+$PriorPilotAttempts)
    stop_reason=$script:StopReason
    total_archived_response_bytes=[long](($script:Records | ForEach-Object { $_['body_bytes'] } | Measure-Object -Sum).Sum)
    requests=$script:Records.ToArray()
    discovered_dependencies=@($script:Candidates.Values | Sort-Object priority,title)
    unrequested_dependencies=@(Pending-Dependencies)
    skipped=$script:Skipped.ToArray()
    omitted_dependency_references=$script:OmittedDependencies
    omitted_skipped_references=$script:OmittedSkipped
    known_limitations=@(
        'Literal dependency extraction is heuristic; dynamic Lua/template dependencies may be absent.',
        'Vendor oldid pins the article only; rendered transclusions can use current template revisions.',
        'Separate responses are not an atomic Wiki snapshot; no absence or completeness inference.',
        'A body marked incomplete is a captured prefix only. Raw bodies are not normalized proof.',
        $(if ($VendorPilot) {'Only returned progressing continuation; no authoritative absence or completeness inference.'} else {'No SMW catalogue repeat or continuation.'}),
        'No ArenaNet download, automatic retry or game/account access.'
    )
    reused_evidence=@(
        @{ name='Owner 500-offer SMW capture'; sha256='fb0e232d8fc639d2af534ef422811f1023c143f575fe119ba1c3b50713992bec' },
        @{ name='C1 review ZIP'; sha256='1b16de4d10954d4a3b1467adab1d56060c40bc90d59ffcdde7aedeee4988a193' },
        @{ name='C3 pilot artifact'; sha256='84ca933cb5e8b2e775b94165efca1b123625a2f4d61f3b23ca77b0b2df3651fc' },
        @{ name='Historical ArenaNet Standard/Full artifact'; sha256='99af945c0664a99d9f5a7c26b38eee5f0d6ab73b903141b1556a2297b22b0fbd' }
    )
}
# Keep raw evidence and its manifest out of the repository and application cache.
$manifestPath = Join-Path $Stage 'retrieval-manifest.json'
try {
    $checked = Write-CheckedJson $manifestPath ([pscustomobject]$manifest)
    if ($checked.format -ne 1 -or $checked.collector_version -ne '1.2' -or
        $checked.requests_attempted -ne $script:Records.Count -or
        @($checked.requests).Count -ne $script:Records.Count) {
        throw 'Manifest round-trip count or version mismatch.'
    }
    foreach ($record in @($checked.requests)) {
        if ($record.body_file) {
            $bodyPath = Join-Path $Stage $record.body_file
            if ((Get-Item -LiteralPath $bodyPath).Length -ne $record.body_bytes -or
                (Get-FileHash -LiteralPath $bodyPath -Algorithm SHA256).Hash.ToLowerInvariant() -ne $record.sha256) {
                throw 'Manifest body integrity mismatch.'
            }
        }
    }
}
catch {
    Write-Warning ('Evidence retained without a verified ZIP in: ' + $Stage)
    throw
}
$manifestHash = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText((Join-Path $Stage 'manifest.sha256'),($manifestHash + '  retrieval-manifest.json' + [Environment]::NewLine),$Utf8)
try {
    [IO.Compression.ZipFile]::CreateFromDirectory($Stage,$ZipPath,[IO.Compression.CompressionLevel]::Optimal,$false)
    $archive = [IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        $entry = $archive.GetEntry('retrieval-manifest.json')
        if ($null -eq $entry -or $entry.Length -ne (Get-Item -LiteralPath $manifestPath).Length) {
            throw 'Archived manifest length mismatch.'
        }
        $stream = $entry.Open()
        $hasher = [Security.Cryptography.SHA256]::Create()
        try {
            $entryHash = ([BitConverter]::ToString($hasher.ComputeHash($stream))).Replace('-','').ToLowerInvariant()
            if ($entryHash -ne $manifestHash) { throw 'Archived manifest checksum mismatch.' }
        }
        finally { $hasher.Dispose(); $stream.Dispose() }
    }
    finally { $archive.Dispose() }
}
catch {
    Write-Warning ('Evidence stage retained: ' + $Stage)
    throw
}
$zipHash = (Get-FileHash -LiteralPath $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
Remove-Item -LiteralPath $Stage -Recurse -Force
Write-Host ('Requests attempted: {0}/{1} (including {2} prior attempts)' -f ($script:Records.Count+$PriorPilotAttempts),$MaxRequests,$PriorPilotAttempts)
if ($script:StopReason) { Write-Host ('Stopped: ' + $script:StopReason) }
Write-Host ('Evidence ZIP: ' + $ZipPath)
Write-Host ('ZIP SHA-256: ' + $zipHash)
Write-Host 'Upload this ZIP to the existing D1 conversation for independent qualification.'
