param(
    [string]$BaseUrl = "http://192.168.4.1",
    [ValidateRange(1, 10)]
    [int]$RootAttempts = 5,
    [ValidateRange(5, 90)]
    [int]$RequestTimeoutSeconds = 25,
    [string]$SerialPort = "",
    [ValidateRange(1200, 921600)]
    [int]$SerialBaudRate = 115200,
    [switch]$SkipSerialCapture
)

$ErrorActionPreference = "Stop"
$BaseUrl = $BaseUrl.TrimEnd('/')
$runStamp = Get-Date -Format "yyyyMMdd-HHmmss"
$outputDirectory = Join-Path $PSScriptRoot "ap-diagnostic-$runStamp"
[void](New-Item -ItemType Directory -Path $outputDirectory)

Add-Type -AssemblyName System.Net.Http
$handler = [System.Net.Http.HttpClientHandler]::new()
$handler.UseProxy = $false
$client = [System.Net.Http.HttpClient]::new($handler)
$client.Timeout = [System.Threading.Timeout]::InfiniteTimeSpan
$timeline = [System.Collections.Generic.List[object]]::new()
$statusSnapshots = [System.Collections.Generic.List[object]]::new()
$verboseWasEnabled = $null
$verboseStartedByScript = $false
$serialPortObject = $null
$serialPortUsed = ""
$serialBootBannerObserved = $false
$serialCaptureFile = Join-Path $outputDirectory 'serial-diagnostics.txt'

function Invoke-HttpCapture {
    param(
        [string]$Method,
        [string]$Path,
        [string]$OutputPath,
        [int]$TimeoutSeconds = $RequestTimeoutSeconds
    )

    $uri = "$BaseUrl$Path"
    $request = [System.Net.Http.HttpRequestMessage]::new([System.Net.Http.HttpMethod]::new($Method), $uri)
    $cancellation = [System.Threading.CancellationTokenSource]::new([TimeSpan]::FromSeconds($TimeoutSeconds))
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $response = $null
    $stream = $null
    $file = $null
    $bytes = 0
    $errorText = $null
    $length = $null
    $contentType = $null
    $statusCode = $null

    try {
        $response = $client.SendAsync(
            $request,
            [System.Net.Http.HttpCompletionOption]::ResponseHeadersRead,
            $cancellation.Token
        ).GetAwaiter().GetResult()
        $statusCode = [int]$response.StatusCode
        if ($response.Content.Headers.ContentLength -ne $null) { $length = [long]$response.Content.Headers.ContentLength }
        if ($response.Content.Headers.ContentType) { $contentType = $response.Content.Headers.ContentType.ToString() }

        if ($OutputPath) {
            $file = [System.IO.File]::Open($OutputPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write, [System.IO.FileShare]::Read)
        }
        $stream = $response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
        $buffer = [byte[]]::new(8192)
        while (($read = $stream.ReadAsync($buffer, 0, $buffer.Length, $cancellation.Token).GetAwaiter().GetResult()) -gt 0) {
            $bytes += $read
            if ($file) { $file.Write($buffer, 0, $read) }
        }
    }
    catch {
        $errorText = $_.Exception.GetBaseException().Message
    }
    finally {
        $watch.Stop()
        if ($file) { $file.Dispose() }
        if ($stream) { $stream.Dispose() }
        if ($response) { $response.Dispose() }
        $request.Dispose()
        $cancellation.Dispose()
    }

    return [pscustomobject]@{
        time = (Get-Date).ToString('o')
        method = $Method
        path = $Path
        status = $statusCode
        elapsedMs = [math]::Round($watch.Elapsed.TotalMilliseconds, 1)
        bytesReceived = $bytes
        contentLength = $length
        contentType = $contentType
        outputFile = $OutputPath
        error = $errorText
    }
}

function Read-JsonCapture {
    param([string]$Path, [string]$Name)

    $bodyPath = Join-Path $outputDirectory "$Name.json"
    $result = Invoke-HttpCapture -Method GET -Path $Path -OutputPath $bodyPath
    $timeline.Add($result)
    if ($result.status -ne 200 -or $result.error) { return $null }

    try {
        $data = Get-Content -LiteralPath $bodyPath -Raw | ConvertFrom-Json
        return $data
    }
    catch {
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note="Could not parse $Path JSON"; error=$_.Exception.Message })
        return $null
    }
}

function Save-StatusSnapshot {
    param([string]$Name)

    $status = Read-JsonCapture -Path '/api/status' -Name $Name
    if ($status) {
        $statusSnapshots.Add([pscustomobject]@{
            name = $Name
            time = (Get-Date).ToString('o')
            firmware = $status.firmware
            build = $status.build
            apStarted = $status.apStarted
            apIp = $status.apIp
            apClients = $status.apClients
            staConnected = $status.staConnected
            staIp = $status.staIp
            staRssi = $status.staRssi
            httpRootRequests = $status.httpRootRequests
            httpRootLastBuildUs = $status.httpRootLastBuildUs
            httpRootMaxBuildUsSinceBoot = $status.httpRootMaxBuildUsSinceBoot
            httpRootLastSendUs = $status.httpRootLastSendUs
            httpRootMaxSendUsSinceBoot = $status.httpRootMaxSendUsSinceBoot
            httpRootLastBodyBytes = $status.httpRootLastBodyBytes
            httpRootMaxBodyBytesSinceBoot = $status.httpRootMaxBodyBytesSinceBoot
            httpRootLastStatusCode = $status.httpRootLastStatusCode
            httpRootLastHeaderRequestedBytes = $status.httpRootLastHeaderRequestedBytes
            httpRootLastHeaderAcceptedBytes = $status.httpRootLastHeaderAcceptedBytes
            httpRootLastHeaderWriteUs = $status.httpRootLastHeaderWriteUs
            httpRootMaxHeaderWriteUsSinceBoot = $status.httpRootMaxHeaderWriteUsSinceBoot
            httpRootLastBodyRequestedBytes = $status.httpRootLastBodyRequestedBytes
            httpRootLastBodyAcceptedBytes = $status.httpRootLastBodyAcceptedBytes
            httpRootLastBodyWriteUs = $status.httpRootLastBodyWriteUs
            httpRootMaxBodyWriteUsSinceBoot = $status.httpRootMaxBodyWriteUsSinceBoot
            httpRootLastWriteCalls = $status.httpRootLastWriteCalls
            httpLastRoute = $status.httpLastRoute
            httpLastDurationUs = $status.httpLastDurationUs
            httpMaxRoute = $status.httpMaxRoute
            httpMaxDurationUs = $status.httpMaxDurationUs
            loopLastDurationUs = $status.loopLastDurationUs
            loopMaxDurationUs = $status.loopMaxDurationUs
            loopTimingEventCount = $status.loopTimingEventCount
            heapFree = $status.heapFree
            heapLargestBlock = $status.heapLargestBlock
            heapFragmentationPercent = $status.heapFragmentationPercent
        })
    }
    return $status
}

function Read-SerialOutput {
    param([System.IO.Ports.SerialPort]$Port, [int]$Seconds = 2)

    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $output = [System.Text.StringBuilder]::new()
    while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
        if ($Port.BytesToRead -gt 0) { [void]$output.Append($Port.ReadExisting()) }
        Start-Sleep -Milliseconds 100
    }
    if ($Port.BytesToRead -gt 0) { [void]$output.Append($Port.ReadExisting()) }
    return $output.ToString()
}

function Send-SerialCommand {
    param([System.IO.Ports.SerialPort]$Port, [string]$Command, [int]$ReadSeconds = 2)

    [void]$Port.ReadExisting()
    $Port.WriteLine($Command)
    $output = Read-SerialOutput -Port $Port -Seconds $ReadSeconds
    Add-Content -LiteralPath $serialCaptureFile -Value ("`r`n===== {0} [{1}] =====`r`n{2}" -f $Command, (Get-Date).ToString('o'), $output) -Encoding utf8
    return $output
}

function Invoke-SerialDiagnosticCapture {
    if ($SkipSerialCapture) {
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note='Serial diagnostic capture skipped by request' })
        return
    }

    $ports = [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object
    if (-not $SerialPort) {
        if ($ports.Count -eq 0) {
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note='No serial ports detected; serial capture skipped' })
            return
        }
        Write-Host "Detected serial ports: $($ports -join ', ')"
        $selectedPort = Read-Host 'Logger COM port (Enter to skip serial capture)'
        if (-not $selectedPort) {
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note='Serial capture skipped at prompt' })
            return
        }
        $SerialPort = $selectedPort
    }

    if ($ports -notcontains $SerialPort) {
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note="Serial port $SerialPort is not currently detected"; detectedPorts=$ports })
        Write-Warning "Serial port $SerialPort was not detected. Close any serial monitor and check the USB connection."
        return
    }

    $script:serialPortUsed = $SerialPort
    $captureStatusBefore = Read-JsonCapture -Path '/api/diag-capture/status' -Name 'diag-capture-before'
    $completedBefore = if ($captureStatusBefore) { [int]$captureStatusBefore.completed } else { -1 }
    $fileBefore = if ($captureStatusBefore) { [string]$captureStatusBefore.file } else { '' }
    $serialPortObject = [System.IO.Ports.SerialPort]::new($SerialPort, $SerialBaudRate)
    $serialPortObject.NewLine = "`n"
    $serialPortObject.ReadTimeout = 250
    $serialPortObject.WriteTimeout = 2000
    $serialPortObject.DtrEnable = $false
    $serialPortObject.RtsEnable = $false

    try {
        $serialPortObject.Open()
        Add-Content -LiteralPath $serialCaptureFile -Value ("Logger serial capture on {0} at {1} baud; {2}`r`n" -f $SerialPort, $SerialBaudRate, (Get-Date).ToString('o')) -Encoding utf8
        [void](Read-SerialOutput -Port $serialPortObject -Seconds 1)

        $commandOutput = Send-SerialCommand -Port $serialPortObject -Command 'diag capture' -ReadSeconds 2
        $serialBootBannerObserved = $commandOutput -match 'System initialization'
        if ($serialBootBannerObserved) {
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note='Firmware startup banner observed after opening serial port; opening the port may have reset the logger' })
        }
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; command='diag capture'; response=$commandOutput.Trim() })

        $captureStatus = $null
        $captureCompleted = $false
        for ($poll = 1; $poll -le 30; $poll++) {
            Start-Sleep -Seconds 2
            $captureStatus = Read-JsonCapture -Path '/api/diag-capture/status' -Name ("diag-capture-status-{0:D2}" -f $poll)
            $newSnapshotFile = $captureStatus -and $captureStatus.file -and ([string]$captureStatus.file -ne $fileBefore)
            $completionAdvanced = $completedBefore -lt 0 -or [int]$captureStatus.completed -gt $completedBefore
            if ($captureStatus -and -not $captureStatus.pending -and -not $captureStatus.writing -and
                ($newSnapshotFile -or $completionAdvanced)) {
                $captureCompleted = $true
                break
            }
        }
        if ($captureStatus) {
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='http'; path='/api/diag-capture/status'; capture=$captureStatus })
        }

        foreach ($command in @('status', 'loopevents', 'httperrors', 'diag status', 'verbose status')) {
            $output = Send-SerialCommand -Port $serialPortObject -Command $command -ReadSeconds 3
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; command=$command; response=$output.Trim() })
        }

        if ($captureCompleted -and $captureStatus.file) {
            $encodedPath = [uri]::EscapeDataString([string]$captureStatus.file)
            $snapshot = Invoke-HttpCapture -Method GET -Path "/download?path=$encodedPath" -OutputPath (Join-Path $outputDirectory 'diagnostic-snapshot.csv') -TimeoutSeconds 60
            $timeline.Add($snapshot)
        }
    }
    catch {
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; port=$SerialPort; error=$_.Exception.GetBaseException().Message })
        Write-Warning "Serial diagnostic capture failed: $($_.Exception.GetBaseException().Message)"
    }
    finally {
        if ($serialPortObject -and $serialPortObject.IsOpen) { $serialPortObject.Close() }
        if ($serialPortObject) { $serialPortObject.Dispose() }
        $serialPortObject = $null
    }
}

try {
    Write-Host "Saving AP diagnostics under: $outputDirectory"
    Write-Host "Target: $BaseUrl | root attempts: $RootAttempts"

    $before = Save-StatusSnapshot -Name 'status-before'
    if (-not $before) {
        throw "Could not read /api/status. Confirm this PC is connected to the logger AP and retry."
    }

    $verbose = Read-JsonCapture -Path '/api/verbose' -Name 'verbose-before'
    if ($verbose) {
        $verboseWasEnabled = [bool]$verbose.enabled
        if (-not $verboseWasEnabled) {
            $start = Invoke-HttpCapture -Method POST -Path '/api/verbose/start' -OutputPath (Join-Path $outputDirectory 'verbose-start.json')
            $timeline.Add($start)
            if ($start.status -eq 200) { $verboseStartedByScript = $true }
        }
    }

    # A status request is a small-response control for each dashboard transfer.
    for ($i = 1; $i -le $RootAttempts; $i++) {
        $controlName = "status-control-$i"
        [void](Save-StatusSnapshot -Name $controlName)

        $htmlPath = Join-Path $outputDirectory ("root-{0:D2}.html" -f $i)
        $rootResult = Invoke-HttpCapture -Method GET -Path '/' -OutputPath $htmlPath
        $timeline.Add($rootResult)
        Write-Host ("GET / #{0}: HTTP {1}, {2} / {3} bytes, {4} ms{5}" -f $i, $rootResult.status, $rootResult.bytesReceived, $rootResult.contentLength, $rootResult.elapsedMs, $(if ($rootResult.error) { "; $($rootResult.error)" } else { '' }))

        [void](Save-StatusSnapshot -Name "status-after-root-$i")
        Start-Sleep -Seconds 1
    }

    foreach ($entry in @(
        @{ path='/api/loop-events'; name='loop-events' },
        @{ path='/api/http-errors'; name='http-errors' },
        @{ path='/api/verbose'; name='verbose-after' }
    )) {
        $result = Invoke-HttpCapture -Method GET -Path $entry.path -OutputPath (Join-Path $outputDirectory "$($entry.name).json")
        $timeline.Add($result)
    }

    $verboseDownload = Invoke-HttpCapture -Method GET -Path '/download-verbose' -OutputPath (Join-Path $outputDirectory 'verbose.csv')
    $timeline.Add($verboseDownload)

    Invoke-SerialDiagnosticCapture
}
catch {
    $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); note='Collector stopped'; error=$_.Exception.GetBaseException().Message })
    Write-Warning $_.Exception.GetBaseException().Message
}
finally {
    if ($serialPortObject -and $serialPortObject.IsOpen) { $serialPortObject.Close() }
    if ($serialPortObject) { $serialPortObject.Dispose() }

    if ($verboseStartedByScript) {
        $stopPath = Join-Path $outputDirectory 'verbose-stop.json'
        $stop = Invoke-HttpCapture -Method POST -Path '/api/verbose/stop' -OutputPath $stopPath
        $timeline.Add($stop)
    }

    $report = [pscustomobject]@{
        target = $BaseUrl
        startedAt = $runStamp
        finishedAt = (Get-Date).ToString('o')
        rootAttemptsRequested = $RootAttempts
        requestTimeoutSeconds = $RequestTimeoutSeconds
        serialPortRequested = $SerialPort
        serialPortUsed = $serialPortUsed
        serialBaudRate = $SerialBaudRate
        serialCaptureSkipped = [bool]$SkipSerialCapture
        serialBootBannerObserved = $serialBootBannerObserved
        verboseWasEnabled = $verboseWasEnabled
        verboseStartedByScript = $verboseStartedByScript
        statusSnapshots = $statusSnapshots
        requests = $timeline
    }
    $report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $outputDirectory 'report.json') -Encoding utf8
    $client.Dispose()
    $handler.Dispose()
    Write-Host "Collection finished. Share this directory when Codex is available again: $outputDirectory"
}
