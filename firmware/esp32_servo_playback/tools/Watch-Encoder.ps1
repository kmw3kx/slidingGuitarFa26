# Observe only. No motor session, control claim, Stop or calibration request.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][uri]$Address,
    [ValidateRange(1,600)][int]$Seconds = 60,
    [string]$ReportDirectory = (Join-Path $env:LOCALAPPDATA 'Temp\slideguitar-diagnostics')
)
$ErrorActionPreference = 'Stop'
if (!$Address.IsAbsoluteUri -or $Address.Scheme -notin @('http','https') -or
    $Address.UserInfo -or $Address.Query -or $Address.Fragment -or $Address.AbsolutePath -ne '/') {
    throw 'Use a device origin such as http://192.168.4.1 or the campus diagnostics address on port 8081.'
}
Add-Type -AssemblyName System.Net.Http
New-Item -ItemType Directory -Force -Path $ReportDirectory | Out-Null
$file = Join-Path $ReportDirectory ("encoder-{0}.jsonl" -f (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$handler = New-Object System.Net.Http.HttpClientHandler
$handler.UseProxy = $false
$handler.AllowAutoRedirect = $false
$client = New-Object System.Net.Http.HttpClient($handler)
$client.Timeout = [TimeSpan]::FromSeconds(2)
$timer = [Diagnostics.Stopwatch]::StartNew()
$previous = $lastLine = $null
$samples = $missed = $active = 0
Write-Host "Read-only encoder log for $Seconds seconds. Ctrl+C stops logging. $file"
try {
    while ($timer.Elapsed.TotalSeconds -lt $Seconds) {
        $start = $timer.ElapsedMilliseconds
        try {
            $text = $client.GetStringAsync([uri]::new($Address,'/motor/state')).GetAwaiter().GetResult()
            $s = $text | ConvertFrom-Json
            if ($null -eq $s.clock_us -or $null -eq $s.position_counts -or !$s.mode) {
                throw 'Missing motor status fields.'
            }
        } catch {
            $missed++
            Write-Warning "Sample missed. $($_.Exception.GetBaseException().Message)"
            Start-Sleep -Milliseconds 300
            continue
        }
        $s | Add-Member -NotePropertyName sample_s -NotePropertyValue ([Math]::Round($timer.Elapsed.TotalSeconds,3))
        $s | ConvertTo-Json -Compress | Add-Content -LiteralPath $file -Encoding Ascii
        $samples++
        if ($s.running -or $s.busy) { $active++ }
        if ($previous -and $s.clock_us -lt $previous.clock_us) {
            Write-Warning 'ESP32 clock restarted. Counts before and after may use different origins.'
        }
        $line = '{0} dir={1} count={2} A/B={3}/{4} drive_active={5} startup_cal={6}' -f
            $s.mode,$s.direction,$s.position_counts,$s.encoder_a,$s.encoder_b,$s.running,$s.auto_calibration
        if ($s.faulted) { $line += " [$($s.fault_mode)] $($s.error)" }
        if ($s.calibrated) { $line += " span=$($s.max_counts)" }
        if ($line -ne $lastLine) { Write-Host "$($s.sample_s)s $line" }
        $lastLine = $line
        $previous = $s
        Start-Sleep -Milliseconds ([Math]::Max(10.0,80.0 - ($timer.ElapsedMilliseconds - $start)))
    }
} finally {
    $client.Dispose()
    Write-Host "$samples samples, $active running or busy, $missed missed. $file"
}
if (!$samples) { throw 'No motor data received. Check power, network and address.' }
