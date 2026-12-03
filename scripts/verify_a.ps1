#Requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Env', 'A2', 'All')]
    [string]$Module = 'All',
    [string]$CondaExe,
    [switch]$ShowWindow
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'a/process.ps1')
. (Join-Path $PSScriptRoot 'a/toolchain.ps1')
. (Join-Path $PSScriptRoot 'a/artifacts.ps1')
. (Join-Path $PSScriptRoot 'a/verification.ps1')
. (Join-Path $PSScriptRoot 'a/report.ps1')

$started = Get-Date
$runId = '{0:yyyyMMdd-HHmmss}-{1}-{2}' -f $started, $Module, ([guid]::NewGuid().ToString('N').Substring(0, 8))
$run = Join-Path $root "build/a-verification/runs/$runId"
New-Item -ItemType Directory -Path $run | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)
$privatePaths = @{ $root = '<repo>' }
foreach ($item in @{ USERPROFILE = '<profile>'; TEMP = '<temp>'; TMP = '<temp>' }.GetEnumerator()) {
    $value = [Environment]::GetEnvironmentVariable($item.Key)
    if ($value -and -not $privatePaths.ContainsKey($value)) { $privatePaths.Add($value, $item.Value) }
}
$envRequested = $Module -in @('Env', 'All')
$a2Requested = $Module -in @('A2', 'All')
$manifest = [ordered]@{
    schema = 1
    runId = $runId
    startedAt = $started.ToString('o')
    finishedAt = $null
    module = $Module
    commit = $null
    dirty = $null
    tools = [ordered]@{
        os = [Environment]::OSVersion.Version.ToString()
        architecture = $env:PROCESSOR_ARCHITECTURE
        powershell = $PSVersionTable.PSVersion.ToString()
    }
    stages = [ordered]@{
        preflight = 'NOT_RUN'
        toolchain = 'NOT_RUN'
        qt = if ($envRequested) { 'NOT_RUN' } else { 'NOT_APPLICABLE' }
        window = if ($ShowWindow) { 'NOT_RUN' } else { 'NOT_APPLICABLE' }
        a2Build = if ($a2Requested) { 'NOT_RUN' } else { 'NOT_APPLICABLE' }
        a2CTest = if ($a2Requested) { 'NOT_RUN' } else { 'NOT_APPLICABLE' }
        artifacts = if ($a2Requested) { 'NOT_RUN' } else { 'NOT_APPLICABLE' }
    }
    ctest = [ordered]@{ registered = @(); rounds = (New-Object 'Collections.Generic.List[object]') }
    inputSources = (New-Object 'Collections.Generic.List[object]')
    history = (New-Object 'Collections.Generic.List[object]')
    outputs = (New-Object 'Collections.Generic.List[object]')
    comparisons = (New-Object 'Collections.Generic.List[object]')
    commands = (New-Object 'Collections.Generic.List[object]')
    errors = (New-Object 'Collections.Generic.List[string]')
    exitCode = 1
}

function Invoke-AStage([string]$Stage, [scriptblock]$Action) {
    try {
        & $Action
        $manifest.stages[$Stage] = 'PASS'
        Write-Host "PASS $Stage"
    } catch {
        $manifest.stages[$Stage] = 'FAIL'
        $message = Protect-EvidenceText "$Stage - $($_.Exception.Message)"
        $manifest.errors.Add($message)
        Write-Host "FAIL $message"
    }
}

$originalEnv = @{}
Get-ChildItem Env: | ForEach-Object { $originalEnv[$_.Name] = $_.Value }
$originalCodePage = $null
$git = $null
$buildTools = $null
try {
    Write-Host "Evidence: $run"
    Invoke-AStage preflight {
        if ($ShowWindow -and -not $envRequested) { throw '-ShowWindow requires -Module Env or All.' }
        if ($env:OS -ne 'Windows_NT' -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') {
            throw 'Use Windows x64 and 64-bit PowerShell.'
        }
        $script:git = (Get-Command git.exe -CommandType Application).Source
        $manifest.commit = (Invoke-AProcess git-head $git @('rev-parse', 'HEAD')).output.Trim()
        $manifest.dirty = [bool](Invoke-AProcess git-status $git @('status', '--porcelain') -PrivateOutput).output.Trim()
        $sources = @('environment.yml')
        if ($envRequested) { $sources += @('tools/qt_env_check/CMakeLists.txt', 'tools/qt_env_check/main.cpp') }
        if ($a2Requested) {
            $sources += @('src/decision/monitoring_demo.h', 'src/decision/monitoring_demo.cpp',
                'tests/unit/decision/test_monitoring_demo.cpp', 'tools/threat_assessment_check/CMakeLists.txt',
                'tools/threat_assessment_check/main.cpp', 'tools/threat_assessment_check/compare_rounds.ps1')
        }
        foreach ($file in $sources) {
            $hash = (Get-FileHash -LiteralPath (Join-Path $root $file) -Algorithm SHA256).Hash.ToLowerInvariant()
            $manifest.inputSources.Add([ordered]@{ file = $file; sha256 = $hash })
        }
    }
    if ($manifest.stages.preflight -eq 'PASS') {
        Invoke-AStage toolchain {
            Initialize-AConda $CondaExe
            $script:buildTools = Initialize-ABuildTools
            # Keep CMake's MSVC include-prefix detection and Ninja's build on the same code page.
            $page = chcp.com | Out-String
            if ($LASTEXITCODE -ne 0 -or $page -notmatch '(\d+)\s*$') {
                throw 'Cannot read the console code page. Run from a Windows PowerShell console.'
            }
            $script:originalCodePage = $Matches[1]
            chcp.com 65001 | Out-Null
            if ($LASTEXITCODE -ne 0) { throw 'Cannot select UTF-8 for CMake/Ninja in this console.' }
            $manifest.tools.consoleCodePage = 65001
        }
    }
    if ($manifest.stages.toolchain -eq 'PASS') {
        if ($envRequested) {
            $envBuild = Join-Path $run 'qt-build'
            $qt = Join-Path $envBuild 'qt_env_check.exe'
            Invoke-AStage qt {
                $qtPackage = Get-AQtPackage
                Build-AProject qt_env_check $envBuild @("-DQt6_DIR:PATH=$qtPackage",
                    "-DCMAKE_PREFIX_PATH:PATH=$env:CONDA_PREFIX/Library")
                $check = Invoke-AProcess qt-check $qt @('--check', '-platform', 'windows') -TimeoutSeconds 20
                if ($check.output.Trim() -ne 'Qt 6.12.0 | x86_64 | platform=windows | exposed=yes | PASS') {
                    throw 'Qt did not report the expected version, architecture, platform and exposed window.'
                }
                $manifest.tools.qtRuntime = $check.output.Trim()
            }
        }
        if ($a2Requested) {
            $a2Build = Join-Path $run 'a2-build'
            Invoke-AStage a2Build {
                Build-AProject threat_assessment_check $a2Build @('-DBUILD_TESTING=ON')
            }
            if ($manifest.stages.a2Build -eq 'PASS') {
                Invoke-AStage a2CTest { Test-A2CTest $a2Build }
                Invoke-AStage artifacts { Test-A2Reproduction $a2Build }
            }
        }
        if ($ShowWindow -and $manifest.stages.qt -eq 'PASS') {
            Invoke-AStage window {
                Write-Host 'Close the Qt window to finish interactive verification.'
                $null = Invoke-AProcess qt-window $qt @('-platform', 'windows') -TimeoutSeconds 0
            }
        }
    }
} finally {
    if ($originalCodePage) { chcp.com $originalCodePage | Out-Null }
    Get-ChildItem Env: | Where-Object { -not $originalEnv.ContainsKey($_.Name) } |
        ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, 'Process') }
    foreach ($name in $originalEnv.Keys) {
        [Environment]::SetEnvironmentVariable($name, $originalEnv[$name], 'Process')
    }
}

if ('FAIL' -notin $manifest.stages.Values -and 'NOT_RUN' -notin $manifest.stages.Values) { $manifest.exitCode = 0 }
$manifest.finishedAt = (Get-Date).ToString('o')
Write-AStatistics
Write-ASummary
Write-NewEvidenceFile (Join-Path $run 'manifest.json') ($manifest | ConvertTo-Json -Depth 12)
if ($manifest.exitCode -eq 0) { Write-Host "PASS $Module" } else { Write-Host "FAIL $Module" }
Write-Host "Evidence: $run"
exit $manifest.exitCode
