[CmdletBinding()]
param(
    [string]$Address = 'http://192.168.4.1',
    [string]$Image,
    [switch]$Diagnose,
    [switch]$RetryServo,
    [string]$ReportDirectory = (Join-Path $env:LOCALAPPDATA 'Temp\slideguitar-diagnostics')
)
$ErrorActionPreference = 'Stop'
$controlToken = $null
Add-Type -AssemblyName System.Net.Http
$deviceUri = [Uri]$Address
if (-not $deviceUri.IsAbsoluteUri -or $deviceUri.Scheme -notin @('http','https') -or $deviceUri.UserInfo -or $deviceUri.Query -or $deviceUri.Fragment -or $deviceUri.AbsolutePath -ne '/') {
    throw 'Address must be a device origin such as http://192.168.4.1 or http://172.25.1.2:8081.'
}
$baseUrl = $deviceUri.GetLeftPart([UriPartial]::Authority)
$handler = New-Object System.Net.Http.HttpClientHandler
$handler.UseProxy = $false
$client = New-Object System.Net.Http.HttpClient($handler)
$client.Timeout = [TimeSpan]::FromSeconds(5)
function Request-Text([string]$Route, [string]$Method = 'GET') {
    $request = New-Object System.Net.Http.HttpRequestMessage([System.Net.Http.HttpMethod]::new($Method), ($baseUrl + $Route))
    if ($Method -eq 'POST') { $request.Headers.Add('X-Setup-Request','1') }
    if ($controlToken) { $request.Headers.Add('X-Control-Token',$controlToken) }
    try {
        $response = $client.SendAsync($request).GetAwaiter().GetResult()
        try {
            $text = $response.Content.ReadAsStringAsync().GetAwaiter().GetResult()
            if (-not $response.IsSuccessStatusCode) { throw "HTTP $([int]$response.StatusCode): $text" }
            return $text
        } finally { $response.Dispose() }
    } finally { $request.Dispose() }
}
function Get-Json([string]$Route) { return (Request-Text $Route | ConvertFrom-Json) }
function Save-Diagnostics {
    $report = [ordered]@{captured_at = (Get-Date).ToString('o'); address = $baseUrl}
    foreach ($entry in @(@('version','/version'),@('firmware','/firmware/info'),@('servo','/strum/state'),@('tuning','/strum/settings'),@('motor','/motor/state'),@('network','/network/state'))) {
        try { $text = Request-Text $entry[1]; $report[$entry[0]] = if ($entry[0] -eq 'version') { $text.Trim() } else { $text | ConvertFrom-Json } }
        catch { $report[$entry[0]] = @{request_error = $_.Exception.Message} }
    }
    New-Item -ItemType Directory -Path $ReportDirectory -Force | Out-Null
    $json = $report | ConvertTo-Json -Depth 12
    $reportPath = Join-Path $ReportDirectory ('esp32-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.json')
    [IO.File]::WriteAllText($reportPath,$json,[Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText((Join-Path $ReportDirectory 'latest.json'),$json,[Text.UTF8Encoding]::new($false))
    Write-Host "Diagnostic report: $reportPath"
    if ($report.servo.available -eq $true) { Write-Host 'PCA9685 available.' }
    elseif ($report.servo.error -eq 264) { Write-Host 'PCA9685 error 264: no I2C acknowledgement. Check 3.3 V logic power, common ground and SDA21/SCL14 for 1.0.51-dev and 1.0.52-dev; use -Diagnose -RetryServo on setup Wi-Fi to recheck without motion.' }
    elseif ($null -ne $report.servo.error) { Write-Host "PCA9685 error $($report.servo.error): $($report.servo.error_name), stage $($report.servo.error_stage)." }
    if ($report.servo.request_error) { throw 'ESP32 diagnostics could not be read. The report contains the connection error. Check the device address and Wi-Fi connection.' }
}
try {
    if ($RetryServo -and -not $Diagnose) { throw 'Use -Diagnose -RetryServo to explicitly stop motion and retry the PCA9685 connection.' }
    if ($Diagnose) {
        if ($RetryServo) { Request-Text '/servo/retry' 'POST' | Out-Null; Start-Sleep -Milliseconds 600 }
        Save-Diagnostics
        return
    }
    if (-not $Image) {
        $cmake = Get-Content -LiteralPath (Join-Path (Split-Path $PSScriptRoot -Parent) 'CMakeLists.txt') -Raw
        if ($cmake -notmatch 'set\(PROJECT_VER\s+"([0-9.]+-dev)"\)') { throw 'Pass -Image with the application .bin path.' }
        $Image = Join-Path $env:LOCALAPPDATA ("Temp\slideguitar-servo-playback-$($Matches[1])\build\esp32_ota.bin")
    }
    $imagePath = (Resolve-Path -LiteralPath $Image).Path
    $bytes = [IO.File]::ReadAllBytes($imagePath)
    if ($bytes.Length -lt 288 -or $bytes[0] -ne 0xE9 -or [BitConverter]::ToUInt16($bytes,12) -ne 0 -or [BitConverter]::ToUInt32($bytes,32) -ne 0xABCD5432L) {
        throw 'Select the ESP32 application esp32_ota.bin, not a bootloader, partition table, or merged flash image.'
    }
    $version = [Text.Encoding]::ASCII.GetString($bytes,48,32).Split([char]0)[0]
    $project = [Text.Encoding]::ASCII.GetString($bytes,80,32).Split([char]0)[0]
    $elfHash = [BitConverter]::ToString($bytes,176,32).Replace('-','').ToLowerInvariant()
    if ($project -ne 'esp32_ota' -or $version -notmatch '^[A-Za-z0-9._-]+$') { throw 'This is not a valid SlideGuitar ESP32 application.' }
    try { $info = Get-Json '/firmware/info' }
    catch { throw "Could not read $baseUrl/firmware/info. No firmware upload was attempted. Keep the ESP32 powered and check the address/network. For campus uploads use its control address on port 8080; older firmware needs setup Wi-Fi or the HTTPS downloader. This error does not identify the installed firmware version. Details: $($_.Exception.Message)" }
    if (-not $info.upload_supported -or $info.project -ne $project -or $bytes.Length -gt $info.max_bytes) { throw 'Device does not accept this application image.' }
    if ($info.version -eq $version -and $info.elf_sha256 -eq $elfHash) { Write-Host "Already running the exact $version build."; Save-Diagnostics; return }
    if ($info.control_session_required) {
        Request-Text '/motor/stop' 'POST' | Out-Null
        $session = Request-Text '/access/session' 'POST' | ConvertFrom-Json
        if ($session.token -notmatch '^[0-9a-f]{32}$') { throw 'Invalid control session from device.' }
        $controlToken = [string]$session.token
        $claimed = Request-Text '/access/claim' 'POST' | ConvertFrom-Json
        if (-not $claimed.owns_control) { throw 'Could not acquire update control. Stop playback and retry.' }
    }
    Write-Host "Updating $($info.version) -> $version ($($bytes.Length) bytes)."
    Write-Host 'Motion will stop. Startup slide calibration will stay disabled after the restart.'
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $imageHash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
    Write-Host "Image SHA-256: $imageHash"
    # No automatic upload retries: a lost response may mean the image already installed.
    $client.Dispose(); $handler = New-Object System.Net.Http.HttpClientHandler; $handler.UseProxy = $false
    $client = New-Object System.Net.Http.HttpClient($handler); $client.Timeout = [TimeSpan]::FromSeconds(150)
    $request = New-Object System.Net.Http.HttpRequestMessage([System.Net.Http.HttpMethod]::Post, ($baseUrl + '/firmware/update'))
    $request.Headers.Add('X-Setup-Request','1'); $request.Headers.Add('X-Expected-Version',[string]$info.version)
    if ($controlToken) { $request.Headers.Add('X-Control-Token',$controlToken) }
    $request.Content = [System.Net.Http.ByteArrayContent]::new($bytes)
    $request.Content.Headers.ContentType = [System.Net.Http.Headers.MediaTypeHeaderValue]::new('application/octet-stream')
    $uploadRejected = $null
    try {
        $response = $client.SendAsync($request).GetAwaiter().GetResult()
        try {
            $text = $response.Content.ReadAsStringAsync().GetAwaiter().GetResult()
            if (-not $response.IsSuccessStatusCode) { $uploadRejected = "Upload rejected: $text" }
            else { Write-Host 'Image accepted. Waiting for the ESP32 to restart on the selected network.' }
        } finally { $response.Dispose() }
    } catch { Write-Host "Upload response not confirmed: $($_.Exception.Message). Checking the running version without resending." }
    finally { $request.Dispose() }
    if ($uploadRejected) { Save-Diagnostics; throw $uploadRejected }
    $client.Dispose();$handler = New-Object System.Net.Http.HttpClientHandler;$handler.UseProxy = $false
    $client = New-Object System.Net.Http.HttpClient($handler);$client.Timeout = [TimeSpan]::FromSeconds(3)
    $watch = [Diagnostics.Stopwatch]::StartNew();$verified = $false
    while ($watch.Elapsed.TotalSeconds -lt 90) {
        Start-Sleep -Seconds 2
        try { $running = Get-Json '/firmware/info'; if ($running.version -eq $version -and $running.elf_sha256 -eq $elfHash) { $verified=$true;break } } catch {}
    }
    Save-Diagnostics
    if (-not $verified) { throw 'Update could not be verified after restart. Reconnect to the ESP32 and run this command with -Diagnose; do not assume installation succeeded.' }
    Write-Host "Verified running $version with the expected firmware hash."
} finally { $client.Dispose() }
