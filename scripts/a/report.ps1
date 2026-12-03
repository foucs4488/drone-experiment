function Write-AStatistics {
    $width = 880
    $y = 120
    $body = New-Object 'Collections.Generic.List[string]'
    $body.Add('<text class="section" x="32" y="92">CTest executions per round</text>')
    $rounds = $manifest.ctest.rounds
    $count = $manifest.ctest.registered.Count
    if (-not $rounds.Count) {
        $body.Add("<text x='32' y='$y'>$($manifest.stages.a2CTest)</text>")
        $y += 32
    }
    foreach ($round in $rounds) {
        $body.Add("<text x='32' y='$y'>Round $($round.round)</text>")
        $x = 128
        foreach ($status in @('pass', 'fail', 'skip', 'notRun')) {
            $extent = [math]::Round(270 * $round[$status] / $count, 0)
            if ($extent -gt 0) {
                $body.Add("<rect class='$status' x='$x' y='$($y-13)' width='$extent' height='15'/>")
                $x += $extent
            }
        }
        $body.Add("<text x='422' y='$y'>$($round.pass) passed / $($round.fail) failed / $($round.skip) skipped / $($round.notRun) unrun</text>")
        $y += 32
    }
    $y += 16
    $body.Add("<text class='section' x='32' y='$y'>Records per reproduced CSV</text>")
    $y += 26
    $outputs = $manifest.outputs
    if (-not $outputs.Count) {
        $body.Add("<text x='32' y='$y'>$($manifest.stages.artifacts)</text>")
        $y += 32
    } else {
        $max = ($outputs | ForEach-Object { $_.rows } | Measure-Object -Maximum).Maximum
        foreach ($file in $outputs) {
            $extent = [math]::Ceiling(260 * $file.rows / $max)
            $body.Add("<text x='32' y='$y'>$($file.file)</text>")
            $body.Add("<rect class='csv' x='270' y='$($y-13)' width='$extent' height='15'/>")
            $body.Add("<text x='548' y='$y'>$($file.rows) records</text>")
            $y += 25
        }
        $byte = @($manifest.comparisons | Where-Object { $_.result -eq 'BYTE_IDENTICAL' }).Count
        $eol = @($manifest.comparisons | Where-Object { $_.result -eq 'LINE_ENDINGS_ONLY' }).Count
        $different = @($manifest.comparisons | Where-Object { $_.result -eq 'DIFFERENT' }).Count
        $y += 10
        $body.Add("<text x='32' y='$y'>Comparison pairs: $byte byte-identical / $eol line-ending only / $different different</text>")
        $y += 30
    }
    $body.Add("<text class='foot' x='32' y='$y'>Source: manifest.json for $($manifest.runId) | CSV record counts exclude headers.</text>")
    $height = $y + 22
    $svg = @"
<svg xmlns="http://www.w3.org/2000/svg" width="$width" height="$height" viewBox="0 0 $width $height" role="img" aria-labelledby="title desc">
<title id="title">A verification evidence</title>
<desc id="desc">CTest outcomes, CSV data-record counts, and reproduction comparison states from one local verification run.</desc>
<style>
text{font:14px 'Segoe UI',sans-serif;fill:#243249}.title{font-size:24px;font-weight:700}
.section{font-size:17px;font-weight:600}.foot{font-size:12px;fill:#465770}
.pass{fill:#167752}.fail{fill:#bf3833}.skip{fill:#86690f}.notRun{fill:#6b778b}.csv{fill:#3767a6}
</style>
<rect width="$width" height="$height" rx="12" fill="#f4f7fc"/>
<text class="title" x="32" y="43">A verification evidence</text>
$($body -join [Environment]::NewLine)
</svg>
"@
    Write-NewEvidenceFile (Join-Path $run 'statistics.svg') $svg
}

function Write-ASummary {
    $lines = @(
        '# Member A verification'
        ''
        "- Run $($manifest.runId)"
        "- Mode $($manifest.module)"
        "- Commit $($manifest.commit)"
        "- Dirty checkout at start $($manifest.dirty)"
        "- Exit code $($manifest.exitCode)"
        ''
        '| Stage | Result |'
        '|---|---|'
    )
    foreach ($stage in $manifest.stages.Keys) { $lines += "| $stage | $($manifest.stages[$stage]) |" }
    $lines += @('', '## CTest', '')
    if ($manifest.ctest.rounds.Count) {
        $lines += @("$($manifest.ctest.registered.Count) registered tests.", '',
            '| Round | Pass | Fail | Skip | Not run | Exit |', '|---:|---:|---:|---:|---:|---:|')
        foreach ($r in $manifest.ctest.rounds) {
            $lines += "| $($r.round) | $($r.pass) | $($r.fail) | $($r.skip) | $($r.notRun) | $($r.exitCode) |"
        }
    } else {
        $lines += $manifest.stages.a2CTest
    }
    $lines += @('', '## CSV file integrity', '')
    if ($manifest.outputs.Count) {
        $lines += @('| Reproduced file | Records | Bytes | Records with empty cells | Empty cells |',
            '|---|---:|---:|---:|---:|')
        foreach ($f in $manifest.outputs) {
            $lines += "| $($f.file) | $($f.rows) | $($f.bytes) | $($f.recordsWithEmptyCells) | $($f.emptyCells) |"
        }
        $lines += @('', 'Empty optional fields in the fixture are retained. Missing required fields fail validation.', '',
            '| Comparison | File | Result |', '|---|---|---|')
        foreach ($p in $manifest.comparisons) { $lines += "| $($p.pair) | $($p.file) | $($p.result) |" }
    } else {
        $lines += $manifest.stages.artifacts
    }
    if ($manifest.errors.Count) { $lines += @('', '## Errors', '') + @($manifest.errors | ForEach-Object { "- $_" }) }
    $lines += @('', '[Manifest](manifest.json) | [Statistics](statistics.svg)', '')
    Write-NewEvidenceFile (Join-Path $run 'summary.md') ($lines -join [Environment]::NewLine)
}
