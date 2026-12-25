#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Installer,
    [ValidateRange(5,900)][int]$SoakSeconds = 120,
    [switch]$DesktopShortcut
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$installerPath = (Resolve-Path -LiteralPath $Installer).Path
$packageDir = Split-Path -Parent $installerPath
$id = [guid]::NewGuid().ToString('N').Substring(0, 8)
$run = (New-Item -ItemType Directory -Path (Join-Path $packageDir "verification-$id")).FullName
$installPath = Join-Path $run 'installed'
$registryKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\OUC Radar Workbench'
$productKey = 'HKCU:\Software\OUC Radar Lab\Workbench'
$startMenu = [Environment]::GetFolderPath('Programs')
$shell = New-Object -ComObject WScript.Shell
$shortcutName = -join (0x96F7,0x8FBE,0x76D1,0x6D4B,0x5DE5,0x4F5C,0x53F0 | ForEach-Object { [char]$_ })
$shortcutPath = Join-Path $startMenu "$shortcutName\$shortcutName.lnk"
$desktopPath = Join-Path ([Environment]::GetFolderPath('DesktopDirectory')) "$shortcutName.lnk"
$existingDesktop = Test-Path -LiteralPath $desktopPath
if ($existingDesktop -and $DesktopShortcut) { throw 'Desktop test needs a free shortcut path.' }
'Install validation with only Windows system directories in PATH' | Set-Content -LiteralPath (Join-Path $run 'summary.txt')
if ((Test-Path -LiteralPath $registryKey) -or (Test-Path -LiteralPath $productKey) -or
    (Test-Path -LiteralPath $shortcutPath)) { throw 'An existing installation is registered for this Windows user.' }

function Note([string]$message) {
    $message | Add-Content -LiteralPath (Join-Path $run 'summary.txt')
    Write-Output $message
}

function Confirm-Exit($process, [int]$waitMs, [string]$label) {
    $null = $process.Handle
    if (!$process.WaitForExit($waitMs)) { throw "$label exceeded its wait time." }
    if ($process.ExitCode -ne 0) { throw "$label exited with code $($process.ExitCode)." }
}

$processEnvironment = @{}
foreach ($name in @('PATH','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QT_QPA_PLATFORM','CONDA_PREFIX')) {
    $processEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    [Environment]::SetEnvironmentVariable($name, $null, 'Process')
}
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_QPA_PLATFORM = 'windows'
$installedByTest = $false
try {
    $setupArgs = @('/S')
    if ($DesktopShortcut) { $setupArgs += '/DESKTOP' }
    $setupArgs += "/D=$installPath" # NSIS requires /D last.
    $setup = Start-Process -FilePath $installerPath -ArgumentList $setupArgs -WindowStyle Hidden -PassThru
    Confirm-Exit $setup 90000 'NSIS install'
    $registration = Get-ItemProperty -LiteralPath $registryKey
    if ($registration.InstallLocation -ne $installPath) { throw 'Installed path differs from the isolated test path.' }
    $installedByTest = $true
    $center = Join-Path $installPath 'CommandCenter.exe'
    $simulator = Join-Path $installPath 'RadarSimulator.exe'
    $shortcut = $shell.CreateShortcut($shortcutPath)
    if (!(Test-Path -LiteralPath $shortcutPath -PathType Leaf) -or $shortcut.TargetPath -ne $center) {
        throw 'Start menu shortcut did not resolve to the installed executable.'
    }
    Note "PASS install, app registration, and Start menu target ($($registration.DisplayVersion))"
    if ($DesktopShortcut) {
        if (!(Test-Path -LiteralPath $desktopPath -PathType Leaf) -or
            $shell.CreateShortcut($desktopPath).TargetPath -ne $center) {
            throw 'Requested desktop shortcut did not resolve to the installed executable.'
        }
        Note 'PASS opt-in desktop shortcut target'
    } elseif ((Test-Path -LiteralPath $desktopPath) -ne $existingDesktop) {
        throw 'Default installation changed desktop shortcut presence.'
    } else {
        Note 'PASS default install kept desktop shortcut presence unchanged'
    }
    foreach ($exe in @($installerPath, $center, $simulator)) {
        $version = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe)
        if ($version.ProductVersion -ne $registration.DisplayVersion -or
            $version.FileVersion -ne $registration.DisplayVersion) {
            throw "Wrong version in $exe ($($version.FileVersion) / $($version.ProductVersion))."
        }
    }
    if (!(Test-Path -LiteralPath (Join-Path $installPath 'licenses/vc14_runtime') -PathType Container)) {
        throw 'Missing VC++ runtime license directory.'
    }
    Note 'PASS setup and installed executable versions, VC++ runtime notices'

    $radar = [Net.Sockets.UdpClient]::new(0)
    $monitor = [Net.Sockets.UdpClient]::new(0)
    $ports = @('--radar-port', $radar.Client.LocalEndPoint.Port, '--center-port', $monitor.Client.LocalEndPoint.Port)
    $radar.Dispose()
    $monitor.Dispose()
    foreach ($seconds in @($SoakSeconds, 3)) {
        $name = if ($seconds -eq $SoakSeconds) { 'soak' } else { 'restart' }
        $centerOut = Join-Path $run "$name-center.txt"
        $centerErr = Join-Path $run "$name-center-error.txt"
        $radarOut = Join-Path $run "$name-radar.txt"
        $radarErr = Join-Path $run "$name-radar-error.txt"
        $image = Join-Path $run "$name.png"
        $radarProcess = $null
        $centerProcess = $null
        try {
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $centerArgs = @{FilePath=$shortcut.TargetPath; WindowStyle='Hidden'; PassThru=$true
                ArgumentList=($ports + @('--allow-multiple', '--exit-after-ms', ($seconds * 1000 + 10000), '--screenshot', ('"{0}"' -f $image)))
                RedirectStandardOutput=$centerOut; RedirectStandardError=$centerErr}
            $centerProcess = Start-Process @centerArgs
            $null = $centerProcess.Handle
            $receiverReady = $false
            while (!$centerProcess.HasExited -and $watch.ElapsedMilliseconds -lt 30000) {
                if ((Test-Path -LiteralPath $centerOut) -and
                    (Get-Content -LiteralPath $centerOut -Raw) -match '(?m)^RECEIVER_READY \d+') {
                    $receiverReady = $true
                    break
                }
                Start-Sleep -Milliseconds 40
            }
            if (!$receiverReady) { throw "Installed CommandCenter failed to bind its UDP receiver in $name." }
            # The application's exit timer starts after the window is constructed.
            # Separate cold-start latency from the UDP sample window and retain both.
            $readyMs = $watch.ElapsedMilliseconds
            Note "RECEIVER_READY after $readyMs ms ($name)"
            foreach ($dependency in @('MSVCP140.dll', 'VCRUNTIME140.dll', 'Qt6Core.dll', 'Qt6Widgets.dll')) {
                $loaded = @($centerProcess.Modules | Where-Object { $_.ModuleName -ieq $dependency })
                if ($loaded.Count -ne 1 -or $loaded[0].FileName -ine (Join-Path $installPath $dependency)) {
                    throw "Application did not load the packaged copy of $dependency in $name."
                }
            }
            Note "PASS app-local MSVC and Qt libraries ($name)"
            $radarArgs = @{FilePath=$simulator; WindowStyle='Hidden'; PassThru=$true
                ArgumentList=($ports + @('--exit-after-ms', ($seconds * 1000)))
                RedirectStandardOutput=$radarOut; RedirectStandardError=$radarErr}
            $radarProcess = Start-Process @radarArgs
            $null = $radarProcess.Handle
            $sampleClock = [Diagnostics.Stopwatch]::StartNew()
            $samples = Join-Path $run "$name-resources.csv"
            while (!$centerProcess.HasExited -and $sampleClock.Elapsed.TotalSeconds -lt $seconds + 30) {
                $measurements = foreach ($owned in @($centerProcess, $radarProcess)) {
                    $owned.Refresh()
                    if (!$owned.HasExited) {
                        [pscustomobject]@{
                            ElapsedMs = $watch.ElapsedMilliseconds
                            Process = $owned.ProcessName
                            WorkingSetBytes = $owned.WorkingSet64
                            PrivateBytes = $owned.PrivateMemorySize64
                            Handles = $owned.HandleCount
                        }
                    }
                }
                if ($measurements) {
                    $measurements | Export-Csv -LiteralPath $samples -Append -NoTypeInformation -Encoding UTF8
                }
                [void]$centerProcess.WaitForExit(10000)
            }
            Confirm-Exit $centerProcess 1000 'Installed CommandCenter'
            $elapsed = $watch.Elapsed.TotalSeconds
            $centerStatus = Get-Content -LiteralPath $centerOut -Raw
            $span = if ($centerStatus -match '(?m)^STATUS_SPAN_MS (\d+)') { [long]$Matches[1] } else { 0 }
            if ($elapsed -lt $seconds -or $centerStatus -notmatch 'STATUS_RECEIVED 1' -or
                $span -lt ($seconds - 1) * 1000) {
                Note ('FAIL installed CommandCenter {0}, elapsed {1:F2} s, exit code {2}, UDP receipt missing or duration too short' -f $name, $elapsed, $centerProcess.ExitCode)
                throw "Installed CommandCenter did not complete the timed UDP check in $name."
            }
            Confirm-Exit $radarProcess 15000 'Installed RadarSimulator'
            if (!(Test-Path -LiteralPath $image -PathType Leaf) -or
                (Get-Content -LiteralPath $radarOut -Raw) -notmatch '(?m)^READY ' -or
                (Get-Item -LiteralPath $centerErr).Length -gt 0 -or (Get-Item -LiteralPath $radarErr).Length -gt 0) {
                throw "Installed applications did not confirm UDP readiness in $name."
            }
            Note ('PASS installed apps {0}, elapsed {1:F2} s, UDP status span {2} ms, both exit=0' -f $name, $elapsed, $span)
        } finally {
            foreach ($owned in @($centerProcess, $radarProcess)) {
                if ($owned -and !$owned.HasExited) { $owned.Kill(); $owned.WaitForExit() }
            }
        }
    }
} finally {
    try {
        if ($installedByTest) {
            $uninstall = Start-Process -FilePath (Join-Path $installPath 'Uninstall.exe') -ArgumentList '/S' -WindowStyle Hidden -PassThru
            Confirm-Exit $uninstall 30000 'NSIS uninstall bootstrapper'
            $uninstallTimer = [Diagnostics.Stopwatch]::StartNew()
            while ((Test-Path -LiteralPath $installPath) -and $uninstallTimer.ElapsedMilliseconds -lt 10000) {
                Start-Sleep -Milliseconds 100
            }
            if ((Test-Path -LiteralPath $registryKey) -or
                (Test-Path -LiteralPath $productKey) -or
                ((Test-Path -LiteralPath $desktopPath) -ne $existingDesktop) -or
                (Test-Path -LiteralPath $shortcutPath) -or (Test-Path -LiteralPath $installPath)) {
                throw 'Uninstall did not remove the test installation, shortcut, and program registration.'
            }
            Note 'PASS isolated installation uninstalled'
        }
    } finally {
        foreach ($name in $processEnvironment.Keys) {
            [Environment]::SetEnvironmentVariable($name, $processEnvironment[$name], 'Process')
        }
    }
}
Write-Output $run
