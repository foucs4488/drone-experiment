param(
    [Parameter(Mandatory)][string]$RoundOneScores,
    [Parameter(Mandatory)][string]$RoundTwoScores,
    [Parameter(Mandatory)][string]$OutputCsv
)

$ErrorActionPreference = 'Stop'

function Get-SampleKey($Row) {
    return "$($Row.scenario)/$($Row.run)/$($Row.sample_id)/$($Row.input_index)"
}

$previousRows = @(Import-Csv -LiteralPath $RoundOneScores)
$currentRows = @(Import-Csv -LiteralPath $RoundTwoScores)
if ($previousRows.Count -eq 0 -or $currentRows.Count -ne $previousRows.Count) {
    throw 'Both rounds must contain the same nonempty set of fixture rows.'
}

$currentByKey = @{}
foreach ($row in $currentRows) {
    if ($row.version -ne 'a2-monitoring-demo-2.0' -or
        $row.calibration_status -ne 'CourseSimulationDisplayUncalibrated') {
        throw 'Expected the second-round offline fixture output.'
    }
    $key = Get-SampleKey $row
    if ($currentByKey.ContainsKey($key)) { throw "Duplicate second-round row $key" }
    $currentByKey.Add($key, $row)
}

$comparison = foreach ($previous in $previousRows) {
    $key = Get-SampleKey $previous
    if ($previous.version -ne 'a2-monitoring-demo-1.0' -or -not $currentByKey.ContainsKey($key)) {
        throw "Unexpected first-round row $key"
    }
    $current = $currentByKey[$key]
    $currentByKey.Remove($key)
    foreach ($field in @('distance', 'speed', 'distance_weight', 'speed_weight', 'quality',
                         'lost_count', 'point_kind', 'source_mode', 'age_ms', 'evaluated_at_ms')) {
        if ($previous.$field -ne $current.$field) { throw "Fixture field $field changed for $key" }
    }

    $rankChange = $null
    if ($previous.rank -and $current.rank) {
        $transition = 'RetainedRank'
        $rankChange = [long]$current.rank - [long]$previous.rank
    } elseif ($previous.rank) {
        $transition = 'RemovedFromRank'
    } elseif ($current.rank) {
        $transition = 'NewlyRanked'
    } else {
        $transition = 'NeverRanked'
    }

    [pscustomobject][ordered]@{
        scenario = $current.scenario
        run = $current.run
        sample_id = $current.sample_id
        input_index = $current.input_index
        previous_status = $previous.status
        previous_score = $previous.score
        previous_rank = $previous.rank
        current_list = $current.result_list
        current_status = $current.status
        current_risk_score = $current.risk_score
        current_partial_score = $current.partial_score
        current_feature_coverage = $current.feature_coverage
        current_rank = $current.rank
        rank_change = $rankChange
        transition = $transition
        calibration_status = $current.calibration_status
    }
}

$lines = $comparison | ConvertTo-Csv -NoTypeInformation
$path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputCsv)
$bytes = [System.Text.Encoding]::UTF8.GetBytes(($lines -join "`n") + "`n")
$stream = [System.IO.File]::Open($path, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write)
try {
    $stream.Write($bytes, 0, $bytes.Length)
} finally {
    $stream.Dispose()
}
Write-Output "Compared $($comparison.Count) offline fixture rows."
