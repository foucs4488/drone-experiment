#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [Parameter(Mandatory)][string]$MakeNsis,
    [string]$OutputDir,
    [string]$DumpBin
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$makensis = (Resolve-Path -LiteralPath $MakeNsis).Path
if (!$env:CONDA_PREFIX) { throw 'Activate the drone-experiment Conda environment first.' }
$qt = Join-Path $env:CONDA_PREFIX 'Library'
$qtBin = Join-Path $qt 'bin'
$deploy = Join-Path $qtBin 'windeployqt6.exe'
$qtPaths = Join-Path $qt 'lib/qt6/bin/qtpaths.exe'
if (!$DumpBin) {
    $compiler = Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^CMAKE_CXX_COMPILER:(?:FILEPATH|STRING)=(.+)$'
    if (!$compiler) { throw 'Pass -DumpBin if the MSVC compiler is not recorded in CMakeCache.txt.' }
    $DumpBin = Join-Path (Split-Path -Parent $compiler.Matches[0].Groups[1].Value) 'dumpbin.exe'
}
foreach ($tool in @($deploy, $qtPaths, $DumpBin, $makensis)) {
    if (!(Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Packaging tool missing - $tool" }
}

$versionMatch = Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(.+)$'
if (!$versionMatch) { throw 'The build directory must be configured by the root project.' }
$version = $versionMatch.Matches[0].Groups[1].Value
if (!$OutputDir) {
    $run = '{0:yyyyMMdd-HHmmss}-{1}' -f (Get-Date), ([guid]::NewGuid().ToString('N').Substring(0, 8))
    $OutputDir = Join-Path $root "build/packages/$run"
}
if (Test-Path -LiteralPath $OutputDir) { throw 'The package output directory must be new.' }
$output = (New-Item -Type Directory -Path $OutputDir).FullName
$payload = (New-Item -Type Directory -Path (Join-Path $output 'app')).FullName
$previousPath = $env:Path
try {
    $env:Path = "$qtBin;$(Split-Path -Parent $qtPaths);$previousPath"
    & (Join-Path $qtBin 'cmake.exe') --install $build --config Release --prefix $payload
    if ($LASTEXITCODE) { throw "CMake install failed - $LASTEXITCODE" }

    $center = Join-Path $payload 'CommandCenter.exe'
    $deployArgs = @('--qtpaths', $qtPaths, '--release', '--no-compiler-runtime',
        '--no-translations', '--no-opengl-sw', '--no-system-dxc-compiler', '--no-system-d3d-compiler',
        '--skip-plugin-types', 'generic,imageformats,iconengines,networkinformation,tls,styles', $center)
    & $deploy @deployArgs
    if ($LASTEXITCODE) { throw "Qt deployment failed - $LASTEXITCODE" }
    if (!(Test-Path -LiteralPath (Join-Path $payload 'platforms/qwindows.dll'))) {
        throw 'Windows Qt platform plugin was not deployed.'
    }
    Set-Content -LiteralPath (Join-Path $payload 'qt.conf') -Encoding Ascii -Value '[Paths]', 'Plugins=.'

    # Conda's Qt libraries depend on shared third-party DLLs outside Qt itself.
    $pending = [Collections.Generic.Queue[string]]::new()
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    Get-ChildItem -LiteralPath $payload -Recurse -File |
        Where-Object Extension -in '.dll','.exe' | ForEach-Object { $pending.Enqueue($_.FullName) }
    while ($pending.Count) {
        $binary = $pending.Dequeue()
        $imports = & $DumpBin /nologo /dependents $binary
        if ($LASTEXITCODE) { throw "Unable to read imports for $binary" }
        foreach ($line in $imports) {
            if ($line -notmatch '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') { continue }
            $name = $Matches[1]
            if (!$seen.Add($name)) { continue }
            if ($name -match '^(api-ms-|ext-ms-)') { continue }
            $destination = Join-Path $payload $name
            if (Test-Path -LiteralPath $destination) { continue }
            $source = Join-Path $qtBin $name
            if (Test-Path -LiteralPath $source -PathType Leaf) {
                Copy-Item -LiteralPath $source -Destination $destination
                $pending.Enqueue($destination)
            } elseif ($name -match '^(msvcp140|vcruntime140|concrt140)') {
                throw "MSVC runtime '$name' missing from the packaging environment. Install vc14_runtime."
            } elseif (!(Test-Path -LiteralPath (Join-Path $env:SystemRoot "System32/$name"))) {
                throw "Unresolved dependency '$name' in '$binary'"
            }
        }
    }

    foreach ($name in @('msvcp140.dll', 'vcruntime140.dll')) {
        if (!(Test-Path -LiteralPath (Join-Path $payload $name) -PathType Leaf)) {
            throw "MSVC runtime not deployed: $name"
        }
    }
    $deployedFiles = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    Get-ChildItem -LiteralPath $payload -File -Recurse | ForEach-Object { [void]$deployedFiles.Add($_.Name) }
    $notices = New-Item -Type Directory -Path (Join-Path $payload 'licenses')
    $packages = foreach ($meta in (Get-ChildItem -LiteralPath (Join-Path $env:CONDA_PREFIX 'conda-meta') -Filter '*.json')) {
        $package = Get-Content -LiteralPath $meta.FullName -Raw | ConvertFrom-Json
        $libraryFiles = @($package.files | Where-Object {
            $_.EndsWith('.dll', [StringComparison]::OrdinalIgnoreCase) -and
            $deployedFiles.Contains([IO.Path]::GetFileName($_))
        })
        if (!$libraryFiles.Count) { continue }
        $licenseDir = Join-Path $package.link.source 'info/licenses'
        if (!(Test-Path -LiteralPath $licenseDir -PathType Container)) {
            $licenseDir = Join-Path $root "packaging/windows/licenses/$($package.name)/$($package.version)"
            if (!(Test-Path -LiteralPath $licenseDir -PathType Container)) {
                throw "No license texts for $($package.name) $($package.version)."
            }
        }
        Copy-Item -LiteralPath $licenseDir -Destination (Join-Path $notices.FullName $package.name) -Recurse
        '{0} {1} / {2} / {3}' -f $package.name, $package.version, $package.license, $package.url
    }
    if (!(Test-Path -LiteralPath (Join-Path $notices.FullName 'vc14_runtime') -PathType Container)) {
        throw 'MSVC runtime license notices were not found.'
    }
    @('Bundled runtime components from conda-forge', 'License texts are in the licenses directory.',
      'Qt source and corresponding recipe: https://github.com/conda-forge/qt6-main-feedstock',
      'App-local Visual C++ runtime: see licenses/vc14_runtime.', '') +
        $packages | Set-Content -LiteralPath (Join-Path $payload 'THIRD-PARTY.txt') -Encoding UTF8

    $uninstall = Join-Path $output 'uninstall-files.nsh'
    $uninstallCommands = foreach ($file in (Get-ChildItem -LiteralPath $payload -Recurse -File)) {
        'Delete "$INSTDIR\{0}"' -f $file.FullName.Substring($payload.Length + 1)
    }
    $uninstallCommands += foreach ($directory in (Get-ChildItem -LiteralPath $payload -Recurse -Directory |
            Sort-Object { $_.FullName.Length } -Descending)) {
        'RMDir "$INSTDIR\{0}"' -f $directory.FullName.Substring($payload.Length + 1)
    }
    $uninstallCommands | Set-Content -LiteralPath $uninstall -Encoding UTF8
    $installer = Join-Path $output "OUC-Radar-Workbench-$version-windows-x64-setup.exe"
    $nsisArgs = @('/V2', '/INPUTCHARSET', 'UTF8', "/DPAYLOAD=$payload", "/DOUTPUT_FILE=$installer",
        "/DUNINSTALL_FILES=$uninstall", "/DPRODUCT_VERSION=$version", (Join-Path $root 'packaging/windows/setup.nsi'))
    & $makensis @nsisArgs
    if ($LASTEXITCODE -or !(Test-Path -LiteralPath $installer -PathType Leaf)) {
        throw "NSIS compiler failed - $LASTEXITCODE"
    }
    $hash = Get-FileHash -LiteralPath $installer -Algorithm SHA256
    "$($hash.Hash)  $([IO.Path]::GetFileName($installer))" |
        Set-Content -LiteralPath (Join-Path $output 'SHA256SUMS.txt') -Encoding Ascii
    Write-Output $installer
} finally {
    $env:Path = $previousPath
}
