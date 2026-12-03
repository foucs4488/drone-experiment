function ConvertTo-ProcessArgument([string]$Value) {
    # Quote for the Windows C runtime, including trailing backslashes.
    if ($Value -and $Value -notmatch '[\s"]') { return $Value }
    '"' + ($Value -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

function Protect-EvidenceText([string]$Value) {
    foreach ($prefix in ($privatePaths.Keys | Sort-Object Length -Descending)) {
        $pattern = [regex]::Escape($prefix) -replace '\\\\', '[\\/]'
        $Value = [regex]::Replace($Value, $pattern, $privatePaths[$prefix], 'IgnoreCase')
    }
    return $Value
}

function Invoke-AProcess {
    param(
        [string]$Name,
        [string]$Program,
        [string[]]$Arguments,
        [int]$TimeoutSeconds = 300,
        [switch]$PrivateOutput,
        [switch]$AllowFailure
    )

    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $Program
    $info.Arguments = ($Arguments | ForEach-Object { ConvertTo-ProcessArgument $_ }) -join ' '
    $info.WorkingDirectory = $root
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = [Text.Encoding]::UTF8
    $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    $command = Protect-EvidenceText ((ConvertTo-ProcessArgument $Program) + ' ' + $info.Arguments)
    $step = [ordered]@{
        name = $Name
        command = $command.TrimEnd()
        log = "$Name.log"
        exitCode = $null
        state = 'FAIL'
    }
    $manifest.commands.Add($step)

    $path = Join-Path $run $step.log
    [IO.File]::WriteAllText($path, "Command: $($step.command)`n", $utf8)
    Write-Host "Running $Name"
    $process = New-Object Diagnostics.Process
    $process.StartInfo = $info
    try {
        [void]$process.Start()
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if ($TimeoutSeconds -eq 0) {
            $process.WaitForExit()
        } elseif (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
            $process.Kill()
            $process.WaitForExit()
            $step.exitCode = $process.ExitCode
            throw "Timed out after $TimeoutSeconds seconds."
        }
        $step.exitCode = $process.ExitCode
        $outText = $stdout.GetAwaiter().GetResult()
        $errText = $stderr.GetAwaiter().GetResult()
        if (-not $PrivateOutput) {
            [IO.File]::AppendAllText($path, (Protect-EvidenceText ("`n[stdout]`n$outText`n[stderr]`n$errText")), $utf8)
        }
        if ($step.exitCode -eq 0) { $step.state = 'PASS' }
    } catch {
        [IO.File]::AppendAllText($path, (Protect-EvidenceText $_.Exception.Message) + "`n", $utf8)
        throw "$Name could not finish. See $($step.log)."
    } finally {
        $process.Dispose()
        [IO.File]::AppendAllText($path, "`nState: $($step.state)`nExit code: $($step.exitCode)`n", $utf8)
    }
    if ($step.state -ne 'PASS' -and -not $AllowFailure) {
        throw "$Name failed (exit $($step.exitCode)). See $($step.log)."
    }
    return [pscustomobject]@{ output = $outText; exitCode = $step.exitCode }
}
