#Requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('All', 'Env', 'A', 'B', 'C', 'D', 'E')]
    [string]$Module = 'All',
    [string]$CondaExe,
    [switch]$ShowWindow,
    [switch]$CleanBuild
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$runId = '{0:yyyyMMdd-HHmmss}-{1}-{2}' -f (Get-Date), $Module, ([guid]::NewGuid().ToString('N').Substring(0, 8))
$run = Join-Path $root "build/week1-verification/runs/$runId"
New-Item -ItemType Directory -Path $run | Out-Null
$summary = Join-Path $run 'summary.txt'
$initialEnv = @{}
Get-ChildItem Env: | ForEach-Object { $initialEnv[$_.Name] = $_.Value }
$buildLock = $null
$originalCodePage = $null
$status = 0

function Write-Summary([string]$Message) {
    Add-Content -LiteralPath $summary -Encoding UTF8 -Value $Message
    Write-Host $Message
}

function Invoke-Checked([string]$Name, [string]$Program, [string[]]$Arguments) {
    if (-not (Test-Path -LiteralPath $Program -PathType Leaf)) { throw "Executable missing for $Name - $Program" }
    $log = Join-Path $run "$Name.log"
    $command = (@($Program) + $Arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
    Set-Content -LiteralPath $log -Encoding UTF8 -Value "Command: $command"
    Write-Host "Running $Name"
    # Windows PowerShell represents native stderr as ErrorRecord objects.
    $ErrorActionPreference = 'Continue'
    $global:LASTEXITCODE = $null
    & $Program @Arguments 2>&1 | ForEach-Object {
        Add-Content -LiteralPath $log -Encoding UTF8 -Value $_.ToString()
        Write-Host $_.ToString()
    }
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($null -eq $code) { throw "$Name did not start. See $log" }
    if ($code -ne 0) { throw "$Name failed (exit $code). See $log" }
    Write-Summary "PASS $Name ($Name.log)"
}

function Initialize-Conda {
    $profiles = @($env:USERPROFILE, [Environment]::GetFolderPath('UserProfile')) | Select-Object -Unique
    $prefixes = @(foreach ($profilePath in $profiles) {
        $registered = Join-Path $profilePath '.conda/environments.txt'
        if (-not (Test-Path -LiteralPath $registered)) { continue }
        Get-Content -LiteralPath $registered -Encoding UTF8 | Where-Object {
            $_ -and (Split-Path -Leaf $_) -eq 'drone-experiment' -and
            (Test-Path -LiteralPath (Join-Path $_ 'conda-meta'))
        }
    })
    $prefixes = @($prefixes | Select-Object -Unique)
    $candidates = @($CondaExe)
    if (-not $CondaExe) {
        $command = Get-Command conda.exe -CommandType Application -ErrorAction SilentlyContinue
        $candidates += $env:CONDA_EXE
        if ($command) { $candidates += $command.Source }
        foreach ($prefix in $prefixes) {
            $candidates += Join-Path (Split-Path -Parent (Split-Path -Parent $prefix)) 'Scripts/conda.exe'
        }
    }
    $conda = $candidates | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } |
        Select-Object -First 1
    if (-not $conda) {
        throw 'Conda was not found. Open a Conda PowerShell prompt or supply -CondaExe.'
    }
    $target = 'drone-experiment'
    if ($prefixes.Count -eq 1) { $target = $prefixes[0] }
    $activation = & $conda shell.powershell activate $target | Out-String
    if ($LASTEXITCODE -ne 0 -or -not $activation.Trim()) {
        throw 'Conda activation failed. Create the environment with conda env create -f environment.yml.'
    }
    Invoke-Expression $activation
    if (-not $env:CONDA_PREFIX -or (Split-Path -Leaf $env:CONDA_PREFIX) -ne 'drone-experiment') {
        throw 'Conda did not activate the drone-experiment environment.'
    }
    Write-Summary "Conda prefix: $env:CONDA_PREFIX"
}

function Initialize-MSVC {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) { throw 'vswhere.exe is missing. Install VS 2022 C++ Build Tools.' }
    $vsArgs = @('-latest', '-version', '[17.0,18.0)', '-products', '*',
        '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath')
    $vs = & $vswhere @vsArgs
    if ($LASTEXITCODE -ne 0 -or -not $vs) { throw 'VS 2022 with the x64 C++ workload was not found.' }
    $vcvars = Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
    if (-not (Test-Path -LiteralPath $vcvars)) { throw "vcvars64.bat missing from $vs" }

    # Import the child CMD environment into this PowerShell process.
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $env:ComSpec
    $info.Arguments = '/d /u /s /c "call "%WEEK1_VCVARS%" >nul && set"'
    $info.EnvironmentVariables['WEEK1_VCVARS'] = $vcvars
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = [Text.Encoding]::Unicode
    $child = [Diagnostics.Process]::Start($info)
    try {
        $variables = $child.StandardOutput.ReadToEnd()
        $child.WaitForExit()
        if ($child.ExitCode -ne 0) { throw "vcvars64.bat failed (exit $($child.ExitCode))." }
    } finally {
        $child.Dispose()
    }
    foreach ($line in ($variables -split '\r?\n')) {
        if ($line -match '^([^=]+)=(.*)$' -and $Matches[1] -ne 'WEEK1_VCVARS') {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
        }
    }
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or -not $env:VCToolsInstallDir -or -not $env:INCLUDE -or -not $env:LIB) {
        throw 'vcvars64 did not initialize the x64 MSVC INCLUDE, LIB and PATH.'
    }
    $script:compiler = Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
    if (-not (Test-Path -LiteralPath $compiler)) { throw "MSVC x64 compiler missing: $compiler" }
    $sdkRoots = @($env:WindowsSdkDir)
    foreach ($key in @('HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots',
                       'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots')) {
        $sdkRoots += Get-ItemPropertyValue -Path $key -Name KitsRoot10 -ErrorAction SilentlyContinue
    }
    foreach ($sdk in ($sdkRoots | Where-Object { $_ } | Select-Object -Unique)) {
        $versions = @(Get-ChildItem -LiteralPath (Join-Path $sdk 'Include') -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^10\.\d+\.\d+\.\d+$' } | Sort-Object { [version]$_.Name } -Descending)
        if ($env:WindowsSDKVersion) {
            $preferred = $env:WindowsSDKVersion.TrimEnd('\')
            $versions = @($versions | Where-Object Name -eq $preferred) + @($versions | Where-Object Name -ne $preferred)
        }
        foreach ($version in $versions) {
            $sdkBin = Join-Path $sdk "bin/$($version.Name)/x64"
            $sdkLib = Join-Path $sdk "Lib/$($version.Name)"
            $required = @(
                (Join-Path $version.FullName 'um/Windows.h')
                (Join-Path $version.FullName 'ucrt/stdio.h')
                (Join-Path $sdkLib 'um/x64/kernel32.lib')
                (Join-Path $sdkLib 'ucrt/x64/ucrt.lib')
                (Join-Path $sdkBin 'rc.exe')
                (Join-Path $sdkBin 'mt.exe')
            )
            if ($required | Where-Object { -not (Test-Path -LiteralPath $_) }) { continue }
            $includes = @('ucrt', 'shared', 'um', 'winrt', 'cppwinrt' |
                ForEach-Object { Join-Path $version.FullName $_ } |
                Where-Object { Test-Path -LiteralPath $_ -PathType Container })
            $env:INCLUDE = ($includes + $env:INCLUDE) -join ';'
            $env:LIB = ((Join-Path $sdkLib 'ucrt/x64'), (Join-Path $sdkLib 'um/x64'), $env:LIB) -join ';'
            $env:Path = "$sdkBin;$env:Path"
            $script:sdkIdentity = "$sdk $($version.Name)"
            Write-Summary "Visual Studio: $vs"
            Write-Summary "MSVC x64: $((Get-Item -LiteralPath $compiler).VersionInfo.FileVersion)"
            Write-Summary "Windows SDK: $sdkIdentity"
            return
        }
    }
    throw 'No complete Windows SDK x64 installation was found (headers, libraries, rc.exe and mt.exe required).'
}

function Build-Week1 {
    $script:cmake = Join-Path $env:CONDA_PREFIX 'Library/bin/cmake.exe'
    $script:ctest = Join-Path $env:CONDA_PREFIX 'Library/bin/ctest.exe'
    $ninja = Join-Path $env:CONDA_PREFIX 'Library/bin/ninja.exe'
    $qtPrefix = Join-Path $env:CONDA_PREFIX 'Library'
    $qtPackage = @(Get-ChildItem -LiteralPath (Join-Path $env:CONDA_PREFIX 'conda-meta') -Filter 'qt6-main-6.12.0-*.json')
    if ($qtPackage.Count -ne 1) { throw 'The environment must contain conda-forge qt6-main 6.12.0.' }
    foreach ($program in @($cmake, $ctest, $ninja, (Join-Path $qtPrefix 'bin/Qt6Core.dll'))) {
        if (-not (Test-Path -LiteralPath $program -PathType Leaf)) { throw "Missing tool or runtime: $program" }
    }
    Write-Summary "Qt package: $($qtPackage[0].BaseName)"
    Invoke-Checked cmake-version $cmake @('--version')
    Invoke-Checked ninja-version $ninja @('--version')
    if ((Get-Content -Raw -LiteralPath (Join-Path $run 'cmake-version.log')) -notmatch '(?m)^cmake version 4\.4\.5\s*$' -or
        (Get-Content -Raw -LiteralPath (Join-Path $run 'ninja-version.log')) -notmatch '(?m)^1\.13\.2\s*$') {
        throw 'The environment must use CMake 4.4.5 and Ninja 1.13.2.'
    }

    # Separate toolchains have separate caches. Ninja handles source and CMake changes.
    $identity = "$root|${compiler}|$((Get-Item -LiteralPath $compiler).VersionInfo.FileVersion)|$sdkIdentity|$qtPrefix|$($qtPackage[0].BaseName)|cp65001"
    $hash = [Security.Cryptography.SHA256]::Create()
    try {
        $key = [BitConverter]::ToString($hash.ComputeHash([Text.Encoding]::UTF8.GetBytes($identity))).Replace('-', '').Substring(0, 12)
    } finally {
        $hash.Dispose()
    }
    $script:build = Join-Path $root "build/week1-verification/msvc-x64-$key"
    if ($CleanBuild) {
        $script:build = Join-Path $root "build/clean-$($runId.Substring($runId.Length - 8))"
    }
    New-Item -ItemType Directory -Path $build -Force | Out-Null
    try {
        $script:buildLock = [IO.File]::Open((Join-Path $build '.verify.lock'), 'OpenOrCreate', 'Write', 'None')
    } catch [IO.IOException] {
        throw "Cannot lock $build. Close another verification run using this build directory and retry."
    }
    Write-Summary "Build: $build"
    if (-not (Test-Path -LiteralPath (Join-Path $build 'build.ninja') -PathType Leaf)) {
        Invoke-Checked configure $cmake @('-S', $root, '-B', $build, '-G', 'Ninja',
            '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=ON', "-DCMAKE_CXX_COMPILER:FILEPATH=$compiler",
            "-DCMAKE_MAKE_PROGRAM:FILEPATH=$ninja", "-DCMAKE_PREFIX_PATH:PATH=$qtPrefix")
    }
    $targets = @{
        Env = @('qt_env_check')
        A = @('a2_tests', 'a2_experiments')
        B = @('protocol_test', 'network_test', 'service_test', 'service_signal_test', 'radar_loopback_demo')
        C = @('coordinates_test')
        D = @('ppi_geometry_test', 'ppi_demo', 'radar_ui_adapter')
    }
    $arguments = @('--build', $build, '--parallel')
    if ($Module -ne 'All') { $arguments += @('--target') + $targets[$Module] }
    Invoke-Checked build $cmake $arguments
}

function Test-Week1 {
    $filter = @{
        A = '^a2\.'
        B = '^(protocol_unit|network_integration|service_integration|service_signal_lifecycle|loopback_demo_(10|50)hz)$'
        C = '^coordinates_unit$'
        D = '^ppi_geometry$'
    }
    $selection = @('--test-dir', $build)
    if ($Module -ne 'All') { $selection += @('-R', $filter[$Module]) }
    Invoke-Checked ctest-list $ctest ($selection + @('-N'))
    $rounds = 1
    if ($Module -eq 'All') { $rounds = 4 }
    foreach ($round in 1..$rounds) {
        Invoke-Checked "ctest-round-$round" $ctest ($selection + @('--no-tests=error', '--timeout', '60', '--output-on-failure'))
    }
}

function Test-Experiment {
    $output = Join-Path $run 'a2'
    Invoke-Checked a2-experiment (Join-Path $build 'tools/threat_assessment_check/a2_experiments.exe') @($output)
    $history = Join-Path $root 'docs/algorithm/results'
    Invoke-Checked a2-compare (Get-Process -Id $PID).Path @('-NoProfile', '-File',
        (Join-Path $root 'tools/threat_assessment_check/compare_rounds.ps1'),
        '-RoundOneScores', (Join-Path $history 'scores.csv'), '-RoundTwoScores', (Join-Path $output 'scores.csv'),
        '-OutputCsv', (Join-Path $output 'comparison.csv'))
    foreach ($file in @('scores.csv', 'summary.csv', 'comparison.csv')) {
        $new = Join-Path $output $file
        $reference = Join-Path $history "round-2/$file"
        $rows = @(Import-Csv -LiteralPath $new).Count
        $sha = (Get-FileHash -LiteralPath $new -Algorithm SHA256).Hash
        # Compare text so either Git line-ending configuration is acceptable.
        $expected = (Get-Content -Raw -LiteralPath $reference -Encoding UTF8) -replace '\r\n', [char]10
        $actual = (Get-Content -Raw -LiteralPath $new -Encoding UTF8) -replace '\r\n', [char]10
        if ($actual -cne $expected) { throw "A experiment differs from the round-2 baseline: $file." }
        Write-Summary "PASS A $file ($rows rows; SHA256 $sha; round-2 content matches)"
    }
}

function Test-Documents {
    $testing = Join-Path $root 'docs/testing'
    $plan = Get-Content -Raw -LiteralPath (Join-Path $testing 'test-plan.md') -Encoding UTF8
    $cases = Get-Content -Raw -LiteralPath (Join-Path $testing 'test-cases.md') -Encoding UTF8
    $matrix = Get-Content -Raw -LiteralPath (Join-Path $testing 'traceability-matrix.md') -Encoding UTF8
    $defects = Get-Content -Raw -LiteralPath (Join-Path $testing 'defect-log.md') -Encoding UTF8
    $regression = Get-Content -Raw -LiteralPath (Join-Path $testing 'regression-log.md') -Encoding UTF8
    $manualIds = @{}
    foreach ($name in @('manual-test-cases', 'feature-inventory')) {
        $text = Get-Content -LiteralPath (Join-Path $testing "$name.md") -Raw -Encoding UTF8
        $entries = @([regex]::Matches($text, '(?m)^\| ([A-Z]+-[0-9]{2}) \|.*$'))
        $manualIds[$name] = @($entries | ForEach-Object { $_.Groups[1].Value })
        if ($entries.Count -lt 36 -or ($manualIds[$name] | Group-Object | Where-Object Count -ne 1)) {
            throw "Missing or duplicate tests in $name."
        }
        foreach ($entry in $entries) {
            if ($entry.Value.Split('|').Count -ne 6 -or
                ($name -eq 'manual-test-cases' -and $entry.Value -notmatch '\| \*\*[^*]+\*\*')) {
                throw "Check four columns and manual title in $name for $($entry.Groups[1].Value)."
            }
        }
    }
    if (Compare-Object $manualIds['manual-test-cases'] $manualIds['feature-inventory']) {
        throw 'The offline test guide and feature inventory have different IDs.'
    }
    Write-Summary "PASS E offline guide: $($manualIds['manual-test-cases'].Count) unique IDs match inventory"
    $casePattern = '(?:PROT|NET|SIM|ALG|GRP|UI|CFG|QA)-\d{3}'
    $caseRows = [regex]::Matches($cases, "(?m)^\| ($casePattern) \|([^|]+)\|")
    $ids = @($caseRows | ForEach-Object { $_.Groups[1].Value })
    if ($ids.Count -lt 35 -or ($ids | Group-Object | Where-Object Count -ne 1)) {
        throw 'E detailed cases contain duplicate IDs or omit part of the 35-case baseline.'
    }
    $requirementsToCases = @{}
    foreach ($source in @{ R = 'docs/requirements/legacy-readme-requirements.md'; B = 'docs/requirements.md' }.GetEnumerator()) {
        $requirements = Get-Content -Raw -LiteralPath (Join-Path $root $source.Value) -Encoding UTF8
        $expected = @([regex]::Matches($requirements, '(?m)^\| (FR-\d{2}) \|') |
            ForEach-Object { "$($source.Key)-$($_.Groups[1].Value)" })
        $matrixRows = [regex]::Matches($matrix, "(?m)^\| ($($source.Key)-FR-\d{2}) \|[^|]+\|([^|]*$casePattern[^|]*)\|")
        $covered = @($matrixRows | ForEach-Object { $_.Groups[1].Value })
        if (-not $expected.Count -or (Compare-Object $expected $covered)) {
            throw "E traceability coverage differs from $($source.Value)."
        }
        foreach ($row in $matrixRows) {
            $links = @([regex]::Matches($row.Groups[2].Value, $casePattern) | ForEach-Object Value)
            # The matrix uses a compact range for the ten configuration cases.
            if ($links.Count -eq 2 -and $links[0] -eq 'CFG-001' -and $links[1] -eq 'CFG-010') {
                $links = @(1..10 | ForEach-Object { 'CFG-{0:D3}' -f $_ })
            }
            $requirementsToCases[$row.Groups[1].Value] = $links
        }
        Write-Summary "PASS E $($source.Key)-FR coverage: $($covered.Count) requirements"
    }
    foreach ($row in $caseRows) {
        $id = $row.Groups[1].Value
        $caseRequirements = @([regex]::Matches($row.Groups[2].Value, '[RB]-FR-\d{2}') | ForEach-Object Value)
        $matrixRequirements = @($requirementsToCases.Keys | Where-Object { $id -in $requirementsToCases[$_] })
        if (-not $caseRequirements.Count -or (Compare-Object $caseRequirements $matrixRequirements)) {
            throw "E mismatch between detailed case $id and the traceability matrix."
        }
    }
    foreach ($match in [regex]::Matches($plan + [char]10 + $matrix, $casePattern)) {
        if ($match.Value -notin $ids) { throw "E references undefined test case $($match.Value)." }
    }
    $protocol = Get-Content -Raw -LiteralPath (Join-Path $root 'docs/protocol-issues.md') -Encoding UTF8
    foreach ($match in [regex]::Matches($protocol, '(?m)^\| (P-\d{2}) \|')) {
        if ($matrix -notmatch "(?m)^\| $($match.Groups[1].Value)\b") {
            throw "E traceability omits protocol issue $($match.Groups[1].Value)."
        }
    }
    if ($defects -notmatch 'DEF-YYYYMMDD-NNN' -or $regression -notmatch 'REG-YYYYMMDD-NNN' -or
        $regression -notmatch '(?m)^\| REG-\d{8}-\d{3} \|[^\r\n]+\| (Passed|Failed|Blocked) \|[^|\r\n]+\|') {
        throw 'E defect/regression templates or a recorded regression with evidence are missing.'
    }
    Write-Summary "PASS E document checks ($($ids.Count) detailed case designs; system execution tracked separately)"
}

try {
    Write-Summary "Week 1 verification: $Module | $(Get-Date -Format o)"
    if ($ShowWindow -and $Module -notin @('Env', 'D')) { throw '-ShowWindow is available with Env or D.' }
    if ($Module -ne 'E') {
        Initialize-Conda
        Initialize-MSVC
        # CMake and Ninja must see the same bytes in localized MSVC /showIncludes output.
        $codePage = chcp.com | Out-String
        if ($LASTEXITCODE -ne 0 -or $codePage -notmatch '(\d+)\s*$') {
            throw 'Could not read the Windows console code page. Run from Windows PowerShell in a console.'
        }
        $originalCodePage = $Matches[1]
        Invoke-Checked code-page (Get-Command chcp.com -CommandType Application).Source @('65001')
        Build-Week1
        if ($Module -ne 'Env') { Test-Week1 }
    }
    if ($Module -in @('All', 'Env')) {
        $qt = Join-Path $build 'tools/qt_env_check/qt_env_check.exe'
        Invoke-Checked qt-check $qt @('--check', '-platform', 'windows')
        if ($ShowWindow) { Invoke-Checked qt-window $qt @('-platform', 'windows') }
    }
    if ($Module -in @('All', 'A')) { Test-Experiment }
    if ($Module -in @('All', 'B')) {
        foreach ($hz in 10, 50) {
            Invoke-Checked "udp-${hz}hz" (Join-Path $build 'radar_loopback_demo.exe') @('--status-hz', "$hz")
        }
    }
    if ($Module -in @('All', 'C')) {
        Invoke-Checked coordinates (Join-Path $build 'coordinates_test.exe') @()
    }
    if ($Module -in @('All', 'D')) {
        $ppi = Join-Path $build 'src/ui/ppi_demo.exe'
        $screens = Join-Path $run 'ppi'
        New-Item -ItemType Directory -Path $screens | Out-Null
        Invoke-Checked ppi-render $ppi @('--check-ranges', $screens, '-platform', 'windows')
        foreach ($km in 1, 2, 5, 10, 20, 50) {
            $png = Join-Path $screens "ppi-${km}km.png"
            if (-not (Test-Path -LiteralPath $png -PathType Leaf) -or (Get-Item -LiteralPath $png).Length -le 8) {
                throw "Missing or empty PPI PNG: $png"
            }
        }
        if ($ShowWindow) { Invoke-Checked ppi-window $ppi @('-platform', 'windows') }
    }
    if ($Module -in @('All', 'E')) { Test-Documents }
    Write-Summary "PASS $Module"
} catch {
    Write-Summary "FAIL $Module - $($_.Exception.Message)"
    $status = 1
} finally {
    if ($null -ne $buildLock) { $buildLock.Dispose() }
    if ($originalCodePage) { chcp.com $originalCodePage | Out-Null }
    Get-ChildItem Env: | Where-Object { -not $initialEnv.ContainsKey($_.Name) } |
        ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, 'Process') }
    foreach ($name in $initialEnv.Keys) {
        [Environment]::SetEnvironmentVariable($name, $initialEnv[$name], 'Process')
    }
    Write-Host "Evidence: $run"
}
exit $status
