function Build-AProject([string]$Entry, [string]$Build, [string[]]$Options = @()) {
    $source = Join-Path $root "tools/$Entry"
    $configureArgs = @('-S', $source, '-B', $Build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_CXX_COMPILER:FILEPATH=$($buildTools.compiler)",
        "-DCMAKE_MAKE_PROGRAM:FILEPATH=$($buildTools.ninja)")
    $null = Invoke-AProcess "$Entry-configure" $buildTools.cmake ($configureArgs + $Options)
    if (-not (Test-Path -LiteralPath (Join-Path $Build 'build.ninja') -PathType Leaf)) {
        throw "$Entry configuration produced no build.ninja."
    }
    $null = Invoke-AProcess "$Entry-build" $buildTools.cmake @('--build', $Build, '--parallel', '4')
}

function Read-ACTestResult([string]$Path, [string[]]$Names) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw 'CTest did not produce JUnit evidence.' }
    [xml]$report = Get-Content -LiteralPath $Path -Raw -Encoding UTF8
    $tests = $report.SelectNodes('/testsuite/testcase')
    $seen = @{}
    foreach ($test in $tests) {
        $name = $test.GetAttribute('name')
        if ($name -cnotin $Names -or $seen.ContainsKey($name)) { throw "Unexpected or duplicate CTest result: $name" }
        $status = switch ($test.GetAttribute('status')) {
            'run' {
                if ($test.SelectSingleNode('failure|error')) { 'FAIL' }
                elseif ($test.SelectSingleNode('skipped')) { 'SKIP' }
                else { 'PASS' }
            }
            'fail' { 'FAIL' }
            'notrun' {
                if ($test.SelectSingleNode('skipped')) { 'SKIP' } else { 'NOT_RUN' }
            }
            default { throw "Unrecognized CTest JUnit status for $name." }
        }
        $seen.Add($name, $status)
    }
    foreach ($name in $Names) {
        if ($seen.ContainsKey($name)) { $seen[$name] } else { 'NOT_RUN' }
    }
}

function Test-A2CTest([string]$Build) {
    $list = (Invoke-AProcess ctest-list $buildTools.ctest @('--test-dir', $Build, '-N')).output
    $names = @([regex]::Matches($list, '(?m)^\s*Test\s+#\d+:\s*([^\r\n]+)') |
        ForEach-Object { $_.Groups[1].Value.Trim() })
    if (-not $names.Count -or $list -notmatch "(?m)^Total Tests:\s+$($names.Count)\s*$" -or
        ($names | Group-Object | Where-Object Count -gt 1)) {
        throw 'CTest discovery returned zero, inconsistent, or duplicate tests. See ctest-list.log.'
    }
    $manifest.ctest.registered = $names
    $allPassed = $true
    foreach ($round in 1..3) {
        $xmlFile = Join-Path $run "ctest-round-$round.xml"
        $command = Invoke-AProcess "ctest-round-$round" $buildTools.ctest @('--test-dir', $Build,
            '--no-tests=error', '--timeout', '60', '--output-on-failure', '--output-junit', $xmlFile) -AllowFailure
        $result = [ordered]@{
            round = $round
            exitCode = $command.exitCode
            pass = 0
            fail = 0
            skip = 0
            notRun = $names.Count
        }
        $manifest.ctest.rounds.Add($result)
        $statuses = @(Read-ACTestResult $xmlFile $names)
        $result.pass = @($statuses | Where-Object { $_ -eq 'PASS' }).Count
        $result.fail = @($statuses | Where-Object { $_ -eq 'FAIL' }).Count
        $result.skip = @($statuses | Where-Object { $_ -eq 'SKIP' }).Count
        $result.notRun = @($statuses | Where-Object { $_ -eq 'NOT_RUN' }).Count
        if ($result.pass -ne $names.Count -or $result.exitCode -ne 0) { $allPassed = $false }
    }
    if (-not $allPassed) { throw 'One or more CTest rounds did not pass every registered test.' }
}

function Test-A2Reproduction([string]$Build) {
    $historyRoot = 'docs/algorithm/results'
    $required = @('scenario', 'run')
    $files = @('scores.csv', 'summary.csv', 'comparison.csv')
    $history = @{}
    foreach ($relative in @('scores.csv', 'summary.csv') + @($files | ForEach-Object { "round-2/$_" })) {
        $file = "$historyRoot/$relative"
        $blob = (Invoke-AProcess "history-blob-$($history.Count + 1)" $git @('rev-parse', "HEAD:$file")).output.Trim()
        $inventory = Read-CsvEvidence (Join-Path $root $file) -RequiredColumns $required
        $history.Add($relative, $inventory)
        $manifest.history.Add((New-CsvInventoryEntry $file $inventory $blob))
    }
    $null = Invoke-AProcess history-diff $git @('diff', '--quiet', 'HEAD', '--', $historyRoot)

    $first = @{}
    $powerShell = (Get-Command powershell.exe -CommandType Application).Source
    $allMatched = $true
    foreach ($repeat in 1..2) {
        $pending = Join-Path $run "repeat-$repeat-incomplete"
        $destination = Join-Path $run "repeat-$repeat"
        $null = Invoke-AProcess "experiment-$repeat" (Join-Path $Build 'a2_experiments.exe') @($pending)
        $null = Invoke-AProcess "comparison-$repeat" $powerShell @(
            '-NoProfile', '-ExecutionPolicy', 'RemoteSigned', '-File',
            (Join-Path $root 'tools/threat_assessment_check/compare_rounds.ps1'),
            '-RoundOneScores', (Join-Path $root "$historyRoot/scores.csv"),
            '-RoundTwoScores', (Join-Path $pending 'scores.csv'),
            '-OutputCsv', (Join-Path $pending 'comparison.csv'))
        $validated = @{}
        foreach ($file in $files) {
            $validated[$file] = Read-CsvEvidence (Join-Path $pending $file) -RequiredColumns $required
        }
        [IO.Directory]::Move($pending, $destination)
        foreach ($file in $files) {
            $current = $validated[$file]
            $manifest.outputs.Add((New-CsvInventoryEntry "repeat-$repeat/$file" $current))
            $match = Compare-CsvEvidence $history["round-2/$file"] $current
            $manifest.comparisons.Add([ordered]@{ pair = 'history'; file = "repeat-$repeat/$file"; result = $match })
            if ($match -eq 'DIFFERENT') { $allMatched = $false }
            if ($repeat -eq 1) {
                $first.Add($file, $current)
            } else {
                $repeatMatch = Compare-CsvEvidence $first[$file] $current
                $manifest.comparisons.Add([ordered]@{ pair = 'repeats'; file = $file; result = $repeatMatch })
                if ($repeatMatch -eq 'DIFFERENT') { $allMatched = $false }
            }
        }
    }
    if (-not $allMatched) { throw 'CSV reproduction differs. See manifest.json and the preserved repeat directories.' }
}
