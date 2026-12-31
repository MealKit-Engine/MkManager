# Tests what scripts/install.ps1 does with versions: preview entries, a signed index, going back to a tool's version before, removing an engine, release
# notes, packing a project, the Manager's own update in two halves; on Linux the Android tools from a made-up server. The downloads themselves: install_test.ps1
#   pwsh -NoProfile -File tests/install_versions_test.ps1      (Windows: powershell -ExecutionPolicy Bypass -File tests\install_versions_test.ps1)
$ErrorActionPreference = "Stop"
$script:failed = 0
function Check([bool]$ok, [string]$what) { if (-not $ok) { Write-Host "  FAIL $what"; $script:failed++ } }

$installer = Join-Path (Split-Path $PSScriptRoot -Parent) "scripts/install.ps1"
$shell = (Get-Process -Id $PID).Path
$onLinux = $PSVersionTable.PSVersion.Major -ge 6 -and $IsLinux
$platform = if ($onLinux) { "linux-x64" } else { "windows-x64" }
$root = Join-Path ([IO.Path]::GetTempPath()) ("mkmanager-versions-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $root | Out-Null
$env:MEALKIT_SHORTCUT_DIR = Join-Path $root "shortcuts" # no .desktop entries in this user's menu
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem

function Install([string[]]$arguments) {
    $ErrorActionPreference = "Continue" # Windows PowerShell stops at a program's error output otherwise
    $output = (& $shell -NoProfile -ExecutionPolicy Bypass -File $installer @arguments 2>&1 | Out-String)
    return @{ Code = $LASTEXITCODE; Output = $output }
}
function New-Zip([string]$name, $files) {
    $file = Join-Path $root $name
    $zip = [IO.Compression.ZipFile]::Open($file, [IO.Compression.ZipArchiveMode]::Create)
    foreach ($entry in $files.Keys) {
        $writer = New-Object IO.StreamWriter($zip.CreateEntry($entry).Open())
        $writer.Write($files[$entry]); $writer.Dispose()
    }
    $zip.Dispose()
    return $file
}
function Entry([string]$file, [string]$version, $more = @{}) {
    $sha = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($file))).Replace("-", "").ToLower()
    $e = @{ version = $version; platform = $platform; url = $file; size = (Get-Item $file).Length; sha256 = $sha }
    foreach ($k in $more.Keys) { $e[$k] = $more[$k] }
    return $e
}
function Tool([string]$version) {
    return New-Zip "tool-$version.zip" @{ "mealkit-tool.txt" = "@format tool 1`nname MkTest`nexe MkTest`nversion $version`nprotocol 1`n"; "MkTest" = $version }
}

try {
    $tools = Join-Path $root "tools"; $engines = Join-Path $root "engines"
    $index = Join-Path $root "index.json"
    $more = @{ name = "MkTest"; protocol = 1; engines = @("0.9"); notes = "https://x/n.md" }
    function Write-Index($toolEntry, $previewTool) {
        $data = @{ format = 1; engines = @((Entry $engineZip "0.9.1")); tools = @($toolEntry)
                   preview = @{ manager = @(); tools = @($previewTool); engines = @((Entry $engineZip "0.9.2")) } }
        [IO.File]::WriteAllText($index, ($data | ConvertTo-Json -Depth 6))
    }
    $engineZip = New-Zip "engine.zip" @{ "VERSION" = "0.9.2"; "tools/new_project.ps1" = ""; "INSTALLED" = "" }
    $one = Entry (Tool "1.0.0") "1.0.0" $more
    $two = Entry (Tool "1.1.0") "1.1.0" $more
    $three = Entry (Tool "2.0.0") "2.0.0" $more
    $installed = Join-Path $tools "MkTest/MkTest"

    # The list names the channel; a preview is only installed when asked for
    Write-Index $one $three
    $r = Install @("list", "-Index", $index)
    Check ($r.Output -match "tool`tMkTest`t1\.0\.0`t[^\r\n]*`t$platform`thttps://x/n\.md`t\r?\n") "the list has the notes: $($r.Output)"
    Check ($r.Output -match "tool`tMkTest`t2\.0\.0`t[^\r\n]*`tpreview" -and $r.Output -match "engine`t0\.9\.2`t[^\r\n]*`tpreview") "and the preview channel"
    $r = Install @("tool", "-Index", $index, "-Name", "MkTest", "-Root", $tools)
    Check ($r.Code -eq 0 -and [IO.File]::ReadAllText($installed) -eq "1.0.0") "the stable version: $($r.Output)"

    # Going back swaps the two versions; the same version again doesn't take the place of the one before
    Check ((Install @("toolback", "-Name", "MkTest", "-Root", $tools)).Code -ne 0) "nothing to go back to yet"
    Write-Index $two $three
    $r = Install @("tool", "-Index", $index, "-Name", "MkTest", "-Root", $tools)
    $r = Install @("tool", "-Index", $index, "-Name", "MkTest", "-Root", $tools)
    $r = Install @("toolback", "-Name", "MkTest", "-Root", $tools)
    Check ($r.Code -eq 0 -and $r.Output -match "installed`t" -and [IO.File]::ReadAllText($installed) -eq "1.0.0") "back to 1.0.0: $($r.Output)"
    $r = Install @("toolback", "-Name", "MkTest", "-Root", $tools)
    Check ($r.Code -eq 0 -and [IO.File]::ReadAllText($installed) -eq "1.1.0") "and to 1.1.0 again: $($r.Output)"
    $r = Install @("tool", "-Index", $index, "-Name", "MkTest", "-Root", $tools, "-Preview")
    Check ($r.Code -eq 0 -and [IO.File]::ReadAllText($installed) -eq "2.0.0") "the preview when asked for: $($r.Output)"
    $r = Install @("removetool", "-Name", "MkTest", "-Root", $tools)
    Check ($r.Code -eq 0 -and -not (Get-ChildItem $tools -Force)) "removed with the version before: $($r.Output)"

    # Engines: a preview one by its number, then gone from the disk
    $r = Install @("engine", "-Index", $index, "-Version", "0.9.2", "-Root", $engines)
    Check ($r.Code -eq 0 -and (Test-Path (Join-Path $engines "0.9.2/VERSION"))) "a preview engine: $($r.Output)"
    New-Item -ItemType Directory (Join-Path $engines "mine") | Out-Null
    Check ((Install @("removeengine", "-Version", "mine", "-Root", $engines)).Code -ne 0 -and (Test-Path (Join-Path $engines "mine"))) "a folder of the user's isn't removed"
    Check ((Install @("removeengine", "-Version", "../tools", "-Root", $engines)).Code -ne 0) "nor one outside"
    # Verify and repair: what the package put there is checked; files made later aren't
    $here = Join-Path $engines "0.9.2"
    $r = Install @("verifyengine", "-Version", "0.9.2", "-Root", $engines)
    Check ($r.Code -eq 0 -and $r.Output -match "verified`t3`t0") "a fresh engine is fine: $($r.Output)"
    [IO.File]::WriteAllText((Join-Path $here "built.txt"), "x")
    [IO.File]::WriteAllText((Join-Path $here "VERSION"), "0.0.0")
    Remove-Item (Join-Path $here "tools/new_project.ps1")
    $r = Install @("verifyengine", "-Version", "0.9.2", "-Root", $engines)
    Check ($r.Code -eq 2 -and $r.Output -match "changed`tVERSION" -and $r.Output -match "missing`ttools/new_project.ps1" -and $r.Output -match "verified`t3`t2") "damage is found: $($r.Output)"
    $r = Install @("repairengine", "-Index", $index, "-Version", "0.9.2", "-Root", $engines)
    Check ($r.Code -eq 0 -and $r.Output -match "repaired`t2" -and [IO.File]::ReadAllText((Join-Path $here "VERSION")) -eq "0.9.2" -and (Test-Path (Join-Path $here "built.txt"))) "and repaired: $($r.Output)"
    Check ((Install @("verifyengine", "-Version", "0.9.2", "-Root", $engines)).Code -eq 0) "fine again"
    Check ((Install @("verifyengine", "-Version", "mine", "-Root", $engines)).Code -eq 1) "only installed engines"
    $env:MEALKIT_TEST_FREE_BYTES = "10"
    try { $r = Install @("engine", "-Index", $index, "-Version", "0.9.1", "-Root", $engines) } finally { $env:MEALKIT_TEST_FREE_BYTES = $null }
    Check ($r.Code -ne 0 -and $r.Output -match "Not enough disk space" -and -not (Test-Path (Join-Path $engines "0.9.1"))) "a full disk is said at once: $($r.Output)"

    $r = Install @("removeengine", "-Version", "0.9.2", "-Root", $engines)
    Check ($r.Code -eq 0 -and @(Get-ChildItem $engines -Force).Count -eq 1) "the engine is gone: $($r.Output)"

    # Signed by the engine's release_index.ps1 (when a checkout is beside this one), or as it does it
    $rsa = if ($PSVersionTable.PSVersion.Major -ge 6) { [Security.Cryptography.RSA]::Create() } else { New-Object Security.Cryptography.RSACng }
    $rsa.KeySize = 2048
    $public = $rsa.ExportParameters($false)
    $text = [IO.File]::ReadAllText($index).Replace("`r`n", "`n")
    $signature = [Convert]::ToBase64String($rsa.SignData([Text.Encoding]::UTF8.GetBytes($text), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1))
    $signed = $text.Insert($text.IndexOf("`n") + 1, "  `"signature`": `"$signature`",`n")
    $env:MEALKIT_INDEX_TEST_KEY = "$([Convert]::ToBase64String($public.Modulus)):$([Convert]::ToBase64String($public.Exponent))"
    try {
        [IO.File]::WriteAllText($index, $text)
        Check ((Install @("list", "-Index", $index)).Code -ne 0) "an index without a signature is refused"
        [IO.File]::WriteAllText($index, $signed)
        $r = Install @("list", "-Index", $index)
        Check ($r.Code -eq 0 -and $r.Output -match "MkTest") "a signed one is read: $($r.Output)"
        [IO.File]::WriteAllText($index, $signed.Replace("1.1.0", "1.1.9"))
        Check ((Install @("list", "-Index", $index)).Code -ne 0) "a changed one is refused"
    } finally { $env:MEALKIT_INDEX_TEST_KEY = $null }

    # The Manager's own update: got ready first, put in place later. The made-up Manager only says its version
    function Manager-Exe([string]$file, [string]$version) {
        if ($onLinux) { [IO.File]::WriteAllText($file, "#!/bin/sh`necho MkManager $version`n"); & chmod +x $file; return }
        # Windows PowerShell's own compiler; a program can't be made twice in one process under the same type name
        $type = "M" + [Guid]::NewGuid().ToString("N")
        $code = 'public class TYPE { public static void Main(string[] a) { if (a.Length > 0 && a[0] == "--wait") System.Threading.Thread.Sleep(60000); System.Console.WriteLine("MkManager VERSION"); } }'
        Add-Type -OutputType ConsoleApplication -OutputAssembly $file -TypeDefinition $code.Replace("TYPE", $type).Replace("VERSION", $version)
    }
    function Manager-Package([string]$version, [string]$says) {
        $folder = Join-Path $root "package-$version-$says"
        New-Item -ItemType Directory -Force (Join-Path $folder "strings") | Out-Null
        Manager-Exe (Join-Path $folder $exeName) $says
        foreach ($name in "strings/ko.txt", "LICENSE", "SETUP") { [IO.File]::WriteAllText((Join-Path $folder $name), $version) }
        $zip = "$folder.zip"
        [IO.Compression.ZipFile]::CreateFromDirectory($folder, $zip)
        return Entry $zip $version
    }
    function Manager-Index($entry, $previewEntry) {
        $data = @{ format = 1; manager = @($entry); engines = @(); tools = @(); preview = @{ manager = @($previewEntry | Where-Object { $_ }) } }
        [IO.File]::WriteAllText($index, ($data | ConvertTo-Json -Depth 6))
    }
    function Said { return (& (Join-Path $manager $exeName) --version | Out-String).Trim() }
    $exeName = if ($onLinux) { "MkManager" } else { "MkManager.exe" }
    $manager = Join-Path $root "manager"
    $ready = Join-Path $manager ".update/ready.txt"
    $korean = Join-Path $manager "strings/ko.txt"
    $env:MEALKIT_UNINSTALL_KEY = "MkManager-versions-test"
    New-Item -ItemType Directory (Join-Path $manager "strings") | Out-Null
    Manager-Exe (Join-Path $manager $exeName) "1.0.0"
    [IO.File]::WriteAllText($korean, "1.0.0")
    $new = Manager-Package "1.1.0" "1.1.0"
    Manager-Index $new (Manager-Package "1.2.0" "1.2.0")
    Check ((Install @("apply", "-To", $manager)).Code -eq 1) "nothing to apply yet"
    $r = Install @("stage", "-Index", $index, "-To", $manager)
    Check ($r.Code -eq 0 -and $r.Output -match "staged`t1\.1\.0" -and [IO.File]::ReadAllText($ready) -eq "version 1.1.0`npreview 0`n") "ready for later: $($r.Output)"
    Check ((Said) -eq "MkManager 1.0.0" -and [IO.File]::ReadAllText($korean) -eq "1.0.0") "and nothing replaced"
    # Another open Manager keeps it waiting
    $other = if ($onLinux) { Copy-Item /bin/sleep (Join-Path $manager "sleep"); Start-Process (Join-Path $manager "sleep") 60 -PassThru } # keeps its name: newer systems have one program for all of coreutils
             else { Start-Process (Join-Path $manager $exeName) "--wait" -PassThru -WindowStyle Hidden }
    try {
        $r = Install @("apply", "-To", $manager, "-CallerPid", $PID)
        Check (-not $other.HasExited) "the other program ran all the time"
    } finally { if (-not $other.HasExited) { $other.Kill() }; [void]$other.WaitForExit(5000) }
    Check ($r.Code -eq 3 -and (Said) -eq "MkManager 1.0.0" -and (Test-Path $ready)) "it waits for the other Manager: $($r.Output)"
    # A file that can't be replaced: everything is as before
    Move-Item (Join-Path $manager "strings") (Join-Path $root "strings-kept"); [IO.File]::WriteAllText((Join-Path $manager "strings"), "a file where a folder goes")
    $r = Install @("apply", "-To", $manager)
    Check ($r.Code -eq 1 -and (Said) -eq "MkManager 1.0.0" -and (Test-Path $ready) -and -not (Test-Path (Join-Path $manager "$exeName.new"))) "a failed swap keeps the old one: $($r.Output)"
    Remove-Item -Force (Join-Path $manager "strings"); Move-Item (Join-Path $root "strings-kept") (Join-Path $manager "strings")
    # Cut off in the middle: the old one still starts, and the next try goes through
    [IO.File]::WriteAllText($korean, "1.1.0"); [IO.File]::WriteAllText((Join-Path $manager "$exeName.new"), "half")
    $r = Install @("apply", "-To", $manager, "-CallerPid", $PID)
    Check ($r.Code -eq 0 -and $r.Output -match "updated`t1\.1\.0" -and (Said) -eq "MkManager 1.1.0") "in place: $($r.Output)"
    Check ([IO.File]::ReadAllText($korean) -eq "1.1.0" -and -not (Test-Path (Join-Path $manager ".update")) -and -not (Test-Path (Join-Path $manager "SETUP"))) "with its files, and nothing waits any more"
    $r = Install @("stage", "-Index", $index, "-To", $manager, "-Preview")
    Check ($r.Code -eq 0 -and [IO.File]::ReadAllText($ready) -eq "version 1.2.0`npreview 1`n") "a preview is marked: $($r.Output)"
    # A package that is another version than the index says (or doesn't start) is never put in place
    Manager-Index (Manager-Package "1.3.0" "1.1.0") $null
    $r = Install @("stage", "-Index", $index, "-To", $manager)
    Check ($r.Code -eq 4 -and -not (Test-Path (Join-Path $manager ".update")) -and -not (Test-Path (Join-Path $manager ".downloads"))) "one that doesn't run here: $($r.Output)"
    # Both halves at once: [Update and Restart]
    Manager-Index (Manager-Package "1.4.0" "1.4.0") $null
    $r = Install @("update", "-Index", $index, "-To", $manager)
    Check ($r.Code -eq 0 -and $r.Output -match "updated`t1\.4\.0" -and (Said) -eq "MkManager 1.4.0") "at once: $($r.Output)"

    # Release notes
    $notes = Join-Path $root "user/notes/v1-notes.md"
    [IO.File]::WriteAllText((Join-Path $root "notes.md"), "# New")
    $r = Install @("notes", "-From", (Join-Path $root "notes.md"), "-Out", $notes)
    Check ($r.Code -eq 0 -and [IO.File]::ReadAllText($notes) -eq "# New") "release notes: $($r.Output)"
    Check ((Install @("notes", "-From", (Join-Path $root "none.md"), "-Out", "$notes.2")).Code -ne 0 -and -not (Test-Path "$notes.2*")) "missing notes leave nothing"

    # A project in one file: with its history, without builds
    $game = Join-Path $root "games/Game"
    foreach ($file in "mealkit.project", "assets/a.txt", "assets/build/b.txt", ".git/HEAD", "build/x.o", "export/g.exe", ".upgrade_backup/1/old") {
        New-Item -ItemType Directory -Force (Split-Path (Join-Path $game $file) -Parent) | Out-Null
        [IO.File]::WriteAllText((Join-Path $game $file), "name Game")
    }
    $zip = Join-Path $root "kept/Game.zip"
    $r = Install @("archive", "-From", $game, "-Out", $zip)
    Check ($r.Code -eq 0 -and $r.Output -match "archived`t") "packed: $($r.Output)"
    if (Test-Path $zip) {
        $archive = [IO.Compression.ZipFile]::OpenRead($zip)
        $names = ($archive.Entries | ForEach-Object { $_.FullName } | Sort-Object) -join " "
        $archive.Dispose()
        Check ((@($names -split " ") | Sort-Object) -join " " -eq ((@("Game/.git/HEAD", "Game/assets/a.txt", "Game/assets/build/b.txt", "Game/mealkit.project") | Sort-Object) -join " ")) "what is in it: $names"
    }
    Check ((Install @("archive", "-From", $game, "-Out", $zip)).Code -ne 0) "an archive is never overwritten"

    if ($onLinux -and (Get-Command unzip -ErrorAction SilentlyContinue)) {
        # Android: Google's list with a preview, an older and a Windows package to pass over; a JDK behind /latest
        $www = Join-Path $root "www"
        New-Item -ItemType Directory $www | Out-Null
        function Package([string]$path, [string]$file, [string]$inside, [string]$os = "") {
            $made = New-Zip $file @{ $inside = "x" }
            Move-Item $made $www
            $sum = [BitConverter]::ToString([Security.Cryptography.SHA1]::Create().ComputeHash([IO.File]::ReadAllBytes((Join-Path $www $file)))).Replace("-", "").ToLower()
            $host_ = if ($os) { "<host-os>$os</host-os>" } else { "" }
            return "<remotePackage path=`"$path`"><channelRef ref=`"channel-0`"/><archives><archive><complete><size>$((Get-Item (Join-Path $www $file)).Length)</size><checksum type=`"sha1`">$sum</checksum><url>$file</url></complete>$host_</archive></archives></remotePackage>"
        }
        $list = "<?xml version=`"1.0`"?><s:sdk-repository xmlns:s=`"x`"><channel id=`"channel-0`">stable</channel>" +
            (Package "ndk;29.0.1" "ndk29.zip" "old/build/cmake/android.toolchain.cmake" "linux") +
            (Package "ndk;30.0.1" "ndk30.zip" "android-ndk/build/cmake/android.toolchain.cmake" "linux") +
            (Package "ndk;31.0.0-rc1" "ndk31.zip" "new/x" "linux") + (Package "ndk;32.0.0" "ndk32.zip" "win/x" "windows") +
            (Package "build-tools;36.0.0" "bt.zip" "android-16/aapt2" "linux") + (Package "platforms;android-36" "pf.zip" "android-36/android.jar") + "</s:sdk-repository>"
        [IO.File]::WriteAllText((Join-Path $www "repository2-3.xml"), $list)
        New-Item -ItemType Directory (Join-Path $root "jdk/jdk-21.0.13+9/bin") | Out-Null
        [IO.File]::WriteAllText((Join-Path $root "jdk/jdk-21.0.13+9/bin/javac"), "")
        $jdk = "OpenJDK21U-jdk_x64_linux_hotspot_21.0.13_9.tar.gz"
        & tar -czf (Join-Path $www $jdk) -C (Join-Path $root "jdk") "jdk-21.0.13+9"
        $sum = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes((Join-Path $www $jdk)))).Replace("-", "").ToLower()
        [IO.File]::WriteAllText((Join-Path $www "$jdk.sha256.txt"), "$sum  $jdk`n")

        $free = New-Object Net.Sockets.TcpListener([Net.IPAddress]::Loopback, 0)
        $free.Start(); $port = $free.LocalEndpoint.Port; $free.Stop()
        $listener = New-Object Net.HttpListener
        $listener.Prefixes.Add("http://localhost:$port/")
        $listener.Start()
        $server = [PowerShell]::Create().AddScript({
            param($listener, $www)
            while ($listener.IsListening) {
                try { $context = $listener.GetContext() } catch { break }
                try {
                    $path = $context.Request.Url.AbsolutePath
                    $file = Join-Path $www ($path -split "/")[-1]
                    if ($path -eq "/releases/latest") { $context.Response.Redirect("/releases/tag/jdk-21.0.13%2B9") }
                    elseif ($path -like "/releases/tag/*") { $context.Response.StatusCode = 200 }
                    elseif (Test-Path $file) { $bytes = [IO.File]::ReadAllBytes($file); $context.Response.ContentLength64 = $bytes.Length; $context.Response.OutputStream.Write($bytes, 0, $bytes.Length) }
                    else { $context.Response.StatusCode = 404 }
                    $context.Response.Close()
                } catch { try { $context.Response.Abort() } catch {} }
            }
        }).AddArgument($listener).AddArgument($www)
        [void]$server.BeginInvoke()
        $saved = @{}
        foreach ($name in "HOME", "ANDROID_HOME", "ANDROID_NDK_HOME", "JAVA_HOME") { $saved[$name] = [Environment]::GetEnvironmentVariable($name); [Environment]::SetEnvironmentVariable($name, $null) }
        try {
            $env:HOME = Join-Path $root "home"
            New-Item -ItemType Directory $env:HOME | Out-Null
            $env:MEALKIT_ANDROID_REPOSITORY = "http://localhost:$port/android"; $env:MEALKIT_JDK_SOURCE = "http://localhost:$port/releases"
            Check ((Install @("setup", "-Name", "android")).Output -match "license") "nothing without agreeing to the license"
            $r = Install @("setup", "-Name", "android", "-AcceptLicense")
            Check ($r.Code -eq 0) "the Android tools: $($r.Output)"
            $made = Join-Path $env:HOME ".local/share/MealKit/tools"
            Check ((Test-Path "$made/android-sdk/ndk/30.0.1/build") -and @(Get-ChildItem "$made/android-sdk/ndk").Count -eq 1 -and (Test-Path "$made/android-sdk/build-tools/36.0.0/aapt2")) "the newest stable ones"
            Check ((Test-Path "$made/android-sdk/platforms/android-36/android.jar") -and (Test-Path "$made/jdk/bin/javac")) "the platform and the JDK"
            $r = Install @("check")
            Check ($r.Output -match "android`tok") "and the check finds them: $($r.Output)"
        } finally {
            foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
            $env:MEALKIT_ANDROID_REPOSITORY = $null; $env:MEALKIT_JDK_SOURCE = $null
            $listener.Stop(); $server.Stop()
        }
    }
} finally {
    if (-not $onLinux) { Remove-Item "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\MkManager-versions-test" -Recurse -Force -ErrorAction SilentlyContinue }
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
if ($script:failed) { Write-Host "FAILED ($script:failed)"; exit 1 }
Write-Host "PASS"
exit 0
