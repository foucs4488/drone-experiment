#Requires -Version 5.1
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'a/artifacts.ps1')
. (Join-Path $PSScriptRoot 'a/verification.ps1')
$run = Join-Path $root ('build/a-verification/tool-tests/' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $run | Out-Null
$checks = New-Object 'Collections.Generic.List[string]'

function Assert-Result([string]$Name, [bool]$Condition) {
    if (-not $Condition) { throw "FAIL $Name" }
    $checks.Add("PASS $Name")
}

function Assert-Rejected([string]$Name, [scriptblock]$Action, [string]$Message) {
    $errorMessage = ''
    try { & $Action | Out-Null } catch { $errorMessage = $_.Exception.Message }
    Assert-Result $Name ($errorMessage -like "*$Message*")
}

try {
    $lf = [string][char]10
    $crlf = [string][char]13 + $lf
    $header = 'id,description,notes'
    $record = '1,"Tea, green","First' + $lf + 'Second"'
    $second = '2,"She said ""hello""",'
    $original = Join-Path $run 'original.csv'
    $crlfPath = Join-Path $run 'crlf.csv'
    $changed = Join-Path $run 'changed.csv'
    Write-NewEvidenceFile $original ((@($header, $record, $second, '') -join $lf))
    Write-NewEvidenceFile $crlfPath ((@($header, $record, $second, '') -join $crlf))
    Write-NewEvidenceFile $changed ((@($header, $record.Replace($lf, $crlf), $second, '') -join $lf))
    $csv = Read-CsvEvidence $original -RequiredColumns @('id', 'description')
    Assert-Result 'quoted comma, escaped quote, multiline and optional blank' (
        $csv.rows -eq 2 -and $csv.header.Count -eq 3 -and $csv.emptyCells -eq 1 -and $csv.recordsWithEmptyCells -eq 1)
    Assert-Result 'byte identity' ((Compare-CsvEvidence $csv (Read-CsvEvidence $original)) -eq 'BYTE_IDENTICAL')
    Assert-Result 'record line endings' ((Compare-CsvEvidence $csv (Read-CsvEvidence $crlfPath)) -eq 'LINE_ENDINGS_ONLY')
    Assert-Result 'embedded newline is meaningful' ((Compare-CsvEvidence $csv (Read-CsvEvidence $changed)) -eq 'DIFFERENT')

    $cases = @(
        @{ name = 'empty'; data = ''; error = 'Empty CSV' }
        @{ name = 'header-only'; data = "id,name"; error = 'no data records' }
        @{ name = 'duplicate-column'; data = "id,id$lf" + '1,tea'; error = 'duplicate header column' }
        @{ name = 'blank-column'; data = "id,$lf" + '1,tea'; error = 'Blank or duplicate header column' }
        @{ name = 'repeated-header'; data = "id,name$lf" + '"id","name"'; error = 'Repeated header' }
        @{ name = 'ragged'; data = "id,name$lf" + '1'; error = 'Wrong column count' }
        @{ name = 'missing-value'; data = "id,name$lf" + ',tea'; error = 'Empty required field' }
        @{ name = 'missing-column'; data = "key,name$lf" + '1,tea'; error = 'Missing required CSV column' }
        @{ name = 'invalid-quotes'; data = "id,name$lf" + '1,"tea"junk'; error = 'Malformed CSV record' }
        @{ name = 'blank-record'; data = "id,name$lf$lf" + '1,tea'; error = 'Blank CSV record' }
    )
    foreach ($case in $cases) {
        $path = Join-Path $run "$($case.name).csv"
        Write-NewEvidenceFile $path $case.data
        Assert-Rejected $case.name { Read-CsvEvidence $path -RequiredColumns @('id') } $case.error
    }
    Assert-Rejected 'missing file' { Read-CsvEvidence (Join-Path $run 'missing.csv') } 'Missing CSV'
    $broken = Join-Path $run 'invalid-encoding.csv'
    [IO.File]::WriteAllBytes($broken, [byte[]]@(0xC0, 0xAF))
    Assert-Rejected 'invalid UTF-8' { Read-CsvEvidence $broken } 'Invalid UTF-8'

    Assert-Rejected 'second publication' { Write-NewEvidenceFile $original 'replacement' } 'already exists'
    Assert-Result 'original bytes preserved' ((Get-FileHash -LiteralPath $original).Hash -eq $csv.sha256)

    $junit = Join-Path $run 'junit.xml'
    Write-NewEvidenceFile $junit @'
<testsuite>
  <testcase name="one" status="run"/>
  <testcase name="two" status="fail"><failure/></testcase>
  <testcase name="three" status="notrun"><skipped/></testcase>
  <testcase name="four" status="notrun"/>
</testsuite>
'@
    $statuses = @(Read-ACTestResult $junit @('one', 'two', 'three', 'four', 'five'))
    Assert-Result 'JUnit pass fail skip and not-run are distinct' (($statuses -join ',') -ceq 'PASS,FAIL,SKIP,NOT_RUN,NOT_RUN')
    Write-Host "PASS $($checks.Count) verification tool checks"
} catch {
    $checks.Add($_.Exception.Message)
    throw
} finally {
    Write-NewEvidenceFile (Join-Path $run 'results.txt') ($checks -join [Environment]::NewLine)
    Write-Host "Evidence: $run"
}
