param(
    [Parameter(Mandatory = $true)][int]$ProcessId,
    [Parameter(Mandatory = $true)][string]$ExpectedExecutable,
    [Parameter(Mandatory = $true)][string]$OutputFile,
    [string]$Stage = 'after GUI action',
    [ValidateRange(2, 10)][int]$Samples = 3
)

# Read-only process observations. All GUI actions belong to the UI driver.
$ErrorActionPreference = 'Stop'
$expectedPath = [IO.Path]::GetFullPath($ExpectedExecutable)
$outputPath = [IO.Path]::GetFullPath($OutputFile)
if (Test-Path -LiteralPath $outputPath) { throw 'Use a fresh output file.' }
$worker = Get-Process -Id $ProcessId
if ($worker.Path -ine $expectedPath) { throw 'Process executable does not match the expected runtime.' }
if ($worker.MainWindowHandle -eq [IntPtr]::Zero) { throw 'Expected a GUI process with a main window.' }
$checks = @()
for ($index = 0; $index -lt $Samples; $index++) {
    $worker.Refresh()
    $checks += [ordered]@{
        utc = [DateTime]::UtcNow.ToString('o')
        responding = $worker.Responding
        cpu_seconds = $worker.TotalProcessorTime.TotalSeconds
        completed_utc = [DateTime]::UtcNow.ToString('o')
    }
    if ($index + 1 -lt $Samples) { Start-Sleep -Milliseconds 250 }
}
$failures = @($checks | Where-Object { -not $_.responding }).Count
$result = [ordered]@{
    stage = $Stage
    process_id = $ProcessId
    executable = $expectedPath
    executable_sha256 = (Get-FileHash -LiteralPath $expectedPath -Algorithm SHA256).Hash.ToLowerInvariant()
    process_started_utc = $worker.StartTime.ToUniversalTime().ToString('o')
    samples = $checks
    sustained_unresponsive = $failures -ge 2
}
$json = ConvertTo-Json -InputObject $result -Depth 6
[IO.File]::WriteAllText($outputPath, $json + "`n", [Text.UTF8Encoding]::new($false))
Write-Output $json
if ($result.sustained_unresponsive) { exit 1 }
