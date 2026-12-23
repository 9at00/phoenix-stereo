param(
    [ValidateSet('patch', 'minor', 'major', 'none')]
    [string]$Bump = 'patch',
    [string]$Notes = '',
    [string]$Repo = '9at00/phoenix-stereo',
    [switch]$NoPublish,
    # Overrides used only for local testing against a mock server.
    [string]$ApiBase = 'https://api.github.com',
    [string]$UploadBase = 'https://uploads.github.com'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

function Fail([string]$msg) {
    Write-Host "[error] $msg" -ForegroundColor Red
    exit 1
}

if ($Repo -notmatch '^[\w.-]+/[\w.-]+$') { Fail "invalid -Repo '$Repo' (expected owner/name)" }
$ApiBase = $ApiBase.TrimEnd('/')
$UploadBase = $UploadBase.TrimEnd('/')

# ---------------------------------------------------------------------------
# 1) bump the version in src\version.h (the single source of truth)
# ---------------------------------------------------------------------------
$vhPath = Join-Path $root 'src\version.h'
$vhOld = [IO.File]::ReadAllText($vhPath)
$m = [regex]::Match($vhOld, '#define\s+VER_MAJOR\s+(\d+)\s*\r?\n\s*#define\s+VER_MINOR\s+(\d+)\s*\r?\n\s*#define\s+VER_PATCH\s+(\d+)')
if (-not $m.Success) { Fail 'cannot parse src\version.h' }
$maj = [int]$m.Groups[1].Value
$min = [int]$m.Groups[2].Value
$pat = [int]$m.Groups[3].Value
switch ($Bump) {
    'major' { $maj++; $min = 0; $pat = 0 }
    'minor' { $min++; $pat = 0 }
    'patch' { $pat++ }
}
$ver = "$maj.$min.$pat"
$tag = "v$ver"
$vhNew = "#ifndef VERSION_H`r`n#define VERSION_H`r`n#define VER_MAJOR $maj`r`n#define VER_MINOR $min`r`n#define VER_PATCH $pat`r`n#define VER_STR   `"$ver`"`r`n#endif`r`n"
if ($vhNew -ne $vhOld) {
    [IO.File]::WriteAllText($vhPath, $vhNew, (New-Object System.Text.UTF8Encoding($false)))
}
Write-Host "[version] $ver  tag=$tag  bump=$Bump"

# ---------------------------------------------------------------------------
# 2) build
# ---------------------------------------------------------------------------
$buildBat = Join-Path $root 'build-msvc.bat'
if (-not (Test-Path -LiteralPath $buildBat)) { Fail 'build-msvc.bat not found' }
Write-Host '[build] running build-msvc.bat ...'
& cmd.exe /c "`"$buildBat`""
$buildCode = $LASTEXITCODE
if ($buildCode -ne 0) {
    [IO.File]::WriteAllText($vhPath, $vhOld, (New-Object System.Text.UTF8Encoding($false)))
    Fail "build failed (exit $buildCode); src\version.h restored to previous version"
}

$exePath = Join-Path $root 'dist\phoenix-stereo.exe'
if (-not (Test-Path -LiteralPath $exePath)) { Fail 'build produced no dist\phoenix-stereo.exe' }

# ---------------------------------------------------------------------------
# 3) manifest (the app checks size + sha256 before installing the update)
# ---------------------------------------------------------------------------
$exeItem = Get-Item -LiteralPath $exePath
$sha = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash.ToLowerInvariant()
$manifest = [ordered]@{
    version = $ver
    asset   = 'phoenix-stereo.exe'
    size    = $exeItem.Length
    sha256  = $sha
} | ConvertTo-Json
$manifestPath = Join-Path $root 'dist\latest.json'
[IO.File]::WriteAllText($manifestPath, $manifest + "`r`n", (New-Object System.Text.UTF8Encoding($false)))

Write-Host ''
Write-Host "[artifact] dist\phoenix-stereo.exe  $($exeItem.Length) bytes  sha256=$sha"
Write-Host "[manifest] dist\latest.json  version=$ver"
Write-Host ''

if ($NoPublish) {
    Write-Host '[done] -NoPublish: files are ready in dist\. Upload them manually to a GitHub release:'
    Write-Host "        tag: $tag"
    Write-Host '        assets: phoenix-stereo.exe, latest.json'
    exit 0
}

# ---------------------------------------------------------------------------
# 4) publish to GitHub Releases (REST API, no gh CLI required)
# ---------------------------------------------------------------------------
$token = $env:GITHUB_TOKEN
if (-not $token) {
    $sec = Read-Host "GitHub token with 'Contents: Read and write' on $Repo (input hidden)" -AsSecureString
    $b = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec)
    try { $token = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($b) }
    finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($b) }
}
$token = ($token -replace '\s', '')
if (-not $token) { Fail 'no GitHub token supplied (set $env:GITHUB_TOKEN or type it at the prompt)' }

$headers = @{
    Authorization          = "Bearer $token"
    Accept                 = 'application/vnd.github+json'
    'X-GitHub-Api-Version' = '2022-11-28'
    'User-Agent'           = 'phoenix-stereo-release'
}

function Invoke-Api {
    param([string]$Method, [string]$Url, $Body = $null)
    $p = @{ Method = $Method; Uri = $Url; Headers = $headers; TimeoutSec = 60 }
    if ($null -ne $Body) {
        $json = $Body | ConvertTo-Json -Depth 6
        $p.Body = [Text.Encoding]::UTF8.GetBytes($json)
        $p.ContentType = 'application/json; charset=utf-8'
    }
    return Invoke-RestMethod @p
}

function Get-ReleaseByTag([string]$t) {
    try {
        return Invoke-Api -Method Get -Url "$ApiBase/repos/$Repo/releases/tags/$t"
    } catch {
        $code = 0
        try { $code = [int]$_.Exception.Response.StatusCode } catch { }
        if ($code -eq 404) { return $null }
        $detail = ''
        try { $detail = $_.ErrorDetails.Message } catch { }
        Fail "GitHub API error ($code) while checking release $t : $($_.Exception.Message) $detail"
    }
}

$rel = Get-ReleaseByTag $tag
$bodyText = if ($Notes) { $Notes } else { "Phoenix Stereo $ver" }

if ($rel) {
    Write-Host "[publish] release $tag already exists (#$($rel.id)) - updating it"
    $rel = Invoke-Api -Method Patch -Url "$ApiBase/repos/$Repo/releases/$($rel.id)" -Body @{
        name        = "Phoenix Stereo $ver"
        body        = $bodyText
        make_latest = 'true'
    }
} else {
    Write-Host "[publish] creating release $tag ..."
    $rel = Invoke-Api -Method Post -Url "$ApiBase/repos/$Repo/releases" -Body @{
        tag_name   = $tag
        name       = "Phoenix Stereo $ver"
        body       = $bodyText
        draft      = $false
        prerelease = $false
        make_latest = 'true'
    }
}

# Replace assets that are already attached to this release.
foreach ($a in @($rel.assets)) {
    if ($a.name -eq 'phoenix-stereo.exe' -or $a.name -eq 'latest.json') {
        Write-Host "[publish] removing old asset $($a.name)"
        Invoke-Api -Method Delete -Url "$ApiBase/repos/$Repo/releases/assets/$($a.id)" | Out-Null
    }
}

function Send-Asset([string]$name, [string]$path) {
    $url = "$UploadBase/repos/$Repo/releases/$($rel.id)/assets?name=$name"
    Write-Host "[publish] uploading $name ..."
    $up = @{
        Method      = 'Post'
        Uri         = $url
        Headers     = $headers
        ContentType = 'application/octet-stream'
        InFile      = $path
        TimeoutSec  = 300
    }
    $r = Invoke-RestMethod @up
    Write-Host "[publish] uploaded $name ($($r.size) bytes)"
}

try {
    # exe first, manifest last, so the manifest never points at a missing file
    Send-Asset 'phoenix-stereo.exe' $exePath
    Send-Asset 'latest.json' $manifestPath
} catch {
    $code = 0
    try { $code = [int]$_.Exception.Response.StatusCode } catch { }
    $detail = ''
    try { $detail = $_.ErrorDetails.Message } catch { }
    Fail "asset upload failed ($code): $($_.Exception.Message) $detail"
}

Write-Host ''
Write-Host "[done] released Phoenix Stereo $ver"
Write-Host "       $($rel.html_url)"
Write-Host '       installed copies will offer this update on their next start.'
