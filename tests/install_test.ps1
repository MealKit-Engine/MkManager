# Tests scripts/install.ps1's downloads against a server on this PC: progress lines, stopping, going on from what is there, bad files.
#   pwsh -NoProfile -File tests/install_test.ps1      (Windows: powershell -ExecutionPolicy Bypass -File tests\install_test.ps1, what the Manager runs)
$ErrorActionPreference = "Stop"
$script:failed = 0
function Check([bool]$ok, [string]$what) { if (-not $ok) { Write-Host "  FAIL $what"; $script:failed++ } }

$installer = Join-Path (Split-Path $PSScriptRoot -Parent) "scripts/install.ps1"
$shell = (Get-Process -Id $PID).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ("mkmanager-install-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $root | Out-Null
$env:MEALKIT_SHORTCUT_DIR = Join-Path $root "shortcuts" # no .desktop entries in this user's menu
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem

# A tool package of a few MB that doesn't compress
function New-Package([string]$file, [string]$version, [string]$extra) {
    $zip = [IO.Compression.ZipFile]::Open($file, [IO.Compression.ZipArchiveMode]::Create)
    $noise = New-Object byte[] 3000000
    (New-Object Random 7).NextBytes($noise)
    $files = [ordered]@{ "mealkit-tool.txt" = [Text.Encoding]::UTF8.GetBytes("@format tool 1`nname MkTest`nexe MkTest`nversion $version`nprotocol 1`n"); "data/noise.bin" = $noise; "MkTest" = [byte[]](1, 2, 3) }
    if ($extra) { $files[$extra] = [byte[]](1) }
    foreach ($name in $files.Keys) {
        $stream = $zip.CreateEntry($name).Open()
        $stream.Write($files[$name], 0, $files[$name].Length)
        $stream.Dispose()
    }
    $zip.Dispose()
}
$www = Join-Path $root "www"
New-Item -ItemType Directory $www | Out-Null
New-Package (Join-Path $www "good.zip") "1.0.0" ""
New-Package (Join-Path $www "evil.zip") "1.0.0" "../../outside.txt"

# The server: /slow/<file> sends 100 KB every 50 ms, /norange/<file> always sends all of it
$free = New-Object Net.Sockets.TcpListener([Net.IPAddress]::Loopback, 0)
$free.Start(); $port = $free.LocalEndpoint.Port; $free.Stop()
$listener = New-Object Net.HttpListener
$listener.Prefixes.Add("http://localhost:$port/")
$listener.Start()
$log = [Collections.ArrayList]::Synchronized((New-Object Collections.ArrayList))
$sent = [Hashtable]::Synchronized(@{ Bytes = 0 }) # of the current answer
$server = [PowerShell]::Create().AddScript({
    param($listener, $www, $log, $sent)
    while ($listener.IsListening) {
        try { $context = $listener.GetContext() } catch { break }
        try {
            $parts = $context.Request.Url.AbsolutePath.Trim("/").Split("/")
            $bytes = [IO.File]::ReadAllBytes((Join-Path $www $parts[-1]))
            $from = 0
            $range = [string]$context.Request.Headers["Range"]
            [void]$log.Add("$($parts[0]) $range")
            if ($range -match '^bytes=(\d+)-$' -and $parts[0] -ne "norange") {
                $from = [int]$Matches[1]
                if ($from -ge $bytes.Length) { $context.Response.StatusCode = 416; $context.Response.Close(); continue }
                $context.Response.StatusCode = 206
                $context.Response.Headers["Content-Range"] = "bytes $from-$($bytes.Length - 1)/$($bytes.Length)"
            }
            $context.Response.ContentLength64 = $bytes.Length - $from
            for ($at = $from; $at -lt $bytes.Length; $at += 100000) {
                $context.Response.OutputStream.Write($bytes, $at, [Math]::Min(100000, $bytes.Length - $at))
                $context.Response.OutputStream.Flush()
                $sent.Bytes = $at - $from + 100000
                if ($parts[0] -eq "slow") { Start-Sleep -Milliseconds 50 }
            }
            $context.Response.Close()
        } catch { try { $context.Response.Abort() } catch {} } # the other side went away
    }
}).AddArgument($listener).AddArgument($www).AddArgument($log).AddArgument($sent)
$running = $server.BeginInvoke()

$platform = if ($PSVersionTable.PSVersion.Major -ge 6 -and $IsLinux) { "linux-x64" } else { "windows-x64" }
function New-Index([string]$url, [string]$file, [string]$sha = "") {
    if (-not $sha) { $sha = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes((Join-Path $www $file)))).Replace("-", "").ToLower() }
    $index = Join-Path $root "index.json"
    $entry = @{ name = "MkTest"; version = "1.0.0"; platform = $platform; url = $url; size = (Get-Item (Join-Path $www $file)).Length; sha256 = $sha; protocol = 1; engines = @("0.9") }
    [IO.File]::WriteAllText($index, (@{ format = 1; engines = @(); tools = @($entry) } | ConvertTo-Json -Depth 5))
    return $index
}
function Start-Install([string]$index, [string]$tools, [string]$stopFile = "") {
    $env:MKKIT_JOB = $stopFile
    try {
        $psi = New-Object Diagnostics.ProcessStartInfo $shell
        $psi.Arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$installer`" tool -Index `"$index`" -Name MkTest -Root `"$tools`""
        $psi.RedirectStandardOutput = $true
        $psi.UseShellExecute = $false
        $process = [Diagnostics.Process]::Start($psi)
        return @{ Process = $process; Output = $process.StandardOutput.ReadToEndAsync() }
    } finally { $env:MKKIT_JOB = $null }
}
function Wait-Install($run) {
    if (-not $run.Process.WaitForExit(60000)) { $run.Process.Kill(); Check $false "install.ps1 didn't end" }
    return @{ Code = $run.Process.ExitCode; Output = $run.Output.Result }
}

try {
    $tools = Join-Path $root "tools"
    $installed = Join-Path $tools "MkTest/data/noise.bin"
    $downloads = Join-Path $tools ".downloads"
    $base = "http://localhost:$port"
    $size = (Get-Item (Join-Path $www "good.zip")).Length

    # Stopped in the middle of the download: nothing installed, what came stays
    $stop = Join-Path $root "stop"
    $index = New-Index "$base/slow/good.zip" "good.zip"
    $run = Start-Install $index $tools $stop
    # Asked of the server: Windows shows the size of a file that is being written only once it is closed
    for ($i = 0; $i -lt 300 -and $sent.Bytes -lt 800000; $i++) { Start-Sleep -Milliseconds 50 }
    Check ($sent.Bytes -ge 800000) "the download began"
    [IO.File]::WriteAllText($stop, "stop")
    $r = Wait-Install $run
    Check ($r.Code -ne 0 -and $r.Output -match "Stopped") "it stopped: $($r.Output)"
    Check ($r.Output -match "MKJOB progress \d+ $size -1 Downloading") "progress in bytes"
    Check ($r.Output -notmatch "MKJOB commit") "no commit when stopped"
    $part = (Get-ChildItem $downloads -Filter "*.part").FullName
    $have = (Get-Item $part).Length
    Check ($have -gt 0 -and $have -lt $size) "a part stays ($have of $size)"
    Check (-not (Test-Path (Join-Path $tools "MkTest"))) "nothing installed"
    Remove-Item $stop

    # Again: from there on
    $log.Clear()
    $r = Wait-Install (Start-Install (New-Index "$base/fast/good.zip" "good.zip") $tools $stop)
    Check ($r.Code -eq 0 -and $r.Output -match "installed`t") "installed: $($r.Output)"
    Check ($log.Count -eq 1 -and $log[0] -eq "fast bytes=$have-") "only the rest was asked for: $($log -join ', ')"
    Check ($r.Output -match "MKJOB progress 3\d+ \d+ -1 Unpacking" -and $r.Output -match "MKJOB commit") "unpacking and the commit are told"
    Check ((Get-Item $installed).Length -eq 3000000) "the files are whole"
    Check (-not (Test-Path $downloads)) "the download is gone"

    # Outside a job there are no job lines; a server without ranges sends it all again
    New-Item -ItemType Directory $downloads | Out-Null
    [IO.File]::WriteAllBytes($part, [IO.File]::ReadAllBytes((Join-Path $www "good.zip"))[0..99999])
    $log.Clear()
    $r = Wait-Install (Start-Install (New-Index "$base/norange/good.zip" "good.zip") $tools)
    Check ($r.Code -eq 0 -and $r.Output -notmatch "MKJOB") "installed without ranges: $($r.Output)"
    Check ($log.Count -eq 1) "one request without ranges"

    # What was here is broken: once more from the start
    New-Item -ItemType Directory $downloads | Out-Null
    [IO.File]::WriteAllBytes($part, (New-Object byte[] 100000))
    $log.Clear()
    $r = Wait-Install (Start-Install (New-Index "$base/fast/good.zip" "good.zip") $tools)
    Check ($r.Code -eq 0 -and $log.Count -eq 2 -and $log[1] -eq "fast ") "a broken part is dropped: $($log -join ', ') $($r.Output)"

    # Not the file the index names, a file outside the folder: the installed version stays
    $r = Wait-Install (Start-Install (New-Index "$base/fast/good.zip" "good.zip" ("0" * 64)) $tools)
    Check ($r.Code -ne 0 -and $r.Output -match "doesn't match the release index") "a wrong SHA-256 is refused: $($r.Output)"
    Check (-not (Get-ChildItem $downloads -ErrorAction SilentlyContinue)) "and not kept"
    $r = Wait-Install (Start-Install (New-Index "$base/fast/evil.zip" "evil.zip") $tools)
    Check ($r.Code -ne 0 -and $r.Output -match "outside its folder") "a path out of the folder is refused: $($r.Output)"
    Check (-not (Test-Path (Join-Path $root "outside.txt")) -and -not (Test-Path (Join-Path $tools ".installing-MkTest"))) "nothing is left of it"
    Check (Test-Path $installed) "the installed version stays"

    # From a folder instead of a server
    Remove-Item -Recurse -Force $tools
    $r = Wait-Install (Start-Install (New-Index (Join-Path $www "good.zip") "good.zip") $tools)
    Check ($r.Code -eq 0 -and (Test-Path $installed)) "installed from a file: $($r.Output)"

    # The Manager installs itself, language files included, and again over an older copy
    $package = Join-Path $root "package"
    $manager = Join-Path $root "manager"
    New-Item -ItemType Directory (Join-Path $package "strings/mkkit") | Out-Null
    $env:MEALKIT_UNINSTALL_KEY = "MkManager-install-test"
    if ($IsLinux) { [IO.File]::WriteAllText((Join-Path $package "MkManager"), "one") }
    else { Copy-Item (Join-Path $env:SystemRoot "System32\where.exe") (Join-Path $package "MkManager.exe") } # any program: the installer asks its version
    foreach ($name in "strings/ko.txt", "strings/mkkit/ko.txt", "SETUP") { [IO.File]::WriteAllText((Join-Path $package $name), "one") }
    & $shell -NoProfile -ExecutionPolicy Bypass -File $installer self -From $package -To $manager | Out-Null
    Check ($LASTEXITCODE -eq 0 -and (Test-Path (Join-Path $manager "strings/mkkit/ko.txt")) -and -not (Test-Path (Join-Path $manager "SETUP"))) "the Manager is installed with its language files"
    [IO.File]::WriteAllText((Join-Path $package "strings/ko.txt"), "two")
    & $shell -NoProfile -ExecutionPolicy Bypass -File $installer self -From $package -To $manager | Out-Null
    Check ($LASTEXITCODE -eq 0 -and [IO.File]::ReadAllText((Join-Path $manager "strings/ko.txt")) -eq "two" -and -not (Test-Path (Join-Path $manager "strings/strings"))) "and replaces them"
    # pack: any folder as it is (the diagnostics file), over a file of that name
    $staged = Join-Path $root "mealkit-diagnostics"
    New-Item -ItemType Directory (Join-Path $staged "build") | Out-Null
    [IO.File]::WriteAllText((Join-Path $staged "build/info.txt"), "x")
    $zip = Join-Path $root "diagnostics.zip"
    [IO.File]::WriteAllText($zip, "old")
    & $shell -NoProfile -ExecutionPolicy Bypass -File $installer pack -From $staged -Out $zip | Out-Null
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $entries = @(); if ($LASTEXITCODE -eq 0) { $archive = [IO.Compression.ZipFile]::OpenRead($zip); $entries = @($archive.Entries.FullName); $archive.Dispose() }
    Check ($entries -contains "mealkit-diagnostics/build/info.txt") "a folder is packed as it is"
} finally {
    $listener.Stop()
    $server.Stop()
    if (-not $IsLinux) { Remove-Item "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MkManager-install-test" -Recurse -Force -ErrorAction SilentlyContinue }
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
if ($script:failed) { Write-Host "FAILED ($script:failed)"; exit 1 }
Write-Host "PASS"
exit 0
