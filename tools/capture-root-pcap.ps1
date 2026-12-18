param(
    [string]$BaseUrl = "http://192.168.1.204",
    [ValidateRange(1, 10)]
    [int]$RootAttempts = 5,
    [ValidateRange(5, 90)]
    [int]$RequestTimeoutSeconds = 25,
    [string]$SerialPort = "",
    [switch]$SkipSerialCapture,
    [string]$Interface = "",
    [string]$WiresharkDir = "C:\Program Files\Wireshark"
)

$ErrorActionPreference = "Stop"

function Resolve-WiresharkTool {
    param([string]$ExeName)

    $cmd = Get-Command $ExeName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = @(
        (Join-Path $WiresharkDir $ExeName),
        (Join-Path ${env:ProgramFiles} "Wireshark\$ExeName"),
        (Join-Path ${env:ProgramFiles(x86)} "Wireshark\$ExeName")
    )
    foreach ($path in $candidates) {
        if ($path -and (Test-Path -LiteralPath $path)) {
            return $path
        }
    }
    return $null
}

$dumpcapPath = Resolve-WiresharkTool -ExeName "dumpcap.exe"
$tsharkPath = Resolve-WiresharkTool -ExeName "tshark.exe"

if (-not $dumpcapPath -and -not $tsharkPath) {
    throw "Neither dumpcap.exe nor tshark.exe was found. Install Wireshark (with Npcap) or pass -WiresharkDir."
}

$captureTool = if ($dumpcapPath) { $dumpcapPath } else { $tsharkPath }

$parsedUri = [System.Uri]$BaseUrl
$targetHost = $parsedUri.Host
$targetPort = if ($parsedUri.IsDefaultPort) { 80 } else { $parsedUri.Port }

# Resolve the local Windows network interface used to reach $targetHost.
if (-not $Interface) {
    try {
        $route = Find-NetRoute -RemoteIPAddress $targetHost -ErrorAction Stop |
            Sort-Object -Property RouteMetric, InterfaceMetric |
            Select-Object -First 1
        if ($route -and $route.InterfaceAlias) {
            $Interface = $route.InterfaceAlias
        }
    }
    catch {
        Write-Warning "Could not auto-detect route interface for ${targetHost}: $($_.Exception.Message)"
    }
}

if (-not $Interface) {
    Write-Host "Available capture interfaces:"
    & $captureTool -D
    $Interface = Read-Host "Enter interface index or name from the list above"
    if (-not $Interface) {
        throw "A capture interface is required."
    }
}

$runStamp = Get-Date -Format "yyyyMMdd-HHmmss"
$pcapDir = Join-Path $PSScriptRoot "pcap-$runStamp"
[void](New-Item -ItemType Directory -Path $pcapDir)

$pcapFile = Join-Path $pcapDir "root-capture.pcapng"
$captureLog = Join-Path $pcapDir "capture-stderr.log"
$captureOutLog = Join-Path $pcapDir "capture-stdout.log"
$captureFilter = "host $targetHost and tcp port $targetPort"

Write-Host "Capture tool:  $captureTool"
Write-Host "Interface:     $Interface"
Write-Host "Filter:        $captureFilter"
Write-Host "PCAP output:   $pcapFile"

$captureArgString = ('-i "{0}" -f "{1}" -w "{2}"' -f $Interface, $captureFilter, $pcapFile)

$captureProc = Start-Process -FilePath $captureTool `
    -ArgumentList $captureArgString `
    -NoNewWindow `
    -PassThru `
    -RedirectStandardOutput $captureOutLog `
    -RedirectStandardError $captureLog

# Give dumpcap/tshark a moment to open the Npcap handle before sending HTTP traffic.
Start-Sleep -Seconds 2
if ($captureProc.HasExited) {
    $errText = if (Test-Path -LiteralPath $captureLog) { Get-Content -LiteralPath $captureLog -Raw } else { "" }
    throw "Packet capture exited immediately (code $($captureProc.ExitCode)). $errText"
}

try {
    $collectorScript = Join-Path $PSScriptRoot "collect-ap-diagnostics.ps1"
    $collectorArgs = @(
        "-NoProfile",
        "-ExecutionPolicy", "Bypass",
        "-File", $collectorScript,
        "-BaseUrl", $BaseUrl,
        "-RootAttempts", $RootAttempts,
        "-RequestTimeoutSeconds", $RequestTimeoutSeconds
    )
    if ($SkipSerialCapture) {
        $collectorArgs += "-SkipSerialCapture"
    }
    elseif ($SerialPort) {
        $collectorArgs += @("-SerialPort", $SerialPort)
    }

    & powershell @collectorArgs
}
finally {
    Start-Sleep -Seconds 1
    if ($captureProc -and -not $captureProc.HasExited) {
        try {
            $captureProc.CloseMainWindow() | Out-Null
        }
        catch {}
        Start-Sleep -Milliseconds 500
        if (-not $captureProc.HasExited) {
            Stop-Process -Id $captureProc.Id -Force -ErrorAction SilentlyContinue
        }
        $captureProc.WaitForExit(5000) | Out-Null
    }
}

if (-not (Test-Path -LiteralPath $pcapFile) -or (Get-Item -LiteralPath $pcapFile).Length -eq 0) {
    $errText = if (Test-Path -LiteralPath $captureLog) { Get-Content -LiteralPath $captureLog -Raw } else { "" }
    Write-Warning "PCAP file is missing or empty. Capture stderr: $errText"
    return
}

Write-Host "Saved PCAP: $pcapFile ($((Get-Item -LiteralPath $pcapFile).Length) bytes)"

if ($tsharkPath) {
    $summaryPath = Join-Path $pcapDir "tcp-summary.txt"
    $anomaliesPath = Join-Path $pcapDir "tcp-anomalies.txt"
    $packetsCsvPath = Join-Path $pcapDir "packets.csv"

    Write-Host "Generating tshark summaries..."

    $convOutput = & $tsharkPath -r $pcapFile -q -z conv,tcp 2>&1
    $convOutput | Set-Content -LiteralPath $summaryPath -Encoding utf8

    $anomalyFilter = "tcp.analysis.flags || tcp.flags.reset == 1 || tcp.flags.fin == 1"
    $anomalyOutput = & $tsharkPath -r $pcapFile -Y $anomalyFilter `
        -T fields `
        -e frame.number -e frame.time_relative -e tcp.stream `
        -e ip.src -e tcp.srcport -e ip.dst -e tcp.dstport `
        -e tcp.len -e tcp.window_size -e tcp.flags.str `
        -e _ws.col.Info 2>&1
    $anomalyOutput | Set-Content -LiteralPath $anomaliesPath -Encoding utf8

    $csvHeader = "frame,time_rel,stream,src,srcport,dst,dstport,tcp_len,win,flags,info"
    $csvRows = & $tsharkPath -r $pcapFile -T fields -E "separator=," -E "quote=d" `
        -e frame.number -e frame.time_relative -e tcp.stream `
        -e ip.src -e tcp.srcport -e ip.dst -e tcp.dstport `
        -e tcp.len -e tcp.window_size -e tcp.flags.str `
        -e _ws.col.Info 2>&1
    @($csvHeader) + $csvRows | Set-Content -LiteralPath $packetsCsvPath -Encoding utf8

    Write-Host "TCP conversations: $summaryPath"
    Write-Host "TCP anomalies:     $anomaliesPath"
    Write-Host "Packet CSV:        $packetsCsvPath"
}
