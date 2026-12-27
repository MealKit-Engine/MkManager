# Brings the AUR package (packaging/aur/mealkit-manager-bin: PKGBUILD and .SRCINFO) to the Manager version of the release index.
#   pwsh -File scripts/update_aur.ps1            write both files (PKGBUILD's pkgver, source and checksum; .SRCINFO from the PKGBUILD)
#   pwsh -File scripts/update_aur.ps1 -Check     only compare: exit code 1 when a newer Manager is published or .SRCINFO doesn't match
# The index lists a version once its files are uploaded, so run it after a release. Then commit, and push the folder to the AUR.
param(
    [string]$Index = "https://raw.githubusercontent.com/MealKit-Engine/MealKit-Releases/main/index.json",
    [switch]$Check
)
$ErrorActionPreference = "Stop"
$folder = Join-Path (Split-Path $PSScriptRoot -Parent) "packaging/aur/mealkit-manager-bin"
$pkgbuildFile = Join-Path $folder "PKGBUILD"
$srcinfoFile = Join-Path $folder ".SRCINFO"

$text = if (Test-Path $Index) { [IO.File]::ReadAllText((Resolve-Path $Index)) } else { (Invoke-WebRequest $Index -UseBasicParsing).Content }
$entry = ($text | ConvertFrom-Json).manager | Where-Object { $_.platform -eq "linux-x64" } | Sort-Object { [version]$_.version } | Select-Object -Last 1
if (-not $entry) { throw "The release index has no Manager for linux-x64" }
# These go into a script that pacman runs
if ($entry.version -notmatch '^\d+\.\d+\.\d+$' -or $entry.sha256 -notmatch '^[0-9a-f]{64}$' -or
    $entry.url -notmatch '^https://github\.com/MealKit-Engine/MealKit-Releases/releases/download/v[\d.]+/mkmanager-[\d.]+-linux-x64\.zip$') {
    throw "Unexpected entry in the release index: $($entry | ConvertTo-Json -Compress)"
}

$old = [IO.File]::ReadAllText($pkgbuildFile).Replace("`r`n", "`n")
$release = [regex]::Match($entry.url, 'download/(v[\d.]+)/').Groups[1].Value
$new = $old -replace '(?m)^pkgver=.*$', "pkgver=$($entry.version)" -replace '(?m)^_release=.*$', "_release=$release" -replace "(?m)^sha256sums=.*$", "sha256sums=('$($entry.sha256)')"
if ($new -ne $old) { $new = $new -replace '(?m)^pkgrel=.*$', "pkgrel=1" } # a change of the package alone raises pkgrel by hand

# .SRCINFO (makepkg --printsrcinfo): the PKGBUILD's values, in its order
function Value([string]$name) {
    $m = [regex]::Match($new, "(?ms)^$name=(\((?<list>.*?)\)$|(?<one>[^\n]*))")
    if (-not $m.Success) { throw "PKGBUILD has no $name" }
    if ($m.Groups["list"].Success) { $values = [regex]::Matches($m.Groups["list"].Value, "'([^']*)'|""([^""]*)""") | ForEach-Object { $_.Groups[1].Value + $_.Groups[2].Value } }
    else { $values = @($m.Groups["one"].Value.Trim("'")) }
    foreach ($v in $values) {
        [regex]::Replace($v, '\$\{?(\w+)\}?', { param($name) Value $name.Groups[1].Value })
    }
}
$lines = @("pkgbase = $(Value 'pkgname')")
foreach ($name in "pkgdesc", "pkgver", "pkgrel", "url", "arch", "license", "depends", "optdepends", "provides", "conflicts", "noextract", "options", "source", "sha256sums") {
    foreach ($v in Value $name) { $lines += "`t$name = $v" }
}
$srcinfo = ($lines -join "`n") + "`n`npkgname = $(Value 'pkgname')`n"
$oldSrcinfo = [IO.File]::ReadAllText($srcinfoFile).Replace("`r`n", "`n")

if ($Check) {
    if ($new -ne $old) { Write-Host "The AUR package isn't at Manager $($entry.version): run scripts/update_aur.ps1"; exit 1 }
    if ($srcinfo -ne $oldSrcinfo) { Write-Host ".SRCINFO doesn't match the PKGBUILD: run scripts/update_aur.ps1"; exit 1 }
    Write-Host "The AUR package is at Manager $($entry.version)"
    exit 0
}
[IO.File]::WriteAllText($pkgbuildFile, $new)
[IO.File]::WriteAllText($srcinfoFile, $srcinfo)
Write-Host "PKGBUILD and .SRCINFO: Manager $($entry.version)"
