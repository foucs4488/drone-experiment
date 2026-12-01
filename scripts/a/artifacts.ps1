function Read-CsvEvidence {
    param([string]$Path, [string[]]$RequiredColumns = @())

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing CSV: $Path" }
    $bytes = [IO.File]::ReadAllBytes($Path)
    $decoder = New-Object Text.UTF8Encoding($false, $true)
    try {
        $text = $decoder.GetString($bytes)
    } catch [Text.DecoderFallbackException] {
        throw "Invalid UTF-8: $Path"
    }
    $bom = ''
    if ($text.StartsWith([string][char]0xFEFF, [StringComparison]::Ordinal)) {
        $bom = $text.Substring(0, 1)
        $text = $text.Substring(1)
    }
    if (-not $text.Length -or $text.Contains([string][char]0)) { throw "Empty CSV or NUL byte: $Path" }

    # Match complete logical records, so quoted commas and embedded newlines are data.
    $field = '(?<field>"(?:[^"]|"")*"|[^,"\r\n]*)'
    $recordPattern = [regex]::new('\G(?<record>' + $field + '(?:,' + $field + ')*)(?<eol>\r?\n|\z)',
        [Text.RegularExpressions.RegexOptions]::None, [TimeSpan]::FromSeconds(3))
    $canonical = New-Object Text.StringBuilder
    [void]$canonical.Append($bom)
    $position = 0
    $row = 0
    $emptyCells = 0
    $recordsWithEmptyCells = 0
    $requiredIndices = @()
    $header = @()
    while ($position -lt $text.Length) {
        $match = $recordPattern.Match($text, $position)
        $row++
        if (-not $match.Success -or -not $match.Length) { throw "Malformed CSV record $row in $Path" }
        $record = $match.Groups['record'].Value
        if (-not $record.Trim()) { throw "Blank CSV record $row in $Path" }
        $fields = @($match.Groups['field'].Captures | ForEach-Object {
            $raw = $_.Value
            if ($raw.StartsWith('"')) { $raw.Substring(1, $raw.Length - 2).Replace('""', '"') } else { $raw }
        })
        if ($row -eq 1) {
            $header = $fields
            if (@($header | Where-Object { -not $_.Trim() }).Count -or
                ($header | Group-Object | Where-Object Count -gt 1)) {
                throw "Blank or duplicate header column in $Path"
            }
            foreach ($column in $RequiredColumns) {
                $index = [Array]::IndexOf($header, $column)
                if ($index -lt 0) { throw "Missing required CSV column '$column' in $Path" }
                $requiredIndices += $index
            }
        } else {
            if ($fields.Count -ne $header.Count) { throw "Wrong column count on CSV record $row in $Path" }
            if ([string]::Join([char]0, $fields) -ceq [string]::Join([char]0, $header)) {
                throw "Repeated header on CSV record $row in $Path"
            }
            foreach ($index in $requiredIndices) {
                if (-not $fields[$index].Trim()) { throw "Empty required field on CSV record $row in $Path" }
            }
            $blanks = @($fields | Where-Object { -not $_.Trim() }).Count
            $emptyCells += $blanks
            if ($blanks) { $recordsWithEmptyCells++ }
        }
        [void]$canonical.Append($record)
        if ($match.Groups['eol'].Length) { [void]$canonical.Append([char]10) }
        $position += $match.Length
    }
    if ($row -lt 2) { throw "CSV has no data records: $Path" }

    $hash = [Security.Cryptography.SHA256]::Create()
    try {
        $sha = [BitConverter]::ToString($hash.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant()
    } finally {
        $hash.Dispose()
    }
    [pscustomobject]@{
        header = $header
        canonical = $canonical.ToString()
        bytes = $bytes.Length
        sha256 = $sha
        rows = $row - 1
        emptyCells = $emptyCells
        recordsWithEmptyCells = $recordsWithEmptyCells
    }
}

function Compare-CsvEvidence($Left, $Right) {
    if ($Left.sha256 -eq $Right.sha256) { return 'BYTE_IDENTICAL' }
    if ($Left.canonical -ceq $Right.canonical) { return 'LINE_ENDINGS_ONLY' }
    return 'DIFFERENT'
}

function New-CsvInventoryEntry([string]$File, $Csv, [string]$Blob = '') {
    [ordered]@{
        file = $File
        gitBlob = $Blob
        bytes = $Csv.bytes
        sha256 = $Csv.sha256
        rows = $Csv.rows
        columns = $Csv.header.Count
        emptyCells = $Csv.emptyCells
        recordsWithEmptyCells = $Csv.recordsWithEmptyCells
    }
}

function Write-NewEvidenceFile([string]$Path, [string]$Content) {
    # File.Move within the run directory publishes the completed file and refuses overwrite.
    $temp = "$Path.$([guid]::NewGuid().ToString('N')).tmp"
    try {
        [IO.File]::WriteAllText($temp, $Content, (New-Object Text.UTF8Encoding($false)))
        [IO.File]::Move($temp, $Path)
    } finally {
        [IO.File]::Delete($temp)
    }
}
