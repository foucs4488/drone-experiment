function Find-AConda([string]$Override) {
    if ($Override) {
        $path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Override)
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw 'The supplied -CondaExe is missing. Supply the path to Scripts/conda.exe.'
        }
        return $path
    }

    $command = Get-Command conda.exe -CommandType Application -ErrorAction SilentlyContinue
    $candidates = @($env:CONDA_EXE)
    if ($command) { $candidates += $command.Source }
    $profiles = @($env:USERPROFILE, [Environment]::GetFolderPath('UserProfile')) |
        Where-Object { $_ } | Select-Object -Unique
    foreach ($profilePath in $profiles) {
        $registry = Join-Path $profilePath '.conda/environments.txt'
        if (-not (Test-Path -LiteralPath $registry -PathType Leaf)) { continue }
        foreach ($prefix in (Get-Content -LiteralPath $registry -Encoding UTF8)) {
            if ($prefix -and (Split-Path -Leaf $prefix) -eq 'drone-experiment') {
                $envsDirectory = Split-Path -Parent $prefix
                $candidates += Join-Path (Split-Path -Parent $envsDirectory) 'Scripts/conda.exe'
            }
        }
    }
    $path = $candidates | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } |
        Select-Object -First 1
    if (-not $path) {
        throw 'Conda executable not found. Open Conda PowerShell or supply -CondaExe.'
    }
    return $path
}

function Initialize-AConda([string]$Override) {
    $conda = Find-AConda $Override
    $privatePaths[$conda] = '<conda.exe>'
    $env:PYTHONIOENCODING = 'utf-8'
    $manifest.tools.conda = (Invoke-AProcess conda-version $conda @('--version')).output.Trim()
    $available = (Invoke-AProcess conda-envs $conda @('env', 'list', '--json') -PrivateOutput).output |
        ConvertFrom-Json
    $prefixes = @($available.envs | Where-Object {
        (Split-Path -Leaf $_) -eq 'drone-experiment' -and
        (Test-Path -LiteralPath (Join-Path $_ 'conda-meta') -PathType Container)
    })
    if ($prefixes.Count -eq 0) {
        throw 'Conda is available but drone-experiment is missing. Create it with conda env create -f environment.yml.'
    }
    $wasActive = $env:CONDA_PREFIX -in $prefixes
    $manifest.tools.condaAlreadyActive = $wasActive
    if (-not $wasActive) {
        if ($prefixes.Count -ne 1) {
            throw 'Several drone-experiment environments exist. Activate the intended prefix in Conda PowerShell.'
        }
        $prefix = $prefixes[0]
        $privatePaths[$prefix] = '<env>'
        $activation = (Invoke-AProcess conda-activate $conda @('shell.powershell', 'activate', $prefix) -PrivateOutput).output
        if (-not $activation.Trim()) { throw 'Conda returned an empty activation script.' }
        try {
            Invoke-Expression $activation | Out-Null
        } catch [System.Management.Automation.PSSecurityException] {
            throw 'Conda activation scripts were blocked. Run the documented powershell.exe -ExecutionPolicy RemoteSigned command.'
        }
        if ($env:CONDA_PREFIX -ne $prefix) { throw 'Conda did not activate the requested environment.' }
    }
    $privatePaths[$env:CONDA_PREFIX] = '<env>'
}

function Initialize-AMsvc {
    if (-not [Environment]::Is64BitOperatingSystem -or -not [Environment]::Is64BitProcess) {
        throw 'Use 64-bit Windows PowerShell on the Windows x64 baseline.'
    }
    $programFiles32 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    $vswhere = Join-Path $programFiles32 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        throw 'vswhere.exe is missing. Install VS 2022 with the Desktop development with C++ workload.'
    }
    $vsArgs = @('-latest', '-version', '[17.0,18.0)', '-products', '*', '-requires',
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-format', 'json', '-utf8')
    $vs = @((Invoke-AProcess vswhere $vswhere $vsArgs -PrivateOutput).output | ConvertFrom-Json |
        Where-Object { $_ }) | Select-Object -First 1
    if (-not $vs) { throw 'VS 2022 was not found with the MSVC x64/x86 C++ tools component.' }
    $manifest.tools.visualStudio = $vs.installationVersion
    $privatePaths[$vs.installationPath] = '<vs>'
    $vcvars = Join-Path $vs.installationPath 'VC/Auxiliary/Build/vcvars64.bat'
    if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) { throw 'VS 2022 is missing vcvars64.bat. Repair the C++ tools.' }

    # CMD writes its environment as UTF-16. Do not put this output in a log.
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $env:ComSpec
    $info.Arguments = '/d /u /s /c "call "%A_VERIFY_VCVARS%" >nul && set"'
    $info.EnvironmentVariables['A_VERIFY_VCVARS'] = $vcvars
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = [Text.Encoding]::Unicode
    $step = [ordered]@{ name = 'vcvars64'; command = 'cmd.exe -> <vs>/VC/Auxiliary/Build/vcvars64.bat'; exitCode = $null; state = 'FAIL' }
    $manifest.commands.Add($step)
    $child = [Diagnostics.Process]::Start($info)
    try {
        $read = $child.StandardOutput.ReadToEndAsync()
        if (-not $child.WaitForExit(60000)) {
            $child.Kill()
            throw 'vcvars64.bat timed out.'
        }
        $step.exitCode = $child.ExitCode
        if ($step.exitCode -ne 0) { throw "vcvars64.bat failed (exit $($step.exitCode))." }
        $variables = $read.GetAwaiter().GetResult()
    } finally {
        $child.Dispose()
    }
    foreach ($line in ($variables -split '\r?\n')) {
        if ($line -match '^([^=]+)=(.*)$' -and $Matches[1] -ne 'A_VERIFY_VCVARS') {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
        }
    }
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or -not $env:VCToolsInstallDir -or -not $env:INCLUDE -or -not $env:LIB) {
        throw 'vcvars64.bat did not provide the MSVC x64 compiler and INCLUDE/LIB settings.'
    }
    $compiler = Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
    if (-not (Test-Path -LiteralPath $compiler -PathType Leaf)) { throw 'The MSVC Hostx64/x64 compiler executable is missing.' }
    $manifest.tools.msvc = (Get-Item -LiteralPath $compiler).VersionInfo.FileVersion
    $step.state = 'PASS'

    if (-not $env:WindowsSdkDir -or -not $env:WindowsSDKVersion) {
        throw 'vcvars64.bat could not select a Windows SDK. Install an SDK using Visual Studio Installer.'
    }
    $sdkVersion = $env:WindowsSDKVersion.TrimEnd('\')
    $sdk = $env:WindowsSdkDir
    foreach ($file in @("Include/$sdkVersion/um/Windows.h", "Include/$sdkVersion/ucrt/stdio.h",
        "Lib/$sdkVersion/um/x64/kernel32.lib", "Lib/$sdkVersion/ucrt/x64/ucrt.lib",
        "bin/$sdkVersion/x64/rc.exe", "bin/$sdkVersion/x64/mt.exe")) {
        if (-not (Test-Path -LiteralPath (Join-Path $sdk $file) -PathType Leaf)) {
            throw "Selected Windows SDK $sdkVersion is missing $file. Repair the Windows SDK component."
        }
    }
    $manifest.tools.windowsSdk = $sdkVersion
    return $compiler
}

function Get-AQtPackage {
    $prefix = Join-Path $env:CONDA_PREFIX 'Library'
    $records = @(Get-ChildItem -LiteralPath (Join-Path $env:CONDA_PREFIX 'conda-meta') -Filter 'qt6-main-*.json')
    if ($records.Count -ne 1) { throw 'Qt package missing or ambiguous. Expected conda-forge qt6-main 6.12.0.' }
    $package = Get-Content -LiteralPath $records[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    $manifest.tools.qtPackage = $package.version
    $manifest.tools.qtBuild = $package.build
    if ($package.version -ne '6.12.0') { throw "Qt package mismatch. Expected 6.12.0, found $($package.version)." }
    $qtDir = Join-Path $prefix 'lib/cmake/Qt6'
    foreach ($file in @((Join-Path $qtDir 'Qt6Config.cmake'), (Join-Path $prefix 'bin/Qt6Core.dll'))) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
            throw 'Qt6Config.cmake or Qt6Core.dll is missing from the activated environment.'
        }
    }
    return $qtDir
}

function Initialize-ABuildTools {
    $tools = [ordered]@{ compiler = Initialize-AMsvc }
    $bin = Join-Path $env:CONDA_PREFIX 'Library/bin'
    $expected = @{
        cmake = 'cmake version 4.4.5'
        ctest = 'ctest version 4.4.5'
        ninja = '1.13.2'
    }
    foreach ($name in @('cmake', 'ctest', 'ninja')) {
        $tools[$name] = Join-Path $bin "$name.exe"
        if (-not (Test-Path -LiteralPath $tools[$name] -PathType Leaf)) {
            throw "$name.exe is missing from the activated Conda environment."
        }
        $versionText = (Invoke-AProcess "$name-version" $tools[$name] @('--version')).output.Trim()
        $manifest.tools[$name] = ($versionText -split '\r?\n')[0]
        if ($manifest.tools[$name] -ne $expected[$name]) {
            throw "$name version mismatch. Expected $($expected[$name]), found $($manifest.tools[$name])."
        }
    }
    return $tools
}
