#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [string]$QtPrefix,
    [string]$OutputDir
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = (Resolve-Path -LiteralPath $BuildDir).Path
if (!$QtPrefix) {
    if (!$env:CONDA_PREFIX) { throw 'Activate the Qt build environment or pass -QtPrefix.' }
    $QtPrefix = Join-Path $env:CONDA_PREFIX 'Library'
}
$qtBin = Join-Path $QtPrefix 'bin'
$pluginDir = Join-Path $QtPrefix 'lib/qt6/plugins'
if (!(Test-Path -LiteralPath (Join-Path $pluginDir 'platforms/qwindows.dll'))) {
    $pluginDir = Join-Path $QtPrefix 'plugins'
}
if (!(Test-Path -LiteralPath (Join-Path $pluginDir 'platforms/qwindows.dll'))) {
    throw 'No native Qt Windows plugin found.'
}
if (!$OutputDir) {
    $OutputDir = Join-Path $root ('build/native-' + [guid]::NewGuid().ToString('N').Substring(0,8))
}
if (Test-Path -LiteralPath $OutputDir) { throw 'Use a new output directory for each run.' }
$run = (New-Item -ItemType Directory -Path $OutputDir).FullName
$toolsDir = (New-Item -ItemType Directory -Path (Join-Path $run 'tools')).FullName
$historyDir = (New-Item -ItemType Directory -Path (Join-Path $run 'history')).FullName
$summary = Join-Path $run 'summary.txt'
function Invoke-WindowTest([string]$label, [string]$target, [string[]]$parameters = @()) {
    $program = Join-Path $build "$target.exe"
    if (!(Test-Path -LiteralPath $program)) { throw "Missing test program $program" }
    $log = Join-Path $run "$label.log"
    $ErrorActionPreference = 'Continue'
    $global:LASTEXITCODE = $null
    & $program @parameters 2>&1 | ForEach-Object {
        Add-Content -Encoding UTF8 -LiteralPath $log -Value $_.ToString()
    }
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($null -eq $code -or $code -ne 0) {
        Get-Content -LiteralPath $log -Tail 10
        throw "$label failed with exit $code. See $log"
    }
    if ($target -eq 'workspace_test' -and
        (Get-Content -LiteralPath $log -Raw) -notmatch '(?m)^live \d+x\d+ dpr=\S+ windows') {
        throw "No native Windows window reported by $label."
    }
    Add-Content -Encoding UTF8 -LiteralPath $summary -Value "PASS $label"
    Write-Output "PASS $label"
}
$initial = @{}
foreach ($key in @('PATH','QT_QPA_PLATFORM','QT_PLUGIN_PATH','RADAR_WORKSPACE_CAPTURE',
                  'RADAR_WORKSPACE_COMPACT','RADAR_TOOLS_CAPTURE')) {
    $initial[$key] = [Environment]::GetEnvironmentVariable($key, 'Process')
}
try {
    $env:PATH = "$qtBin;$env:PATH"
    $env:QT_PLUGIN_PATH = $pluginDir
    $env:QT_QPA_PLATFORM = 'windows'
    $env:RADAR_WORKSPACE_CAPTURE = Join-Path $run 'standard'
    $env:RADAR_WORKSPACE_COMPACT = $null
    Invoke-WindowTest 'standard' 'workspace_test'
    $env:RADAR_WORKSPACE_CAPTURE = Join-Path $run 'compact'
    $env:RADAR_WORKSPACE_COMPACT = '1'
    Invoke-WindowTest 'compact' 'workspace_test'
    $env:RADAR_TOOLS_CAPTURE = $toolsDir
    Invoke-WindowTest 'commands' 'workspace_tools_test' @((Join-Path $root 'docs/testing/feature-inventory.md'))
    Invoke-WindowTest 'progress' 'guide_progress_test'
    Invoke-WindowTest 'decisions' 'observation_workspace_test'
    Invoke-WindowTest 'history' 'history_workspace_test' @($historyDir)
    Invoke-WindowTest 'heatmap' 'history_heatmap_ui_test' @((Join-Path $historyDir 'heatmap.png'))
    foreach ($shot in @('standard/live','standard/plan','compact/live','compact/plan','tools/commands',
                        'tools/manual','tools/routes','tools/preview','tools/restore','tools/rejected',
                        'tools/example-first','tools/example-second','history/heatmap','history/center-crossing')) {
        $png = Join-Path $run "$shot.png"
        if (!(Test-Path -LiteralPath $png) -or (Get-Item -LiteralPath $png).Length -le 8) {
            throw "Missing screenshot $png"
        }
    }
    Write-Output $run
} finally {
    foreach ($key in $initial.Keys) {
        [Environment]::SetEnvironmentVariable($key, $initial[$key], 'Process')
    }
}
