# MkManager's installer for engines from the suite release index (engine ROADMAP R2, docs/DECISIONS.md "How the Manager installs").
# Lives beside MkManager.exe (MkManager on Linux) (cmake --install). Runs without the engine: there may be none installed yet.
#   install.ps1 list   -Index <url|path>                                   → one line per engine: engine<TAB>version<TAB>size<TAB>url<TAB>sha256
#   install.ps1 engine -Index <url|path> -Version <x.y.z> -Root <engines>  → downloads, checks the SHA-256, extracts to <Root>\<version>,
#                                                                            last line: installed<TAB><folder>
#                                                                            also tool<TAB>name<TAB>version<TAB>size<TAB>url<TAB>sha256<TAB>protocol<TAB>engines,
#                                                                            manager<TAB>version<TAB>size<TAB>url<TAB>sha256
#   install.ps1 removetool -Name <tool> -Root <tools>                      → deletes <Root>\<tool> (refused while it runs) and, on Linux, its
#                                                                            .desktop entry; projects are untouched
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
#   install.ps1 setup -Name git|compiler                                  → winget install of Git for Windows / Visual Studio Build Tools with C++ (Windows asks permission);
#                                                                            last line: installed<TAB><name>
#   install.ps1 login [-Out <file>]                                        → sign in to GitHub for git: Git Credential Manager (Git for Windows) opens the browser,
#                                                                            else the GitHub CLI; the credential stays in git's own helper
#   install.ps1 avatar -Name <account> -Out <file.png>                    → downloads the account's public GitHub picture (github.com/<account>.png, 120 px)
#   install.ps1 logout                                                     → sign out of GitHub: the GitHub CLI's login and Git Credential Manager's account (the other tools' logins stay)
#   install.ps1 update -Index <url|path> -To <folder>                      → the index's "manager" entry: download, SHA-256, replace the files in To
#                                                                            (the running exe is renamed to MkManager.old.exe), last line: updated<TAB><version>
#   install.ps1 uninstall -To <folder> [-WaitPid <pid>]                    → waits for that process to quit, removes the shortcuts, the uninstall entry
#                                                                            and To. Engines, tools and the user lists stay.
# Packages (engine, tool, language, update) are downloaded to <Root or To>\.downloads\<sha256>.part, which stays there when a download is cut off or
# stopped: the same command goes on from there. As a job of the Manager (MkKit mkkit/Jobs.h: MKKIT_JOB is set) the script prints
# "MKJOB progress <done> <total> -1 <what>" lines, ends at the next safe point once the file MKKIT_JOB names exists, and says "MKJOB commit"
# before it swaps folders, which is never cut short.
# MEALKIT_SHORTCUT_DIR puts both shortcuts in that folder instead, MEALKIT_UNINSTALL_KEY renames the uninstall entry (tests).
# The index is engine tools\release_index.ps1's format 1. url may be https, file:/// or a plain path (local tests); http only on this PC.
param(
    [Parameter(Mandatory = $true, Position = 0)][ValidateSet("list", "engine", "tool", "removetool", "language", "removelanguage", "self", "shortcuts", "check", "setup", "login", "logout", "avatar", "update", "uninstall")][string]$Command,
    [string]$Name = "",
    [string]$Index = "",
    [string]$Version = "",
    [string]$Root = "",
    [string]$From = "",
    [string]$To = "",
    [int]$WaitPid = 0,
    [string]$Out = "" # login: a file that gets the one-time code the browser page asks for, as soon as there is one
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue" # Invoke-WebRequest's progress bar makes 5.1 downloads very slow
if (-not $IsLinux) { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 }
# This OS: the release index tags every engine and tool entry with a "platform" (missing = windows-x64); only this OS's entries are used
$onLinux = [bool]$IsLinux
$platform = if ($onLinux) { "linux-x64" } else { "windows-x64" }
$sep = [string][IO.Path]::DirectorySeparatorChar
$exeName = if ($onLinux) { "MkManager" } else { "MkManager.exe" }
$oldName = if ($onLinux) { "MkManager.old" } else { "MkManager.old.exe" }
$packageFiles = @($exeName, "FluentSystemIcons-Regular.ttf", "Pretendard-Regular.ttf", "Pretendard-SemiBold.ttf", "Pretendard-OFL.txt", "install.ps1", "LICENSE") # what a Manager package holds besides SETUP
if ($onLinux) { $packageFiles += "MkManager.png" } # the .desktop entry's icon (Windows takes it from the exe)
# Copies a Manager package's files over an installed one: the names above and the language files (strings/, strings/mkkit/)
function Copy-ManagerFiles([string]$source, [string]$target) {
    $names = @($packageFiles)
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
        $text = "[Desktop Entry]`nType=Application`nName=MkManager`nComment=Install MealKit engines and tools, open projects`nExec=`"$exe`"`nPath=$(Split-Path $exe -Parent)`nIcon=$(Join-Path (Split-Path $exe -Parent) "MkManager.png")`nTerminal=false`nCategories=Development;`nStartupNotify=true`nStartupWMClass=MkManager`n" # StartupWMClass: SDL uses the exe name as the Wayland app_id and X11 class; GNOME matches it for the dock icon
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
    $text = "[Desktop Entry]`nType=Application`nName=MkEditor`nComment=Edit and run MealKit projects`nExec=`"$exe`"`nPath=$(Split-Path $exe -Parent)`nIcon=$icon`nTerminal=false`nCategories=Development;`nStartupNotify=true`nStartupWMClass=$(Split-Path $exe -Leaf)`n"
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
    $values = @{ DisplayName = "MkManager"; DisplayVersion = $ver; Publisher = "MealKit"; DisplayIcon = "$exe,0";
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
if ($Command -eq "removetool") {
    if (-not $Name -or -not $Root) { Fail "removetool needs -Name and -Root" }
    Check-Folder-Name $Name
    $target = Join-Path $Root $Name
    if (-not (Test-Path (Join-Path $target "mealkit-tool.txt"))) { Fail "$target is not an installed tool." }
    $running = @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $p = $null; try { $p = $_.Path } catch {}
        $p -and $p.StartsWith($target + $sep, [StringComparison]::OrdinalIgnoreCase) })
    if ($running.Count) { Fail ("Close {0} first: it is running." -f $Name) }
    try { Remove-Item -LiteralPath $target -Recurse -Force }
    catch { Fail "Could not remove ${target}: $($_.Exception.Message)" }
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
if ($Command -eq "setup") {
    if ($onLinux) { Fail "Run this in a terminal: sudo apt install build-essential cmake ninja-build git git-lfs" }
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
    $missing = @("cmake", "ninja") | Where-Object { -not (Get-Command $_ -ErrorAction SilentlyContinue) }
    $cxx = @("clang++", "g++") | Where-Object { Get-Command $_ -ErrorAction SilentlyContinue } | Select-Object -First 1
    if (-not $cxx) { $missing = @($missing) + "clang++ or g++" }
    Write-Output ("compiler`t{0}`t{1}" -f $(if ($missing) { "missing" } else { "ok" }), $(if ($missing) { "missing: " + ($missing -join ", ") } else { $cxx }))
    $gitPath = Find-Git
    if ($gitPath) { $missing = $missing } else { }
    Write-Output "git`t$(if ($gitPath) { 'ok' } else { 'missing' })`t$gitPath"
    $lfs = Find-Lfs $gitPath
    Write-Output "lfs`t$(if ($lfs) { 'ok' } else { 'missing' })`t$lfs"
    $account = Find-GitHubAccount
    Write-Output "github`t$(if ($account) { 'ok' } else { 'none' })`t$account"
    Write-Output "dxc`tok`tnot needed on Linux"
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
if (-not $Index) { Fail "$Command needs -Index" }

$temp = Join-Path ([IO.Path]::GetTempPath()) ("mealkit-install-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force $temp | Out-Null
try {
    $indexFile = Join-Path $temp "index.json"
    try { Fetch $Index $indexFile } catch { Fail "Could not read the release index $Index`: $($_.Exception.Message)" }
    $data = Get-Content $indexFile -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($data.format -ne 1) { Fail "Release index format $($data.format) is newer than this Manager knows (1). Update MkManager." }
    $engines = @($data.engines)

    $mgr = @($data.manager) | Where-Object { $_ -and (PlatformOf $_) -eq $platform } | Select-Object -First 1 # one entry, or one per platform
    if ($Command -eq "tool") {
        if (-not $Name -or -not $Root) { Fail "tool needs -Name and -Root" }
        Check-Folder-Name $Name
        $entry = @($data.tools) | Where-Object { $_ -and $_.name -eq $Name -and (PlatformOf $_) -eq $platform } | Select-Object -First 1
        if (-not $entry) { Fail "Tool $Name is not in the release index for $platform." }
        $target = Join-Path $Root $Name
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
        if (Test-Path $old) { Remove-Item -Recurse -Force $old -ErrorAction SilentlyContinue }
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
    if ($Command -eq "update") {
        if (-not $To) { Fail "update needs -To" }
        if (-not $mgr) { Fail "The release index has no MkManager entry." }
        $zip = Get-Package $mgr $To
        $new = Join-Path $temp "manager"
        Expand-Package $zip $new
        if (-not (Test-Path (Join-Path $new $exeName))) { Fail "The package has no $exeName." }
        Commit
        # A running exe can be renamed but not overwritten (Windows: locked; Linux: text file busy): the old one steps aside and is deleted on the next start
        $exe = Join-Path $To $exeName
        $old = Join-Path $To $oldName
        if (Test-Path $old) { Remove-Item -Force $old -ErrorAction SilentlyContinue }
        if (Test-Path $exe) { Rename-Item $exe $oldName }
        try {
            Copy-ManagerFiles $new $To
        } catch {
            if (-not (Test-Path $exe) -and (Test-Path $old)) { Rename-Item $old $exeName }
            Fail "Could not replace the Manager files: $($_.Exception.Message)"
        }
        Remove-Package $zip
        Register $To
        if ($onLinux) { Make-Shortcut (Applications-Folder) $exe | Out-Null }
        Write-Output "updated`t$($mgr.version)"
        exit 0
    }

    if ($Command -eq "list") {
        if ($mgr -and (PlatformOf $mgr) -eq $platform) { Write-Output ("manager`t{0}`t{1}`t{2}`t{3}`t{4}" -f $mgr.version, $mgr.size, $mgr.url, $mgr.sha256, (PlatformOf $mgr)) }
        foreach ($t in @($data.tools)) {
            if ($t -and (PlatformOf $t) -eq $platform) { Write-Output ("tool`t{0}`t{1}`t{2}`t{3}`t{4}`t{5}`t{6}`t{7}`t{8}`t{9}" -f $t.name, $t.version, $t.size, $t.url, $t.sha256, $t.protocol, (@($t.engines) -join ","), ("" + $t.summary), ("" + $t.icon), (PlatformOf $t)) }
        }
        foreach ($l in @($data.languages)) {
            if ($l -and $l.code) { Write-Output ("language`t{0}`t{1}`t{2}`t{3}`t{4}`t{5}" -f $l.code, $l.name, $l.version, $l.size, $l.url, $l.sha256) }
        }
        foreach ($e in $engines) { if ((PlatformOf $e) -eq $platform) { Write-Output ("engine`t{0}`t{1}`t{2}`t{3}`t{4}" -f $e.version, $e.size, $e.url, $e.sha256, (PlatformOf $e)) } }
        exit 0
    }

    if (-not $Version -or -not $Root) { Fail "engine needs -Version and -Root" }
    Check-Folder-Name $Version
    $entry = $engines | Where-Object { $_.version -eq $Version -and (PlatformOf $_) -eq $platform } | Select-Object -First 1
    if (-not $entry) { Fail "Engine $Version is not in the release index for $platform." }
    $target = Join-Path $Root $Version
    if (Test-Path (Join-Path $target "VERSION")) {
        # Here already (taken off the Manager's list, for one): nothing to download, the Manager lists it again
        try { Write-Editor-Entry $target } catch { Fail "Could not register MkEditor: $($_.Exception.Message)" }
        Write-Output "installed`t$target"
        exit 0
    }

    Write-Host "[MealKit] Downloading engine $Version ($([math]::Round($entry.size / 1MB)) MB)"
    $zip = Get-Package $entry $Root

    # Extract beside the target, then rename, so a cancelled install never leaves a half engine that looks installed
    $staging = Join-Path $Root ".installing-$Version"
    Expand-Package $zip $staging
    if (-not (Test-Path (Join-Path $staging "INSTALLED"))) { Remove-Item -Recurse -Force $staging; Fail "The package has no INSTALLED file: not an engine package." }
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
