# MkManager's installer for engines from the suite release index (engine ROADMAP R2, docs/DECISIONS.md "How the Manager installs").
# Lives beside MkManager.exe (MkManager on Linux) (cmake --install). Runs without the engine: there may be none installed yet.
#   install.ps1 list   -Index <url|path>                                   → one line per engine: engine<TAB>version<TAB>size<TAB>url<TAB>sha256
#   install.ps1 engine -Index <url|path> -Version <x.y.z> -Root <engines>  → downloads, checks the SHA-256, extracts to <Root>\<version>,
#                                                                            last line: installed<TAB><folder>
#                                                                            also tool<TAB>name<TAB>version<TAB>size<TAB>url<TAB>sha256<TAB>protocol<TAB>engines,
#                                                                            manager<TAB>version<TAB>size<TAB>url<TAB>sha256
#                                                                            Every line ends with <notes address> and <channel> ("" or "preview")
#   install.ps1 removeengine -Version <x.y.z> -Root <engines>              → deletes <Root>\<version>, only an engine this script installed
#                                                                            (it has INSTALLED); refused while its editor runs
#   install.ps1 verifyengine -Version <v> -Root <enginesDir>                compares the engine's files with the list made when it was installed (exit 2: damaged)
#   install.ps1 repairengine -Index <url|path> -Version <v> -Root <dir>     downloads its package again and puts back what is missing or changed
#   install.ps1 notes -From <url|path> -Out <file.md>                      → downloads the release notes an index entry names
#   install.ps1 removetool -Name <tool> -Root <tools>                      → deletes <Root>\<tool> (refused while it runs) and, on Linux, its
#                                                                            .desktop entry; projects are untouched
#   install.ps1 toolback -Name <tool> -Root <tools>                        → swaps <Root>\<tool> with the version it had before
#                                                                            (<Root>\.previous\<tool>, kept by "tool"), last line: installed<TAB><folder>
#   install.ps1 archive -From <project> -Out <file.zip>                    → packs a project without what is built from it (build, export,
#                                                                            .upgrade_backup), last line: archived<TAB><file>
#   install.ps1 tool -Index <url|path> -Name <tool> -Root <tools>         → installs or updates <Root>\<tool> (refused while it or the editor runs;
#                                                                            Linux: a .desktop entry for app search and the dock icon),
#                                                                            last line: installed<TAB><folder>
#   install.ps1 language -Index <url|path> -Name <code> -Root <languages>  → installs or updates <Root>\<code>.txt (an editor language pack, checked against the index's SHA-256),
#                                                                            last line: installed<TAB><file>
#   install.ps1 removelanguage -Name <code> -Root <languages>              → deletes <Root>\<code>.txt
#   install.ps1 self -From <folder> -To <folder>                           → copies the Manager (exe, this script) from a downloaded package
#                                                                            into To (%LOCALAPPDATA%\MealKit\manager) and makes the shortcuts
#   install.ps1 shortcuts -To <folder>                                     → Start menu shortcut to <To>\MkManager.exe, the desktop one
#                                                                            only on the first install (deleting it keeps it deleted)
#                                                                            (only the Manager gets shortcuts: engine docs/DECISIONS.md "How the Manager installs")
#                                                                            and registers it in Windows "Installed apps" (uninstall entry)
#   install.ps1 check                                                      → compiler<TAB>ok|missing<TAB><Visual Studio folder>
#                                                                            git<TAB>ok|missing<TAB><git>
#                                                                            lfs<TAB>ok|missing<TAB><version> (git-lfs: big game files)
#                                                                            github<TAB>ok|none<TAB><the GitHub account name git signs in with>
#                                                                            dxc<TAB>ok|missing<TAB><dxc.exe>
#                                                                            Linux also: packages<TAB>ok|none<TAB><command that installs the compiler and git>,
#                                                                            web|android|windows<TAB>ok|missing<TAB><what is missing for that export>
#   install.ps1 setup -Name git|compiler                                  → winget install of Git for Windows / Visual Studio Build Tools with C++ (Windows asks permission);
#                                                                            Linux: the packages of both with this system's package manager, asked for
#                                                                            through pkexec; last line: installed<TAB><name>
#   install.ps1 setup -Name web|android                                   → Linux: Emscripten / the Android SDK parts and a JDK into <user folder>/tools,
#                                                                            where the engine's build.ps1 looks. android needs -AcceptLicense
#   install.ps1 login [-Out <file>]                                        → sign in to GitHub for git: Git Credential Manager (Git for Windows) opens the browser,
#                                                                            else the GitHub CLI; the credential stays in git's own helper
#   install.ps1 avatar -Name <account> -Out <file.png>                    → downloads the account's public GitHub picture (github.com/<account>.png, 120 px)
#   install.ps1 logout                                                     → sign out of GitHub: the GitHub CLI's login and Git Credential Manager's account (the other tools' logins stay)
#   install.ps1 update -Index <url|path> -To <folder>                      → the index's "manager" entry: download, SHA-256, replace the files in To
#                                                                            (the running exe is renamed to MkManager.old.exe), last line: updated<TAB><version>
#   install.ps1 stage -Index <url|path> -To <folder>                       → the first half of update: gets the new Manager ready in <To>\.update, replaces nothing.
#                                                                            Last line: staged<TAB><version>. Exit code 4: that version doesn't run on this PC
#   install.ps1 apply -To <folder> [-CallerPid <pid>]                      → the second half: replaces the files in To with what stage left. With -CallerPid only
#                                                                            when no other Manager than that process runs (exit code 3: one does), last line as update's
#   install.ps1 uninstall -To <folder> [-WaitPid <pid>]                    → waits for that process to quit, removes the shortcuts, the uninstall entry
#                                                                            and To. Engines, tools and the user lists stay.
# Packages (engine, tool, language, update) are downloaded to <Root or To>\.downloads\<sha256>.part, which stays there when a download is cut off or
# stopped: the same command goes on from there. As a job of the Manager (MkKit mkkit/Jobs.h: MKKIT_JOB is set) the script prints
# "MKJOB progress <done> <total> -1 <what>" lines, ends at the next safe point once the file MKKIT_JOB names exists, and says "MKJOB commit"
# before it swaps folders, which is never cut short.
# MEALKIT_SHORTCUT_DIR puts both shortcuts in that folder instead, MEALKIT_UNINSTALL_KEY renames the uninstall entry (tests).
# Releases of the preview channel are in the index's "preview" part, which an older Manager doesn't read. list names them with their channel; tool and
# update take one only with -Preview, engine takes any version by its number (a project may be made with one).
# A signed index has a "signature" line over the rest of the file. The published index must have one as soon as $indexKeys below has a key.
# The index is engine tools\release_index.ps1's format 1. url may be https, file:/// or a plain path (local tests); http only on this PC.
param(
    [Parameter(Mandatory = $true, Position = 0)][ValidateSet("list", "engine", "removeengine", "verifyengine", "repairengine", "notes", "tool", "toolback", "archive", "pack", "removetool", "language", "removelanguage", "self", "shortcuts", "check", "setup", "login", "logout", "avatar", "update", "stage", "apply", "uninstall")][string]$Command,
    [string]$Name = "",
    [string]$Index = "",
    [string]$Version = "",
    [string]$Root = "",
    [string]$From = "",
    [string]$To = "",
    [int]$WaitPid = 0,
    [int]$CallerPid = 0, # apply: the Manager that asks, which may run
    [string]$Out = "", # login: a file that gets the one-time code the browser page asks for, as soon as there is one
    [switch]$Preview,
    [switch]$AcceptLicense
)
# Public keys the published release index is signed with: "<modulus>:<exponent>" in base64, printed by engine tools\release_index.ps1 -NewKey.
# Keep both public keys during key rotation.
$indexKeys = @('mjOaJTEv5FuAEiw6Dg8ib1O/flKAeUbFeiXsKNIOYktIQwydijBMcbsNHaduofVNWLDpyYenaEzf6xfXBvMWcx42q6cd/6xhOj2uBFALyDeu+tdzscmMvaJjw1YKGbgfuFpuPHzKDedZoZ8YnqTcVCwV2w0oxg78yS0erLs5b9KWN+duhJga5rxhQ5K75G55eBvKO6iDAdA1Y2AaSkneZl0cz4Cexfr2czNmiWQXD9ZspPlicXYOwRKq6SRkObvl15hFV9YATMnS9hdtOB/8w/aUnigyS4SUmkFcuG1ChH6cvwi90TT+qyFoDqjidZHAZnV76dJLdits+n3VGOX7Yna3OijKsHfdJyxUbnHGkgRBKMR5ke6SoXZME5yWkl68FBlrwb4LXoiJb4ofuBbEi+xo/vfCKrEU2ZnnEGrxGby0a/ZC+g+6ubSzCNfZXDpw+IYA+hEAh14XbJ9nDQA+1k1888TPeDyfIfF2aQiwMAbYE6leF6c5cNRXlQa5ZlBd:AQAB')
$publishedIndex = "https://raw.githubusercontent.com/MealKit-Engine/MealKit-Releases/main/index.json"
if ($env:MEALKIT_INDEX_TEST_KEY) { $indexKeys = @($env:MEALKIT_INDEX_TEST_KEY); $publishedIndex = $Index } # tests: this key, for whatever index is read
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue" # Invoke-WebRequest's progress bar makes 5.1 downloads very slow
if (-not $IsLinux) { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 }
# Settings > Support "Proxy": the Manager passes it in HTTPS_PROXY. PowerShell 7, git and curl read it; Windows PowerShell 5.1 has to be told
if ($PSVersionTable.PSVersion.Major -lt 6 -and ($env:HTTPS_PROXY -or $env:HTTP_PROXY)) {
    try {
        $address = if ($env:HTTPS_PROXY) { $env:HTTPS_PROXY } else { $env:HTTP_PROXY }
        if ($address -notmatch '://') { $address = "http://$address" }
        $uri = [Uri]$address
        $web = New-Object Net.WebProxy(("{0}://{1}:{2}" -f $uri.Scheme, $uri.Host, $uri.Port), $true)
        if ($uri.UserInfo) {
            $login = $uri.UserInfo.Split(":", 2)
            $web.Credentials = New-Object Net.NetworkCredential([Uri]::UnescapeDataString($login[0]), [Uri]::UnescapeDataString([string]$login[1]))
        }
        [Net.WebRequest]::DefaultWebProxy = $web
    } catch { Write-Host "[MealKit] The proxy address could not be used." }
}
# This OS: the release index tags every engine and tool entry with a "platform" (missing = windows-x64); only this OS's entries are used
$onLinux = [bool]$IsLinux
$platform = if ($onLinux) { "linux-x64" } else { "windows-x64" }
$sep = [string][IO.Path]::DirectorySeparatorChar
$exeName = if ($onLinux) { "MkManager" } else { "MkManager.exe" }
$oldName = if ($onLinux) { "MkManager.old" } else { "MkManager.old.exe" }
$packageFiles = @($exeName, "FluentSystemIcons-Regular.ttf", "Pretendard-Regular.ttf", "Pretendard-SemiBold.ttf", "Pretendard-OFL.txt", "install.ps1", "LICENSE", "THIRD_PARTY_NOTICES.txt") # what a Manager package holds besides SETUP
if ($onLinux) { $packageFiles += "MkManager.png" } # the .desktop entry's icon (Windows takes it from the exe)
# Copies a Manager package's files over an installed one: the names above and the language files (strings/, strings/mkkit/)
function Copy-ManagerFiles([string]$source, [string]$target, [switch]$WithoutExe) {
    $names = @($packageFiles | Where-Object { -not $WithoutExe -or $_ -ne $exeName })
    $strings = Join-Path $source "strings"
    if (Test-Path $strings) {
        $base = (Get-Item -LiteralPath $source).FullName.TrimEnd("\", "/").Length + 1
        $names += @(Get-ChildItem -LiteralPath $strings -Recurse -File -Filter *.txt | ForEach-Object { $_.FullName.Substring($base) })
    }
    foreach ($name in $names) {
        $file = Join-Path $source $name
        if (-not (Test-Path -LiteralPath $file)) { continue }
        $destination = Join-Path $target $name
        New-Item -ItemType Directory -Force (Split-Path $destination -Parent) | Out-Null
        try { Copy-Item -LiteralPath $file -Destination $destination -Force } catch { throw "$name`: $($_.Exception.Message)" }
    }
}
function PlatformOf($e) { if ($e.platform) { return [string]$e.platform } return "windows-x64" }

function Fail([string]$message) { Write-Host "[MealKit] $message"; exit 1 }
function Local-Path([string]$location) {
    if ($location -match '^file:///(.+)$') { $path = [Uri]::UnescapeDataString($Matches[1]); return $(if ($onLinux) { "/" + $path } else { $path.Replace("/", "\") }) } # file:///C:/x.zip or file:///tmp/x.zip
    if ($location -match '^https?://') { return $null }
    return $location
}
function Fetch([string]$location, [string]$destination) {
    $local = Local-Path $location
    if ($local) { Copy-Item -LiteralPath $local -Destination $destination -Force }
    # Plain http can be changed on the way, and the index is what the SHA-256 of every download comes from. This PC (a test server) is fine
    elseif ($location -match '^http://' -and -not ([Uri]$location).IsLoopback) { throw "$location is not https" }
    else { Invoke-WebRequest -Uri $location -OutFile $destination -UseBasicParsing }
}

# --- As a job of the Manager
$script:lastReport = [DateTime]::MinValue
function Report([long]$done, [long]$total, [string]$what) {
    if (-not $env:MKKIT_JOB) { return }
    $now = [DateTime]::UtcNow
    if ($done -lt $total -and ($now - $script:lastReport).TotalMilliseconds -lt 150) { return }
    $script:lastReport = $now
    [Console]::Out.WriteLine("MKJOB progress $done $total -1 $what")
    [Console]::Out.Flush()
}
function Stop-If-Asked { if ($env:MKKIT_JOB -and (Test-Path -LiteralPath $env:MKKIT_JOB)) { Fail "Stopped." } }
# What follows is a few renames that must not be cut in half
function Commit { Stop-If-Asked; if ($env:MKKIT_JOB) { [Console]::Out.WriteLine("MKJOB commit"); [Console]::Out.Flush() } }

# Copies a stream in pieces and stops between two of them. A server that goes quiet for a minute counts as a lost connection
function Copy-Stream($from, $to, [long]$done, [long]$total, [string]$what) {
    $buffer = New-Object byte[] 262144
    while ($true) {
        $read = $from.ReadAsync($buffer, 0, $buffer.Length)
        $quiet = [Diagnostics.Stopwatch]::StartNew()
        while (-not $read.Wait(200)) {
            Stop-If-Asked
            if ($quiet.Elapsed.TotalSeconds -gt 60) { throw "the server stopped sending" }
        }
        if ($read.Result -le 0) { break }
        $to.Write($buffer, 0, $read.Result)
        $done += $read.Result
        Report $done $total $what
        Stop-If-Asked
    }
    return $done
}
# Adds what is missing of $location to the file $part, which holds its first bytes (or isn't there yet)
function Continue-Download([string]$location, [string]$part, [long]$size) {
    $have = if (Test-Path -LiteralPath $part) { (Get-Item -LiteralPath $part).Length } else { 0 }
    if ($size -gt 0 -and $have -eq $size) { return }
    if ($size -gt 0 -and $have -gt $size) { Remove-Item -LiteralPath $part -Force; $have = 0 }
    $local = Local-Path $location
    if ($local) {
        $source = [IO.File]::OpenRead((Resolve-Path -LiteralPath $local).ProviderPath)
        try {
            if ($have -gt $source.Length) { $have = 0 }
            [void]$source.Seek($have, [IO.SeekOrigin]::Begin)
            $file = [IO.File]::Open($part, $(if ($have) { [IO.FileMode]::Append } else { [IO.FileMode]::Create }))
            try { [void](Copy-Stream $source $file $have $source.Length "Downloading") } finally { $file.Dispose() }
        } finally { $source.Dispose() }
        return
    }
    if ($location -match '^http://' -and -not ([Uri]$location).IsLoopback) { throw "$location is not https" }
    Add-Type -AssemblyName System.Net.Http
    $client = New-Object Net.Http.HttpClient
    $client.Timeout = [Threading.Timeout]::InfiniteTimeSpan # Copy-Stream watches for silence
    $client.DefaultRequestHeaders.UserAgent.ParseAdd("MkManager")
    $response = $null
    try {
        $request = New-Object Net.Http.HttpRequestMessage([Net.Http.HttpMethod]::Get, $location)
        if ($have) { $request.Headers.Range = New-Object Net.Http.Headers.RangeHeaderValue($have, $null) }
        $sending = $client.SendAsync($request, [Net.Http.HttpCompletionOption]::ResponseHeadersRead)
        $quiet = [Diagnostics.Stopwatch]::StartNew()
        while (-not $sending.IsCompleted) {
            Stop-If-Asked
            if ($quiet.Elapsed.TotalSeconds -gt 60) { throw "the server doesn't answer" }
            Start-Sleep -Milliseconds 50
        }
        if ($sending.IsFaulted) { throw $sending.Exception.GetBaseException().Message }
        $response = $sending.Result
        $code = [int]$response.StatusCode
        if ($have -and $code -eq 416) { # nothing after what is here: not the file it was
            Remove-Item -LiteralPath $part -Force
            throw "the server has less of the file than this PC. Try again"
        }
        if ($code -ne 200 -and $code -ne 206) { throw "the server answered $code ($($response.ReasonPhrase))" }
        if ($code -eq 200) { $have = 0 } # the whole file again: this server can't start in the middle
        $length = $response.Content.Headers.ContentLength
        $total = if ($length) { $have + $length } else { $size }
        $body = $response.Content.ReadAsStreamAsync().Result
        $file = [IO.File]::Open($part, $(if ($have) { [IO.FileMode]::Append } else { [IO.FileMode]::Create }))
        try { $got = Copy-Stream $body $file $have $total "Downloading" } finally { $file.Dispose() }
        if ($got -lt $total) { throw "the connection was lost" }
    } finally {
        if ($response) { $response.Dispose() }
        $client.Dispose()
    }
}
# Not Get-FileHash: Windows PowerShell started from PowerShell 7 (or from a program that was) takes 7's module folder and has no such command
function Get-Sha256([string]$file) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = [IO.File]::OpenRead($file)
    try { return ([BitConverter]::ToString($sha.ComputeHash($stream)) -replace "-", "").ToLower() } finally { $stream.Dispose(); $sha.Dispose() }
}

# Whether the text of an index is signed with one of $indexKeys. The signature is a line of its own, over the file without that line
function Test-Index-Signature([string]$file) {
    $bytes = [IO.File]::ReadAllBytes($file)
    $latin = [Text.Encoding]::GetEncoding(28591) # one character per byte
    $text = $latin.GetString($bytes)
    $line = [regex]::Match($text, '(?m)^  "signature": "([A-Za-z0-9+/=]+)",\r?\n')
    if (-not $line.Success) { return $false }
    $signed = $latin.GetBytes($text.Remove($line.Index, $line.Length))
    try { $signature = [Convert]::FromBase64String($line.Groups[1].Value) } catch { return $false }
    foreach ($key in $indexKeys) {
        $parts = $key -split ":"
        $numbers = New-Object Security.Cryptography.RSAParameters
        $numbers.Modulus = [Convert]::FromBase64String($parts[0])
        $numbers.Exponent = [Convert]::FromBase64String($parts[1])
        $rsa = if ($onLinux) { [Security.Cryptography.RSA]::Create() } else { New-Object Security.Cryptography.RSACng }
        try {
            $rsa.ImportParameters($numbers)
            if ($rsa.VerifyData($signed, $signature, [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)) { return $true }
        } finally { $rsa.Dispose() }
    }
    return $false
}

# Downloads an entry of the index ($folder: where installs of its kind go) and checks its SHA-256. Returns the file; Remove-Package deletes it
# once it is installed
function Get-Package($entry, [string]$folder) {
    if ([string]$entry.sha256 -notmatch '^[0-9A-Fa-f]{64}$') { Fail "The release index has no SHA-256 for $($entry.url). Nothing was installed." }
    $downloads = Join-Path $folder ".downloads"
    New-Item -ItemType Directory -Force $downloads | Out-Null
    # Leftovers of downloads nobody went on with
    Get-ChildItem -LiteralPath $downloads -Filter "*.part" -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -lt (Get-Date).AddDays(-14) } |
        Remove-Item -Force -ErrorAction SilentlyContinue
    $part = Join-Path $downloads ($entry.sha256.ToLower() + ".part")
    $resumed = Test-Path -LiteralPath $part
    while ($true) {
        try { Continue-Download $entry.url $part ([long]$entry.size) }
        catch { Fail "Download failed: $($_.Exception.Message)" }
        Stop-If-Asked
        $hash = Get-Sha256 $part
        if ($hash -eq $entry.sha256.ToLower()) { return $part }
        Remove-Item -LiteralPath $part -Force
        if (-not $resumed) { Fail "The download doesn't match the release index (SHA-256 $hash). Nothing was installed." }
        $resumed = $false # what was here from before may have been the bad part: once more from the start
    }
}
function Remove-Package([string]$part) {
    Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue
    $downloads = Split-Path $part -Parent
    if (-not (Get-ChildItem -LiteralPath $downloads -Force -ErrorAction SilentlyContinue)) { Remove-Item -LiteralPath $downloads -Force -ErrorAction SilentlyContinue }
}
# Room for the download and what it unpacks to (about four times the package): better said now than half way through
function Need-Space([string]$folder, [long]$bytes) {
    $free = if ($env:MEALKIT_TEST_FREE_BYTES) { [long]$env:MEALKIT_TEST_FREE_BYTES } else {
        New-Item -ItemType Directory -Force $folder | Out-Null
        ([IO.DriveInfo]::new([IO.Path]::GetFullPath($folder))).AvailableFreeSpace
    }
    if ($free -lt $bytes) {
        Fail ("Not enough disk space in {0}: this needs about {1} MB and {2} MB are free." -f $folder, [math]::Ceiling($bytes / 1MB), [math]::Floor($free / 1MB))
    }
}

# What an engine package put in its folder, for verifyengine: "sha256<TAB>size<TAB>path" lines in .mkfiles. Builds made later aren't in it
function Write-Manifest([string]$folder) {
    $base = [IO.Path]::GetFullPath($folder).TrimEnd($sep) + $sep
    $files = @(Get-ChildItem -LiteralPath $folder -Recurse -File -Force | Where-Object { $_.Name -ne ".mkfiles" })
    $lines = New-Object System.Collections.Generic.List[string]
    $done = 0
    foreach ($f in $files) {
        Stop-If-Asked
        $lines.Add((Get-Sha256 $f.FullName) + "`t" + $f.Length + "`t" + $f.FullName.Substring($base.Length).Replace("\", "/"))
        $done++
        Report $done $files.Count "Checking files"
    }
    [IO.File]::WriteAllLines((Join-Path $folder ".mkfiles"), $lines, (New-Object Text.UTF8Encoding $false))
}

# Extracts a package to a new folder. Stopped halfway, the folder is deleted again (the download stays)
function Expand-Package([string]$zip, [string]$folder) {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $folder) { Remove-Item -LiteralPath $folder -Recurse -Force }
    New-Item -ItemType Directory -Force $folder | Out-Null
    $root = [IO.Path]::GetFullPath($folder).TrimEnd($sep) + $sep
    $archive = [IO.Compression.ZipFile]::OpenRead($zip)
    $whole = $false
    try {
        [long]$total = 0; [long]$done = 0
        foreach ($e in $archive.Entries) { $total += $e.Length }
        foreach ($e in $archive.Entries) {
            Stop-If-Asked
            $path = [IO.Path]::GetFullPath((Join-Path $folder $e.FullName))
            if (-not $path.StartsWith($root, [StringComparison]::Ordinal)) { Fail "The package has a file outside its folder: $($e.FullName)" }
            if ($e.FullName -match '[/\\]$') { [void][IO.Directory]::CreateDirectory($path); continue }
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $path, $true) # Linux: with the file's rights
            $done += $e.Length
            Report $done $total "Unpacking"
        }
        $whole = $true
    } finally {
        $archive.Dispose()
        if (-not $whole) { Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

# A name or version becomes a folder under -Root, and removing or updating deletes that folder: nothing that leads out of it
function Check-Folder-Name([string]$name) {
    if ($name -notmatch '^[A-Za-z0-9][A-Za-z0-9._+-]*$' -or $name -match '\.\.' -or $name.EndsWith(".")) { Fail "'$name' can't be a folder name." }
}

# Linux: the application menu entry (~/.local/share/applications/mealkit-mkmanager.desktop, Icon= MkManager.png beside the exe); no desktop shortcut, no uninstall registry
function Applications-Folder {
    if ($env:MEALKIT_SHORTCUT_DIR) { return $env:MEALKIT_SHORTCUT_DIR }
    $data = if ($env:XDG_DATA_HOME) { $env:XDG_DATA_HOME } else { Join-Path $HOME ".local/share" }
    return Join-Path $data "applications"
}
function Refresh-Desktop-Database {
    if (-not $onLinux) { return }
    if (Get-Command update-desktop-database -ErrorAction SilentlyContinue) {
        try { & update-desktop-database (Applications-Folder) 2>$null } catch {}
    }
}
function Make-Shortcut([string]$folder, [string]$exe) {
    if ($onLinux) {
        New-Item -ItemType Directory -Force $folder | Out-Null
        $link = Join-Path $folder "mealkit-mkmanager.desktop"
        $text = "[Desktop Entry]`nType=Application`nName=MkManager`nComment=Install MealKit Engine versions and tools, open projects`nExec=`"$exe`"`nPath=$(Split-Path $exe -Parent)`nIcon=$(Join-Path (Split-Path $exe -Parent) "MkManager.png")`nTerminal=false`nCategories=Development;`nStartupNotify=true`nStartupWMClass=MkManager`n" # StartupWMClass: SDL uses the exe name as the Wayland app_id and X11 class; GNOME matches it for the dock icon
        [IO.File]::WriteAllText($link, $text, (New-Object Text.UTF8Encoding $false))
        Refresh-Desktop-Database
        Write-Output "shortcut`t$link"
        return
    }
    New-Item -ItemType Directory -Force $folder | Out-Null
    $link = Join-Path $folder "MkManager.lnk"
    $shell = New-Object -ComObject WScript.Shell
    $shortcut = $shell.CreateShortcut($link)
    $shortcut.TargetPath = $exe
    $shortcut.WorkingDirectory = Split-Path $exe -Parent
    $shortcut.IconLocation = "$exe,0"
    $shortcut.Description = "MkManager"
    $shortcut.Save()
    Write-Output "shortcut`t$link"
}
# Linux: a .desktop entry per installed tool so Super search, the dock, and the window switcher find the tool and show its icon.
# StartupWMClass is the exe name, which SDL uses as the X11 class and Wayland app_id, and Icon= the <tool>.png installed beside it.
function Tool-Entry-Path([string]$name) { return Join-Path (Applications-Folder) ("mealkit-" + $name.ToLower() + ".desktop") }
function Write-Tool-Entry([string]$name, [string]$folder) {
    if (-not $onLinux) { return }
    $manifest = Join-Path $folder "mealkit-tool.txt"
    $exe = $name; $summary = ""
    foreach ($line in [IO.File]::ReadAllLines($manifest)) {
        if ($line -match '^kind\s+(\S+)' -and $Matches[1] -ne "app") { return } # an MCP server has no window to start
        if ($line -match '^exe\s+(.+)$') { $exe = $Matches[1].Trim() }
        elseif ($line -match '^summary\s+(.+)$') { $summary = $Matches[1].Trim() }
    }
    $icon = Join-Path $folder "$name.png"
    $text = "[Desktop Entry]`nType=Application`nName=$name`n" + $(if ($summary) { "Comment=$summary`n" } else { "" }) +
            "Exec=`"$(Join-Path $folder $exe)`"`nPath=$folder`n" + $(if (Test-Path $icon) { "Icon=$icon`n" } else { "" }) +
            "Terminal=false`nCategories=Development;`nStartupNotify=true`nStartupWMClass=$exe`n"
    New-Item -ItemType Directory -Force (Applications-Folder) | Out-Null
    [IO.File]::WriteAllText((Tool-Entry-Path $name), $text, (New-Object Text.UTF8Encoding $false))
    Refresh-Desktop-Database
}
function Write-Editor-Entry([string]$folder) {
    if (-not $onLinux) { return }
    $exe = Join-Path $folder "build/linux/Editor/bin/MkEditor"
    $icon = Join-Path $folder "editor/res/MkEditor.png"
    if (-not (Test-Path $exe)) { throw "Editor executable is missing under $folder" }
    if (-not (Test-Path $icon)) { throw "Editor icon is missing under $folder" }
    $text = "[Desktop Entry]`nType=Application`nName=MkEditor`nComment=Edit and run MealKit Engine projects`nExec=`"$exe`"`nPath=$(Split-Path $exe -Parent)`nIcon=$icon`nTerminal=false`nCategories=Development;`nStartupNotify=true`nStartupWMClass=$(Split-Path $exe -Leaf)`n"
    New-Item -ItemType Directory -Force (Applications-Folder) | Out-Null
    [IO.File]::WriteAllText((Join-Path (Applications-Folder) "mealkit-mkeditor.desktop"), $text, (New-Object Text.UTF8Encoding $false))
    Refresh-Desktop-Database
}
function Remove-Tool-Entry([string]$name) {
    if (-not $onLinux) { return }
    $path = Tool-Entry-Path $name
    if (Test-Path $path) { Remove-Item -LiteralPath $path -Force; Refresh-Desktop-Database }
}
function Shortcut-Folders {
    if ($onLinux) { return @((Applications-Folder)) }
    if ($env:MEALKIT_SHORTCUT_DIR) { return @($env:MEALKIT_SHORTCUT_DIR) }
    return @([Environment]::GetFolderPath("Programs"), [Environment]::GetFolderPath("DesktopDirectory")) # Start menu (current user), desktop
}
# The desktop shortcut is made once per install: a later install/update refreshes only the Start menu one, so a desktop
# shortcut the user deleted stays deleted. The marker lives in To, so uninstalling (which removes To) starts over
function Desktop-Marker([string]$to) { return Join-Path $to "desktop_shortcut.txt" }
function Uninstall-Key {
    $name = if ($env:MEALKIT_UNINSTALL_KEY) { $env:MEALKIT_UNINSTALL_KEY } else { "MkManager" }
    return "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$name"
}
# Windows "Installed apps" entry for the current user; uninstalling there runs MkManager.exe --uninstall
function Register([string]$to) {
    if ($onLinux) { return }
    $exe = Join-Path $to $exeName
    $ver = ((& $exe --version | Out-String).Trim() -replace '^MkManager\s+', '')
    $key = Uninstall-Key
    New-Item -Path $key -Force | Out-Null
    $values = @{ DisplayName = "MkManager"; DisplayVersion = $ver; Publisher = "MealKit Engine"; DisplayIcon = "$exe,0";
                 InstallLocation = $to; UninstallString = "`"$exe`" --uninstall" }
    foreach ($k in $values.Keys) { New-ItemProperty -Path $key -Name $k -Value $values[$k] -PropertyType String -Force | Out-Null }
    foreach ($k in @("NoModify", "NoRepair")) { New-ItemProperty -Path $key -Name $k -Value 1 -PropertyType DWord -Force | Out-Null }
    Write-Output "registered`t$key"
}
function Make-Shortcuts([string]$to) {
    $exe = Join-Path $to $exeName
    if (-not (Test-Path $exe)) { Fail "$exe not found" }
    if ($env:MEALKIT_SHORTCUT_DIR) { Make-Shortcut $env:MEALKIT_SHORTCUT_DIR $exe }
    elseif ($onLinux) { Make-Shortcut (Applications-Folder) $exe }
    else {
        Make-Shortcut ([Environment]::GetFolderPath("Programs")) $exe
        $marker = Desktop-Marker $to
        if (-not (Test-Path $marker)) {
            $desktop = [Environment]::GetFolderPath("DesktopDirectory")
            if (-not (Test-Path (Join-Path $desktop "MkManager.lnk"))) { Make-Shortcut $desktop $exe }
            Set-Content -LiteralPath $marker -Value "The desktop shortcut was made once; install.ps1 doesn't make it again." -Encoding utf8
        }
    }
    Register $to
}

if ($Command -eq "uninstall") {
    if (-not $To) { Fail "uninstall needs -To" }
    if ($WaitPid) { Wait-Process -Id $WaitPid -Timeout 30 -ErrorAction SilentlyContinue }
    foreach ($folder in Shortcut-Folders) {
        $link = Join-Path $folder $(if ($onLinux) { "mealkit-mkmanager.desktop" } else { "MkManager.lnk" })
        if (Test-Path $link) { Remove-Item -Force $link; Write-Output "removed`t$link" }
    }
    Refresh-Desktop-Database
    $key = if ($onLinux) { "" } else { Uninstall-Key }
    if ($key -and (Test-Path $key)) { Remove-Item -Recurse -Force $key; Write-Output "removed`t$key" }
    # The folder holds this script: PowerShell has read it already, so it can go too
    if (Test-Path $To) { Remove-Item -Recurse -Force $To; Write-Output "removed`t$To" }
    exit 0
}

if ($Command -eq "removelanguage") {
    if (-not $Name -or -not $Root) { Fail "removelanguage needs -Name and -Root" }
    if ($Name -notmatch '^[A-Za-z][A-Za-z0-9_-]*$') { Fail "$Name is not a language code." }
    $file = Join-Path $Root "$Name.txt"
    if (-not (Test-Path $file)) { Fail "$file is not an installed language." }
    Remove-Item -Force $file
    Write-Output "removed`t$file"
    exit 0
}
# Programs that run from inside a folder
function Running-From([string]$folder) {
    return @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $p = $null; try { $p = $_.Path } catch {}
        $p -and $p.StartsWith($folder + $sep, [StringComparison]::OrdinalIgnoreCase) })
}
# The version a tool had before its last update, for [Go Back]: one per tool, in a folder the search for tools doesn't look into
function Previous-Folder([string]$name) { return Join-Path (Join-Path $Root ".previous") $name }
function Remove-Previous([string]$name) {
    $previous = Previous-Folder $name
    if (Test-Path -LiteralPath $previous) { Remove-Item -LiteralPath $previous -Recurse -Force -ErrorAction SilentlyContinue }
    $folder = Split-Path $previous -Parent
    if ((Test-Path -LiteralPath $folder) -and -not (Get-ChildItem -LiteralPath $folder -Force)) { Remove-Item -LiteralPath $folder -Force -ErrorAction SilentlyContinue }
}
function Tool-Version([string]$folder) {
    foreach ($line in @(Get-Content -LiteralPath (Join-Path $folder "mealkit-tool.txt") -Encoding UTF8 -ErrorAction SilentlyContinue)) {
        if ($line -match '^\s*version\s+(\S+)') { return $Matches[1] }
    }
    return ""
}
if ($Command -eq "toolback") {
    if (-not $Name -or -not $Root) { Fail "toolback needs -Name and -Root" }
    Check-Folder-Name $Name
    $target = Join-Path $Root $Name
    $previous = Previous-Folder $Name
    if (-not (Test-Path (Join-Path $previous "mealkit-tool.txt"))) { Fail "There is no earlier version of $Name on this PC." }
    if (Running-From $target) { Fail "Close $Name first: it is running." }
    $aside = Join-Path $Root ".old-$Name"
    if (Test-Path -LiteralPath $aside) { Remove-Item -LiteralPath $aside -Recurse -Force }
    Commit
    if (Test-Path -LiteralPath $target) { [IO.Directory]::Move($target, $aside) }
    try { [IO.Directory]::Move($previous, $target) }
    catch { if (Test-Path -LiteralPath $aside) { [IO.Directory]::Move($aside, $target) }; Fail "Could not go back: $($_.Exception.Message)" }
    if (Test-Path -LiteralPath $aside) { [IO.Directory]::Move($aside, $previous) }
    try { Write-Tool-Entry $Name $target } catch { Write-Host "[MealKit] No .desktop entry for ${Name}: $($_.Exception.Message)" }
    Write-Output "installed`t$target"
    exit 0
}
if ($Command -eq "removeengine") {
    if (-not $Version -or -not $Root) { Fail "removeengine needs -Version and -Root" }
    Check-Folder-Name $Version
    $target = Join-Path $Root $Version
    if (-not (Test-Path (Join-Path $target "INSTALLED"))) { Fail "$target is not an engine MkManager installed." }
    if (Running-From $target) { Fail "Close MkEditor first: it runs from this engine." }
    Commit
    # Out of the way in one step: an engine that is half deleted must not look like one
    $aside = Join-Path $Root ".removing-$Version"
    if (Test-Path -LiteralPath $aside) { Remove-Item -LiteralPath $aside -Recurse -Force }
    try { [IO.Directory]::Move($target, $aside) } catch { Fail "Could not remove ${target}: $($_.Exception.Message)" }
    if ($onLinux) {
        $entry = Join-Path (Applications-Folder) "mealkit-mkeditor.desktop"
        if ((Test-Path $entry) -and [IO.File]::ReadAllText($entry).Contains($target + $sep)) { Remove-Item -LiteralPath $entry -Force; Refresh-Desktop-Database }
    }
    Remove-Item -LiteralPath $aside -Recurse -Force -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $aside) { Write-Host "[MealKit] Some files of it could not be deleted: $aside" }
    Write-Output "removed`t$target"
    exit 0
}
if ($Command -eq "notes") {
    if (-not $From -or -not $Out) { Fail "notes needs -From and -Out" }
    New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
    $part = "$Out.part"
    try { Fetch $From $part } catch { Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue; Fail "Could not read the release notes: $($_.Exception.Message)" }
    Move-Item -LiteralPath $part -Destination $Out -Force
    Write-Output "notes`t$Out"
    exit 0
}
# archive: a project. pack: any folder as it is (the diagnostics file), over a file of that name
if ($Command -eq "archive" -or $Command -eq "pack") {
    $isProject = $Command -eq "archive"
    if (-not $From -or -not $Out) { Fail "$Command needs -From and -Out" }
    if ($isProject -and -not (Test-Path (Join-Path $From "mealkit.project"))) { Fail "$From has no mealkit.project" }
    if (Test-Path -LiteralPath $Out) {
        if ($isProject) { Fail "$Out already exists." }
        Remove-Item -LiteralPath $Out -Force
    }
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $base = (Get-Item -LiteralPath $From -Force).FullName.TrimEnd("\", "/")
    $top = Split-Path $base -Leaf
    # Links are left out: one that leads out of the project would pack another folder, one that leads up would never end
    $files = New-Object Collections.Generic.List[IO.FileInfo]
    $folders = New-Object Collections.Generic.Stack[IO.DirectoryInfo]
    $folders.Push((New-Object IO.DirectoryInfo $base))
    [long]$total = 0
    while ($folders.Count) {
        $folder = $folders.Pop()
        Stop-If-Asked
        foreach ($item in $folder.GetFileSystemInfos()) {
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { Write-Host "[MealKit] Left out (a link): $($item.FullName)"; continue }
            if ($item -is [IO.DirectoryInfo]) {
                if ($isProject -and $folder.FullName -eq $base -and $item.Name -in @("build", "export", ".upgrade_backup")) { continue }
                $folders.Push($item)
            } else { $files.Add($item); $total += $item.Length }
        }
    }
    New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
    $part = "$Out.part"
    $whole = $false
    try {
        if (Test-Path -LiteralPath $part) { Remove-Item -LiteralPath $part -Force }
        $archive = [IO.Compression.ZipFile]::Open($part, [IO.Compression.ZipArchiveMode]::Create)
        try {
            [long]$done = 0
            foreach ($file in $files) {
                Stop-If-Asked
                $entryName = "$top/" + $file.FullName.Substring($base.Length + 1).Replace("\", "/")
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, $entryName, [IO.Compression.CompressionLevel]::Optimal)
                $done += $file.Length
                Report $done $total "Packing"
            }
        } finally { $archive.Dispose() }
        [IO.File]::Move($part, $Out)
        $whole = $true
    } catch { Fail "Could not pack ${From}: $($_.Exception.Message)" }
    finally { if (-not $whole) { Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue } }
    Write-Output "archived`t$Out"
    exit 0
}
if ($Command -eq "removetool") {
    if (-not $Name -or -not $Root) { Fail "removetool needs -Name and -Root" }
    Check-Folder-Name $Name
    $target = Join-Path $Root $Name
    if (-not (Test-Path (Join-Path $target "mealkit-tool.txt"))) { Fail "$target is not an installed tool." }
    if (Running-From $target) { Fail ("Close {0} first: it is running." -f $Name) }
    try { Remove-Item -LiteralPath $target -Recurse -Force }
    catch { Fail "Could not remove ${target}: $($_.Exception.Message)" }
    Remove-Previous $Name
    Remove-Tool-Entry $Name
    Write-Output "removed`t$target"
    exit 0
}
# Who git is signed in to GitHub as (the name only, never the credential): GitHub CLI, else Git Credential Manager's account list
function Find-GitHubAccount {
    if (Get-Command gh -ErrorAction SilentlyContinue) {
        $text = (& gh auth status --hostname github.com 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0 -and $text -match 'account\s+(\S+)') { return $Matches[1] }
    }
    $gcm = Get-Command git-credential-manager -ErrorAction SilentlyContinue | Select-Object -First 1
    $path = if ($gcm) { $gcm.Source } elseif ($env:ProgramFiles) { Join-Path $env:ProgramFiles "Git\mingw64\bin\git-credential-manager.exe" } else { "" }
    if ($path -and (Test-Path $path)) {
        $list = (& $path github list 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and $list) { return ($list -split "\s+")[0] }
    }
    return ""
}
function Find-Lfs([string]$gitPath) {
    if (-not $gitPath) { return "" }
    $v = & $gitPath lfs version 2>$null
    if ($LASTEXITCODE -eq 0 -and $v) { return [string]($v | Select-Object -First 1) }
    return ""
}
function Find-Git {
    $g = Get-Command git -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($g) { return $g.Source }
    $known = if ($env:ProgramFiles) { Join-Path $env:ProgramFiles "Git\cmd\git.exe" } else { "" } # a git installed after this process started isn't on its PATH yet
    if ($known -and (Test-Path $known)) { return $known }
    return ""
}
# Linux: this system's command for the compiler, build tools, X11 headers (the game's window) and git; empty for a package manager not known here
function Package-Command {
    if (Get-Command apt-get -ErrorAction SilentlyContinue) {
        return @("apt-get", "install", "-y", "build-essential", "clang", "cmake", "ninja-build", "git", "git-lfs", "libx11-dev", "libxext-dev", "libxi-dev", "libxrandr-dev")
    }
    if (Get-Command dnf -ErrorAction SilentlyContinue) {
        return @("dnf", "install", "-y", "gcc-c++", "clang", "cmake", "ninja-build", "git", "git-lfs", "libX11-devel", "libXext-devel", "libXi-devel", "libXrandr-devel")
    }
    if (Get-Command pacman -ErrorAction SilentlyContinue) {
        return @("pacman", "-S", "--needed", "--noconfirm", "base-devel", "clang", "cmake", "ninja", "git", "git-lfs", "libx11", "libxext", "libxi", "libxrandr")
    }
    if (Get-Command zypper -ErrorAction SilentlyContinue) {
        return @("zypper", "--non-interactive", "install", "gcc-c++", "clang", "cmake", "ninja", "git", "git-lfs", "libX11-devel", "libXext-devel", "libXi-devel", "libXrandr-devel")
    }
    return @()
}
# Where the engine's build.ps1 and its toolchain files look for what isn't a package of the system
function Tools-Folder { return Join-Path $HOME ".local/share/MealKit/tools" }
function Emsdk-Folder { if ($env:EMSDK) { return $env:EMSDK } return Join-Path (Tools-Folder) "emsdk" }
function Android-Folder { if ($env:ANDROID_HOME) { return $env:ANDROID_HOME } return Join-Path (Tools-Folder) "android-sdk" }
function Jdk-Folder { if ($env:JAVA_HOME) { return $env:JAVA_HOME } return Join-Path (Tools-Folder) "jdk" }
# What each export of another system lacks, by the rules of the engine's build.ps1, cmake/AndroidApk.cmake and cmake/toolchains/
function Missing-Web {
    if (-not (Test-Path (Join-Path (Emsdk-Folder) "upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"))) { "Emscripten" }
}
function Missing-Android {
    $sdk = Android-Folder
    $ndk = if ($env:ANDROID_NDK_HOME) { @($env:ANDROID_NDK_HOME) } else { @(Get-ChildItem (Join-Path $sdk "ndk") -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName }) }
    if (-not ($ndk | Where-Object { Test-Path (Join-Path $_ "build/cmake/android.toolchain.cmake") })) { "NDK" }
    elseif ($env:ANDROID_NDK_HOME) { $sdk = [IO.Path]::GetFullPath((Join-Path $env:ANDROID_NDK_HOME "../..")) } # the engine takes the SDK the NDK is in
    if (-not (Test-Path (Join-Path $sdk "build-tools/*/aapt2"))) { "build-tools" }
    if (-not (Test-Path (Join-Path $sdk "platforms/android-*/android.jar"))) { "platform" }
    if (-not (Test-Path (Join-Path (Jdk-Folder) "bin/javac"))) { "JDK" }
}
function Missing-Windows {
    foreach ($tool in @("clang-cl", "lld-link", "llvm-lib", "llvm-rc", "llvm-mt", "llvm-ml")) {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue) -and -not (Test-Path "/usr/lib/llvm-*/bin/$tool")) { $tool }
    }
    $sdk = if ($env:MEALKIT_XWIN) { $env:MEALKIT_XWIN } else { Join-Path (Tools-Folder) "xwin/sdk" }
    if (-not (Test-Path (Join-Path $sdk "crt/include"))) { "Windows SDK (xwin)" }
}
# Runs a program with its output going on to ours; a failure ends the script
function Run([string]$what, [string[]]$command) {
    $rest = @($command | Select-Object -Skip 1)
    & $command[0] @rest 2>&1 | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { Fail "$what failed (exit code $LASTEXITCODE)" }
}
# A package of the Android SDK by Google's list: the newest stable one whose path is <kind>;<version>, checked and unpacked as <sdk>/<kind>/<version>
function Install-Android-Package([xml]$list, [string]$kind, [string]$sdk) {
    $best = $null; $bestVersion = $null
    foreach ($package in $list.DocumentElement.SelectNodes("*[local-name()='remotePackage']")) {
        $path = $package.GetAttribute("path")
        if ($path -notmatch "^$kind;(?:android-)?(\d+(?:\.\d+)*)$") { continue } # previews are named another way ("-rc1", "android-Baklava")
        $version = [version]$(if ($Matches[1].Contains(".")) { $Matches[1] } else { "$($Matches[1]).0" })
        $channel = $package.SelectSingleNode("*[local-name()='channelRef']")
        if ($channel -and $channel.GetAttribute("ref") -ne "channel-0") { continue }
        $archive = $null
        foreach ($a in $package.SelectNodes(".//*[local-name()='archive']")) {
            $os = $a.SelectSingleNode("*[local-name()='host-os']")
            if (-not $os -or $os.InnerText -eq "linux") { $archive = $a; break }
        }
        if ($archive -and ($null -eq $bestVersion -or $version -gt $bestVersion)) { $bestVersion = $version; $best = @{ path = $path; archive = $archive } }
    }
    if (-not $best) { Fail "Google's package list has no $kind for Linux." }
    $complete = $best.archive.SelectSingleNode("*[local-name()='complete']")
    $url = $complete.SelectSingleNode("*[local-name()='url']").InnerText
    $size = [long]$complete.SelectSingleNode("*[local-name()='size']").InnerText
    $sha1 = $complete.SelectSingleNode("*[local-name()='checksum']").InnerText.Trim().ToLower()
    if ($sha1 -notmatch '^[0-9a-f]{40}$' -or $url -notmatch '^[A-Za-z0-9._-]+$') { Fail "Google's package list can't be read: $($best.path)" }
    $name = ($best.path -split ";")[1]
    $target = Join-Path (Join-Path $sdk $kind) $name
    if (Test-Path -LiteralPath $target) { return }
    Write-Host "[MealKit] Downloading $($best.path) ($([math]::Round($size / 1MB)) MB)"
    $downloads = Join-Path $sdk ".downloads"
    New-Item -ItemType Directory -Force $downloads | Out-Null
    $part = Join-Path $downloads "$sha1.part"
    try { Continue-Download "$androidRepository/$url" $part $size } catch { Fail "Download failed: $($_.Exception.Message)" }
    Stop-If-Asked
    $sha = [Security.Cryptography.SHA1]::Create() # the only checksum Google's list has
    $stream = [IO.File]::OpenRead($part)
    try { $hash = ([BitConverter]::ToString($sha.ComputeHash($stream)) -replace "-", "").ToLower() } finally { $stream.Dispose() }
    if ($hash -ne $sha1) { Remove-Item -LiteralPath $part -Force; Fail "The download of $($best.path) is broken (SHA-1 $hash). Try again." }
    $staging = Join-Path $sdk ".installing"
    if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging -Recurse -Force }
    New-Item -ItemType Directory -Force $staging | Out-Null
    Run "unzip" @("unzip", "-q", $part, "-d", $staging) # not .NET: the NDK's compilers are links, which it writes as text files
    $inside = @(Get-ChildItem -LiteralPath $staging -Directory -Force)
    if ($inside.Count -ne 1) { Fail "$($best.path) isn't packed as expected." }
    New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
    [IO.Directory]::Move($inside[0].FullName, $target)
    Remove-Item -LiteralPath $staging -Recurse -Force
    Remove-Item -LiteralPath $part -Force
}
if ($Command -eq "setup" -and $onLinux) {
    switch ($Name) {
        { $_ -in @("git", "compiler") } {
            $packages = Package-Command
            if (-not $packages) { Fail "This system's package manager isn't known here. Install a C++ compiler (clang), CMake, Ninja, git, git-lfs and the X11 headers with it." }
            if ((& id -u) -ne "0") {
                if (-not (Get-Command pkexec -ErrorAction SilentlyContinue)) { Fail "Run this in a terminal: sudo $($packages -join ' ')" }
                $packages = @("pkexec") + $packages # asks for the password in a window of the desktop
            }
            Run ($packages -join " ") $packages
        }
        "web" {
            if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Fail "git is needed first." }
            if (-not (Get-Command python3 -ErrorAction SilentlyContinue)) { Fail "python3 is needed first." }
            $folder = Emsdk-Folder
            $source = if ($env:MEALKIT_EMSDK_SOURCE) { $env:MEALKIT_EMSDK_SOURCE } else { "https://github.com/emscripten-core/emsdk.git" } # tests
            if (Test-Path (Join-Path $folder "emsdk.py")) {
                if (Test-Path (Join-Path $folder ".git")) { Run "git pull" @("git", "-C", $folder, "pull", "--ff-only", "--quiet") }
            } else {
                if ((Test-Path $folder) -and (Get-ChildItem -LiteralPath $folder -Force)) { Fail "$folder is there and isn't Emscripten's SDK." }
                New-Item -ItemType Directory -Force (Split-Path $folder -Parent) | Out-Null
                Run "git clone" @("git", "clone", "--depth", "1", "--quiet", $source, $folder)
            }
            Run "emsdk install" @("python3", (Join-Path $folder "emsdk.py"), "install", "latest")
            Run "emsdk activate" @("python3", (Join-Path $folder "emsdk.py"), "activate", "latest")
            if (Missing-Web) { Fail "Emscripten was installed, but $folder has no CMake files." }
        }
        "android" {
            if (-not $AcceptLicense) { Fail "The Android SDK has a license to agree to first: https://developer.android.com/studio/terms (-AcceptLicense)" }
            if (-not (Get-Command unzip -ErrorAction SilentlyContinue)) { Fail "unzip is needed first." }
            $androidRepository = if ($env:MEALKIT_ANDROID_REPOSITORY) { $env:MEALKIT_ANDROID_REPOSITORY } else { "https://dl.google.com/android/repository" } # tests
            $missing = @(Missing-Android)
            $sdk = Android-Folder
            if ($missing | Where-Object { $_ -ne "JDK" }) {
                New-Item -ItemType Directory -Force $sdk | Out-Null
                $listFile = Join-Path $sdk ".packages.xml"
                try { Fetch "$androidRepository/repository2-3.xml" $listFile } catch { Fail "Could not read Google's package list: $($_.Exception.Message)" }
                $list = New-Object Xml.XmlDocument
                $list.Load($listFile)
                if ("NDK" -in $missing) { Install-Android-Package $list "ndk" $sdk }
                if ("build-tools" -in $missing) { Install-Android-Package $list "build-tools" $sdk }
                if ("platform" -in $missing) { Install-Android-Package $list "platforms" $sdk }
                Remove-Item -LiteralPath $listFile -Force
                $downloads = Join-Path $sdk ".downloads"
                if ((Test-Path $downloads) -and -not (Get-ChildItem -LiteralPath $downloads -Force)) { Remove-Item -LiteralPath $downloads -Force }
            }
            if ("JDK" -in $missing) {
                if ($env:JAVA_HOME) { Fail "JAVA_HOME is $env:JAVA_HOME, which has no javac. Install a JDK there, or start without JAVA_HOME." }
                # Eclipse Temurin: one archive, its checksum beside it, nothing to install in the system
                $jdkReleases = if ($env:MEALKIT_JDK_SOURCE) { $env:MEALKIT_JDK_SOURCE } else { "https://github.com/adoptium/temurin21-binaries/releases" } # tests
                $folder = Jdk-Folder
                $part = "$folder.part"
                New-Item -ItemType Directory -Force (Split-Path $folder -Parent) | Out-Null
                Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue
                try {
                    $latest = (Invoke-WebRequest -Uri "$jdkReleases/latest" -UseBasicParsing).BaseResponse.RequestMessage.RequestUri.AbsoluteUri # /releases/latest leads to /releases/tag/<tag>
                    $tag = [Uri]::UnescapeDataString(($latest -split "/")[-1]) # "jdk-21.0.5+11"
                    if ($tag -notmatch '^jdk-(21[0-9.]*)\+([0-9]+(?:\.[0-9]+)*)$') { throw "no version in $latest" }
                    $file = "OpenJDK21U-jdk_x64_linux_hotspot_$($Matches[1])_$($Matches[2]).tar.gz"
                    $address = "$jdkReleases/download/$([Uri]::EscapeDataString($tag))/$file"
                    $sumFile = "$part.sum"
                    Fetch "$address.sha256.txt" $sumFile
                    $sum = ([IO.File]::ReadAllText($sumFile).Trim() -split "\s+")[0].ToLower()
                    Remove-Item -LiteralPath $sumFile -Force
                    Write-Host "[MealKit] Downloading a JDK (Eclipse Temurin $($Matches[1]))"
                    Continue-Download $address $part 0
                } catch { Fail "Download failed: $($_.Exception.Message)" }
                Stop-If-Asked
                if ((Get-Sha256 $part) -ne $sum) { Remove-Item -LiteralPath $part -Force; Fail "The download of the JDK is broken. Try again." }
                $staging = "$folder.installing"
                if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging -Recurse -Force }
                New-Item -ItemType Directory -Force $staging | Out-Null
                Run "tar" @("tar", "-xzf", $part, "-C", $staging, "--strip-components=1")
                if (-not (Test-Path (Join-Path $staging "bin/javac"))) { Fail "The download has no javac: not a JDK." }
                if (Test-Path -LiteralPath $folder) {
                    if (Get-ChildItem -LiteralPath $folder -Force) { Fail "$folder is there and has no javac." }
                    Remove-Item -LiteralPath $folder -Force
                }
                [IO.Directory]::Move($staging, $folder)
                Remove-Item -LiteralPath $part -Force
            }
            $left = @(Missing-Android)
            if ($left) { Fail "Still missing for Android: $($left -join ', ')" }
        }
        default { Fail "setup needs -Name git, compiler, web or android" }
    }
    Write-Output "installed`t$Name"
    exit 0
}
if ($Command -eq "setup") {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) { Fail "winget isn't available. Install App Installer from the Microsoft Store, or install $Name by hand." }
    $wingetArgs = switch ($Name) {
        "git" { @("install", "--id", "Git.Git", "-e") }
        "compiler" { @("install", "--id", "Microsoft.VisualStudio.2022.BuildTools", "-e", "--override", "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended") }
        default { Fail "setup needs -Name git or -Name compiler" }
    }
    & winget @wingetArgs --accept-package-agreements --accept-source-agreements
    # 0 done; 0x8A15002B (-1978335189): already installed, nothing newer
    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne -1978335189) { Fail "winget failed for $Name (exit code $LASTEXITCODE)" }
    Write-Output "installed`t$Name"
    exit 0
}
if ($Command -eq "avatar") {
    if ($Name -notmatch '^[A-Za-z0-9-]+$' -or -not $Out) { Fail "avatar needs -Name <account> and -Out <file>" }
    New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
    try { Invoke-WebRequest -Uri "https://github.com/$Name.png?size=120" -OutFile $Out -UseBasicParsing }
    catch { Remove-Item -LiteralPath $Out -ErrorAction SilentlyContinue; Fail "Could not download the picture: $($_.Exception.Message)" }
    Write-Output "avatar`t$Out"
    exit 0
}
if ($Command -eq "logout") {
    $done = $false
    $gcm = Get-Command git-credential-manager -ErrorAction SilentlyContinue | Select-Object -First 1
    $path = if ($gcm) { $gcm.Source } elseif ($env:ProgramFiles) { Join-Path $env:ProgramFiles "Git\mingw64\bin\git-credential-manager.exe" } else { "" }
    if ($path -and (Test-Path $path)) {
        $account = ((& $path github list 2>$null | Out-String).Trim() -split "\s+")[0]
        if ($account) {
            & $path github logout $account | Out-Null
            if ($LASTEXITCODE -ne 0) { Fail "Git Credential Manager could not sign out (exit code $LASTEXITCODE)" }
            $done = $true
        }
    }
    if (Get-Command gh -ErrorAction SilentlyContinue) {
        & gh auth status --hostname github.com *> $null
        if ($LASTEXITCODE -eq 0) {
            "" | & gh auth logout --hostname github.com *> $null
            if ($LASTEXITCODE -ne 0) { Fail "gh could not sign out (exit code $LASTEXITCODE)" }
            $done = $true
        }
    }
    if (-not $done) { Fail "Nobody is signed in." }
    Write-Output "signed-out"
    exit 0
}
if ($Command -eq "login") {
    $gcm = Get-Command git-credential-manager -ErrorAction SilentlyContinue | Select-Object -First 1
    $path = if ($gcm) { $gcm.Source } elseif ($env:ProgramFiles) { Join-Path $env:ProgramFiles "Git\mingw64\bin\git-credential-manager.exe" } else { "" }
    if ($path -and (Test-Path $path)) {
        & $path github login
        if ($LASTEXITCODE -ne 0) { Fail "Git Credential Manager could not sign in (exit code $LASTEXITCODE)" }
        Write-Output "signed-in`tgit-credential-manager"
        exit 0
    }
    if (Get-Command gh -ErrorAction SilentlyContinue) {
        & gh auth status --hostname github.com *> $null
        if ($LASTEXITCODE -ne 0) {
            # gh waits for Enter before it opens the browser and prints a one-time code to type there: answer the Enter, pass the code on through -Out
            $work = Join-Path ([IO.Path]::GetTempPath()) ("mealkit-login-" + [Guid]::NewGuid().ToString("N"))
            New-Item -ItemType Directory -Force $work | Out-Null
            "" | Set-Content (Join-Path $work "in.txt")
            $ghExe = (Get-Command gh).Source
            $proc = Start-Process -FilePath $ghExe -ArgumentList @("auth", "login", "--hostname", "github.com", "--git-protocol", "https", "--web") -NoNewWindow -PassThru `
                -RedirectStandardInput (Join-Path $work "in.txt") -RedirectStandardOutput (Join-Path $work "out.txt") -RedirectStandardError (Join-Path $work "err.txt")
            $deadline = (Get-Date).AddMinutes(15)
            while (-not $proc.HasExited -and (Get-Date) -lt $deadline) {
                $text = (Get-Content (Join-Path $work "out.txt"), (Join-Path $work "err.txt") -Raw -ErrorAction SilentlyContinue) -join "`n"
                if ($Out -and $text -match '\b([A-Z0-9]{4}-[A-Z0-9]{4})\b') { Set-Content -Path $Out -Value $Matches[1] }
                Start-Sleep -Milliseconds 400
            }
            if (-not $proc.HasExited) { $proc.Kill(); Fail "Signing in took too long." }
            $code = $proc.ExitCode
            Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
            if ($code -ne 0) { Fail "gh could not sign in (exit code $code)" }
        }
        & gh auth setup-git
        Write-Output "signed-in`tgh"
        exit 0
    }
    Fail "Nothing to sign in with: install Git for Windows (it includes Git Credential Manager) or the GitHub CLI (gh)."
}
if ($Command -eq "check" -and $onLinux) {
    # The editor builds with a C++ compiler, CMake and Ninja; shaders compile for Vulkan with the DXC the engine fetches, nothing to check here
    $missing = @(@("cmake", "ninja") | Where-Object { -not (Get-Command $_ -ErrorAction SilentlyContinue) })
    $wanted = if ($env:CXX) { $env:CXX } else { "clang++" } # what the engine's build.ps1 compiles with
    $cxx = if (Get-Command $wanted -ErrorAction SilentlyContinue) { $wanted } else { "" }
    if (-not $cxx) { $missing += $wanted }
    Write-Output ("compiler`t{0}`t{1}" -f $(if ($missing) { "missing" } else { "ok" }), $(if ($missing) { "missing: " + ($missing -join ", ") } else { $cxx }))
    $gitPath = Find-Git
    Write-Output "git`t$(if ($gitPath) { 'ok' } else { 'missing' })`t$gitPath"
    $lfs = Find-Lfs $gitPath
    Write-Output "lfs`t$(if ($lfs) { 'ok' } else { 'missing' })`t$lfs"
    $account = Find-GitHubAccount
    Write-Output "github`t$(if ($account) { 'ok' } else { 'none' })`t$account"
    Write-Output "dxc`tok`tnot needed on Linux"
    $packages = Package-Command
    Write-Output "packages`t$(if ($packages) { 'ok' } else { 'none' })`t$($packages -join ' ')"
    foreach ($export in @(@("web", @(Missing-Web)), @("android", @(Missing-Android)), @("windows", @(Missing-Windows)))) {
        Write-Output "$($export[0])`t$(if ($export[1]) { 'missing' } else { 'ok' })`t$($export[1] -join ', ')"
    }
    exit 0
}
if ($Command -eq "check") {
    # The same lookup the engine's tools\build.ps1 does (vswhere, the VC x64 tools component). MEALKIT_VSWHERE overrides vswhere (tests)
    $vswhere = if ($env:MEALKIT_VSWHERE) { $env:MEALKIT_VSWHERE } else { Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe" }
    $vs = ""
    if (Test-Path $vswhere) {
        $vs = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
        if (-not $vs -or -not (Test-Path (Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"))) { $vs = "" }
    }
    Write-Output ("compiler`t{0}`t{1}" -f $(if ($vs) { "ok" } else { "missing" }), $vs)
    $gitPath = Find-Git
    Write-Output "git`t$(if ($gitPath) { 'ok' } else { 'missing' })`t$gitPath"
    $lfs = Find-Lfs $gitPath
    Write-Output "lfs`t$(if ($lfs) { 'ok' } else { 'missing' })`t$lfs"
    $account = Find-GitHubAccount
    Write-Output "github`t$(if ($account) { 'ok' } else { 'none' })`t$account"
    # DXC: the engine's cmake/Dxc.cmake downloads it here on the first build
    $dxc = Get-ChildItem (Join-Path $env:LOCALAPPDATA "MealKit\tools") -Directory -Filter "dxc-*" -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName "bin\x64\dxc.exe" } | Where-Object { Test-Path $_ } | Select-Object -Last 1
    Write-Output ("dxc`t{0}`t{1}" -f $(if ($dxc) { "ok" } else { "missing" }), $dxc)
    exit 0
}
if ($Command -eq "shortcuts" -or $Command -eq "self") {
    if (-not $To) { Fail "$Command needs -To" }
    if ($Command -eq "self") {
        if (-not $From) { Fail "self needs -From" }
        if (-not (Test-Path (Join-Path $From $exeName))) { Fail "No $exeName in $From" }
        New-Item -ItemType Directory -Force $To | Out-Null
        # The running Manager is the package copy, so the installed exe isn't in use (an open installed Manager would block this: close it first)
        try { Copy-ManagerFiles $From $To } catch { Fail "Could not replace the files in $To (is MkManager open there? Close it and try again): $($_.Exception.Message)" }
        Write-Output "installed`t$To"
    }
    Make-Shortcuts $To
    exit 0
}
# --- The Manager's own update, in two halves: the new files wait in <To>\.update until nothing is lost by swapping them in
# One at a time: two open Managers may both want to. The lock goes with this process
function Lock-Update {
    New-Item -ItemType Directory -Force $To | Out-Null
    try { $script:updateLock = [IO.File]::Open((Join-Path $To ".update.lock"), [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None) }
    catch { Fail "Another MkManager is updating. Try again in a moment." }
}
function Stage-Update($entry) {
    $update = Join-Path $To ".update"
    $ready = Join-Path $update "ready.txt"
    if (Test-Path $update) { Remove-Item -Recurse -Force $update }
    $zip = Get-Package $entry $To
    $files = Join-Path $update "files"
    Expand-Package $zip $files
    $exe = Join-Path $files $exeName
    if (-not (Test-Path $exe)) { Remove-Item -Recurse -Force $update; Fail "The package has no $exeName." }
    # It has to start here (a missing system library, a blocked file) and be the version the index says, or every start would update again
    $said = try { (& $exe --version 2>&1 | Out-String).Trim() } catch { $_.Exception.Message }
    if ($said -ne "MkManager $($entry.version)") {
        Remove-Item -Recurse -Force $update
        Remove-Package $zip
        Write-Host "[MealKit] MkManager $($entry.version) doesn't run on this PC. Nothing was changed. $said"
        exit 4
    }
    # Last: without this file the folder is a stage cut short
    [IO.File]::WriteAllText($ready, "version $($entry.version)`npreview $(if ($entry.channel) { 1 } else { 0 })`n")
    Remove-Package $zip
}
function Apply-Update {
    $update = Join-Path $To ".update"
    $ready = Join-Path $update "ready.txt"
    $new = Join-Path $update "files"
    $exe = Join-Path $To $exeName
    if (-not (Test-Path $ready) -or -not (Test-Path (Join-Path $new $exeName))) { Fail "There is no update to apply." }
    $version = [regex]::Match([IO.File]::ReadAllText($ready), '(?m)^version (\S+)').Groups[1].Value
    Commit
    # The exe goes last and by renaming, so a cut in between leaves the old one, which applies the update again at its next start.
    # A running exe can be renamed but not overwritten on Windows: the old one steps aside and is deleted on the next start
    $fresh = Join-Path $To "$exeName.new"
    $old = Join-Path $To $oldName
    $before = Join-Path $update "before"
    try {
        Copy-Item -LiteralPath (Join-Path $new $exeName) -Destination $fresh -Force
        if (Test-Path $before) { Remove-Item -Recurse -Force $before } # of a try before this one
        New-Item -ItemType Directory -Force $before | Out-Null
        Copy-ManagerFiles $To $before -WithoutExe
        Copy-ManagerFiles $new $To -WithoutExe
        if ($onLinux) { [IO.File]::Move($fresh, $exe, $true) }
        else {
            if (Test-Path $old) { Remove-Item -Force $old -ErrorAction SilentlyContinue }
            if (Test-Path $exe) { Rename-Item $exe $oldName }
            Rename-Item $fresh $exeName
        }
    } catch {
        $why = $_.Exception.Message
        if (-not (Test-Path $exe) -and (Test-Path $old)) { Rename-Item $old $exeName }
        try { if (Test-Path $before) { Copy-ManagerFiles $before $To -WithoutExe } } catch { $why += " ($($_.Exception.Message))" }
        Remove-Item -Force $fresh -ErrorAction SilentlyContinue
        Fail "Could not replace the Manager files: $why"
    }
    Remove-Item -Recurse -Force $update -ErrorAction SilentlyContinue
    # The new Manager is in place: neither of these may turn that into a failure
    try { Register $To } catch { Write-Host "[MealKit] Installed apps entry: $($_.Exception.Message)" }
    if ($onLinux) { try { Make-Shortcut (Applications-Folder) $exe | Out-Null } catch { Write-Host "[MealKit] No .desktop entry: $($_.Exception.Message)" } }
    Write-Output "updated`t$version"
}
if ($Command -eq "apply") {
    if (-not $To) { Fail "apply needs -To" }
    if ($CallerPid -and @(Running-From $To | Where-Object { $_.Id -ne $CallerPid }).Count) {
        Write-Host "[MealKit] Another MkManager is open. The update waits until it is closed."
        exit 3
    }
    Lock-Update
    Apply-Update
    exit 0
}
if ($Command -eq "verifyengine") {
    if (-not $Version -or -not $Root) { Fail "verifyengine needs -Version and -Root" }
    Check-Folder-Name $Version
    $target = Join-Path $Root $Version
    if (-not (Test-Path (Join-Path $target "INSTALLED"))) { Fail "$target is not an engine MkManager installed." }
    $manifest = Join-Path $target ".mkfiles"
    if (-not (Test-Path -LiteralPath $manifest)) { Fail "This engine was installed by an older MkManager, which kept no list of its files. Repair compares it with its package." }
    $lines = @([IO.File]::ReadAllLines($manifest) | Where-Object { $_ })
    $bad = 0; $done = 0
    foreach ($line in $lines) {
        Stop-If-Asked
        $sha, $size, $path = $line.Split("`t", 3)
        $file = Join-Path $target $path
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { Write-Output "missing`t$path"; $bad++ }
        elseif ((Get-Item -LiteralPath $file -Force).Length -ne [long]$size -or (Get-Sha256 $file) -ne $sha) { Write-Output "changed`t$path"; $bad++ }
        $done++
        Report $done $lines.Count "Checking files"
    }
    Write-Output "verified`t$($lines.Count)`t$bad"
    exit $(if ($bad) { 2 } else { 0 })
}
if (-not $Index) { Fail "$Command needs -Index" }

$temp = Join-Path ([IO.Path]::GetTempPath()) ("mealkit-install-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force $temp | Out-Null
try {
    $indexFile = Join-Path $temp "index.json"
    try { Fetch $Index $indexFile } catch { Fail "Could not read the release index $Index`: $($_.Exception.Message)" }
    $data = Get-Content $indexFile -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($indexKeys.Count -and $Index -eq $publishedIndex -and -not (Test-Index-Signature $indexFile)) {
        Fail "The release index isn't signed by MealKit. Nothing was installed. Try again later; if it stays like this, report it."
    }
    if ($data.format -ne 1) { Fail "Release index format $($data.format) is newer than this Manager knows (1). Update MkManager." }
    # Entries of this platform, the preview channel's after the others, with their channel
    function Entries([string]$kind) {
        foreach ($channel in @("", "preview")) {
            $list = if ($channel) { if ($data.preview) { $data.preview.$kind } } else { $data.$kind } # "manager" is one entry, or one per platform
            foreach ($e in @($list)) {
                if ($e -and (PlatformOf $e) -eq $platform) { $e | Add-Member -NotePropertyName channel -NotePropertyValue $channel -Force; $e }
            }
        }
    }
    function Newest($entries) { return $entries | Where-Object { $Preview -or -not $_.channel } | Sort-Object { [version]$_.version } -Descending | Select-Object -First 1 }
    $engines = @(Entries "engines")
    $managers = @(Entries "manager")
    $mgr = Newest $managers
    if ($Command -eq "tool") {
        if (-not $Name -or -not $Root) { Fail "tool needs -Name and -Root" }
        Check-Folder-Name $Name
        $entry = Newest @(Entries "tools" | Where-Object { $_.name -eq $Name })
        if (-not $entry) { Fail "Tool $Name is not in the release index for $platform." }
        $target = Join-Path $Root $Name
        Need-Space $Root (4 * [long]$entry.size)
        # Applied only once the tool and the editor are closed (engine docs/DECISIONS.md "How the Manager installs"): files in use can't be replaced
        $running = @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
            $p = $null; try { $p = $_.Path } catch {}
            $p -and ($p.StartsWith($target + $sep, [StringComparison]::OrdinalIgnoreCase) -or $_.ProcessName -eq "MkEditor") })
        if ($running.Count) { Fail ("Close {0} first: {1} is running." -f $(if ($running[0].ProcessName -eq "MkEditor") { "MkEditor" } else { $Name }), $running[0].ProcessName) }
        Write-Host "[MealKit] Downloading $Name $($entry.version)"
        $zip = Get-Package $entry $Root
        $staging = Join-Path $Root ".installing-$Name"
        Expand-Package $zip $staging
        if (-not (Test-Path (Join-Path $staging "mealkit-tool.txt"))) { Remove-Item -Recurse -Force $staging; Fail "The package has no mealkit-tool.txt: not a tool package." }
        Commit
        # Swap folders: the old one goes aside first, so a failure leaves the installed version working
        $old = Join-Path $Root ".old-$Name"
        if (Test-Path $old) { Remove-Item -Recurse -Force $old }
        if (Test-Path $target) { Rename-Item $target (Split-Path $old -Leaf) }
        try { Rename-Item $staging $Name }
        catch { if (Test-Path $old) { Rename-Item $old $Name }; Fail "Could not put $Name in place: $($_.Exception.Message)" }
        # The version before stays on this PC for [Go Back] (toolback). The same version again keeps the one that is there
        if (Test-Path $old) {
            if ((Tool-Version $old) -ne (Tool-Version $target)) {
                try {
                    Remove-Previous $Name
                    $previous = Previous-Folder $Name
                    New-Item -ItemType Directory -Force (Split-Path $previous -Parent) | Out-Null
                    [IO.Directory]::Move($old, $previous)
                } catch { Write-Host "[MealKit] The version before was not kept: $($_.Exception.Message)" }
            }
            if (Test-Path $old) { Remove-Item -Recurse -Force $old -ErrorAction SilentlyContinue }
        }
        Remove-Package $zip
        try { Write-Tool-Entry $Name $target } catch { Write-Host "[MealKit] No .desktop entry for ${Name}: $($_.Exception.Message)" }
        Write-Output "installed`t$target"
        exit 0
    }
    if ($Command -eq "language") {
        if (-not $Name -or -not $Root) { Fail "language needs -Name and -Root" }
        if ($Name -notmatch '^[A-Za-z][A-Za-z0-9_-]*$' -or $Name -eq "en") { Fail "$Name is not a language code that can be installed." }
        $entry = @($data.languages) | Where-Object { $_ -and $_.code -eq $Name } | Select-Object -First 1
        if (-not $entry) { Fail "Language $Name is not in the release index." }
        Write-Host "[MealKit] Downloading language $Name $($entry.version)"
        $download = Get-Package $entry $Root
        if ((Get-Content $download -Raw -Encoding UTF8) -notmatch '(?m)^#name\s*=') { Fail "The file has no '#name = ' header: not a language pack." }
        $target = Join-Path $Root "$Name.txt"
        Move-Item -Force -LiteralPath $download $target # replaces the old pack in one step
        Remove-Package $download
        Write-Output "installed`t$target"
        exit 0
    }
    if ($Command -eq "update" -or $Command -eq "stage") {
        if (-not $To) { Fail "$Command needs -To" }
        if (-not $mgr) { Fail "The release index has no MkManager entry." }
        Lock-Update
        Stage-Update $mgr
        if ($Command -eq "update") { Apply-Update } else { Write-Output "staged`t$($mgr.version)" }
        exit 0
    }

    if ($Command -eq "list") {
        $line = { param($values) ($values | ForEach-Object { ("" + $_) -replace "[`t`r`n]", " " }) -join "`t" }
        foreach ($m in $managers) { Write-Output (& $line @("manager", $m.version, $m.size, $m.url, $m.sha256, $platform, $m.notes, $m.channel)) }
        foreach ($t in @(Entries "tools")) {
            Write-Output (& $line @("tool", $t.name, $t.version, $t.size, $t.url, $t.sha256, $t.protocol, (@($t.engines) -join ","), $t.summary, $t.icon, $platform, $t.notes, $t.channel))
        }
        foreach ($l in @($data.languages)) {
            if ($l -and $l.code) { Write-Output (& $line @("language", $l.code, $l.name, $l.version, $l.size, $l.url, $l.sha256)) }
        }
        foreach ($e in $engines) { Write-Output (& $line @("engine", $e.version, $e.size, $e.url, $e.sha256, $platform, $e.notes, $e.channel)) }
        exit 0
    }

    if ($Command -eq "repairengine") {
        if (-not $Version -or -not $Root) { Fail "repairengine needs -Version and -Root" }
        Check-Folder-Name $Version
        $target = Join-Path $Root $Version
        if (-not (Test-Path (Join-Path $target "INSTALLED"))) { Fail "$target is not an engine MkManager installed." }
        $entry = $engines | Where-Object { $_.version -eq $Version } | Select-Object -First 1
        if (-not $entry) { Fail "Engine $Version is not in the release index any more, so it can't be repaired." }
        if (Running-From $target) { Fail "Close MkEditor first: it runs from this engine." }
        Need-Space $Root ([long]$entry.size)
        Write-Host "[MealKit] Downloading engine $Version to compare ($([math]::Round($entry.size / 1MB)) MB)"
        $zip = Get-Package $entry $Root
        Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
        $base = [IO.Path]::GetFullPath($target).TrimEnd($sep) + $sep
        $archive = [IO.Compression.ZipFile]::OpenRead($zip)
        $restored = 0
        try {
            $entries = @($archive.Entries | Where-Object { $_.FullName -notmatch '[/\\]$' })
            $done = 0
            foreach ($e in $entries) {
                Stop-If-Asked
                $path = [IO.Path]::GetFullPath((Join-Path $target $e.FullName))
                if (-not $path.StartsWith($base, [StringComparison]::Ordinal)) { Fail "The package has a file outside its folder: $($e.FullName)" }
                $same = (Test-Path -LiteralPath $path -PathType Leaf) -and (Get-Item -LiteralPath $path -Force).Length -eq $e.Length
                if ($same) {
                    $stream = $e.Open(); $sha = [Security.Cryptography.SHA256]::Create()
                    try { $same = ([BitConverter]::ToString($sha.ComputeHash($stream)) -replace "-", "").ToLower() -eq (Get-Sha256 $path) } finally { $stream.Dispose(); $sha.Dispose() }
                }
                if (-not $same) {
                    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
                    [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $path, $true)
                    Write-Output "restored`t$($e.FullName)"
                    $restored++
                }
                $done++
                Report $done $entries.Count "Checking files"
            }
        } finally { $archive.Dispose() }
        Write-Manifest $target
        Remove-Package $zip
        Write-Output "repaired`t$restored"
        exit 0
    }

    if (-not $Version -or -not $Root) { Fail "engine needs -Version and -Root" }
    Check-Folder-Name $Version
    $entry = $engines | Where-Object { $_.version -eq $Version } | Select-Object -First 1
    if (-not $entry) { Fail "Engine $Version is not in the release index for $platform." }
    $target = Join-Path $Root $Version
    if (Test-Path (Join-Path $target "VERSION")) {
        # Here already (taken off the Manager's list, for one): nothing to download, the Manager lists it again
        try { Write-Editor-Entry $target } catch { Fail "Could not register MkEditor: $($_.Exception.Message)" }
        Write-Output "installed`t$target"
        exit 0
    }

    Need-Space $Root (4 * [long]$entry.size)
    Write-Host "[MealKit] Downloading engine $Version ($([math]::Round($entry.size / 1MB)) MB)"
    $zip = Get-Package $entry $Root

    # Extract beside the target, then rename, so a cancelled install never leaves a half engine that looks installed
    $staging = Join-Path $Root ".installing-$Version"
    Expand-Package $zip $staging
    if (-not (Test-Path (Join-Path $staging "INSTALLED"))) { Remove-Item -Recurse -Force $staging; Fail "The package has no INSTALLED file: not an engine package." }
    Write-Manifest $staging
    Commit
    if (Test-Path $target) { Remove-Item -Recurse -Force $target }
    Rename-Item $staging (Split-Path $target -Leaf)
    Remove-Package $zip
    try { Write-Editor-Entry $target } catch { Write-Host "[MealKit] No Editor .desktop entry: $($_.Exception.Message)" }
    Write-Output "installed`t$target"
    exit 0
} finally {
    Remove-Item -Recurse -Force $temp -ErrorAction SilentlyContinue
}
