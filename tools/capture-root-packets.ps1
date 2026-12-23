param(
    [string]$ApUrl = 'http://192.168.4.1',
    [string]$StaIp = '',
    [string]$SerialPort = '',
    [switch]$SkipSerialCapture,
    [ValidateRange(1,10)] [int]$RootAttempts = 5,
    [ValidateRange(90,360)] [int]$CaptureSeconds = 240,
    [ValidateRange(5,90)] [int]$RequestTimeoutSeconds = 20,
    [string]$DumpcapPath = 'C:\Program Files\Wireshark\dumpcap.exe',
    [int]$InterfaceNumber = 5,
    [int]$SerialBaudRate = 115200
)

$ErrorActionPreference = 'Stop'
$ApUrl = $ApUrl.TrimEnd('/')
if (-not (Test-Path -LiteralPath $DumpcapPath)) { throw "dumpcap not found at '$DumpcapPath'. Pass -DumpcapPath or install Wireshark/Npcap." }
if (([uri]$ApUrl).Host -notmatch '^\d{1,3}(\.\d{1,3}){3}$') { throw 'ApUrl must use an IPv4 address.' }
if ($StaIp -and $StaIp -notmatch '^\d{1,3}(\.\d{1,3}){3}$') { throw 'StaIp must be an IPv4 address.' }

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$outputDirectory = Join-Path $PSScriptRoot 'packet-captures'
[void](New-Item -ItemType Directory -Force -Path $outputDirectory)
$pcapPath = Join-Path $outputDirectory "root-$stamp.pcapng"
$reportPath = Join-Path $outputDirectory "root-$stamp.json"
$serialPath = Join-Path $outputDirectory "root-$stamp-serial.txt"
$serialEventsPath = Join-Path $outputDirectory "root-$stamp-serial-events.jsonl"
$dumpcapOut = Join-Path $outputDirectory "root-$stamp-dumpcap-out.txt"
$dumpcapErr = Join-Path $outputDirectory "root-$stamp-dumpcap-error.txt"
$filter = 'tcp port 80'

$timeline = [System.Collections.Generic.List[object]]::new()
$targetResults = [System.Collections.Generic.List[object]]::new()
$staIpSource = if ($StaIp) { 'parameter' } else { 'not detected yet' }
$staIpFromSerial = ''
$serialPortUsed = ''
$serialCaptureSkipped = [bool]$SkipSerialCapture
$serialPortObject = $null
$serialReader = $null
$serialReaderHandle = $null
$serialReaderState = $null
$serialResetObserved = $false

function Start-SerialCapture {
    if ($SkipSerialCapture) { return $false }
    $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object)
    if (-not $script:SerialPort) {
        if ($ports.Count -eq 0) {
            $script:serialCaptureSkipped = $true
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; note='No serial ports detected; skipped' })
            return $false
        }
        Write-Host "Serial ports: $($ports -join ', ')"
        $choice = Read-Host 'Logger COM port (Enter to skip serial capture)'
        if (-not $choice) {
            $script:serialCaptureSkipped = $true
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; note='Skipped at prompt' })
            return $false
        }
        $script:SerialPort = $choice
    }
    if ($ports -notcontains $SerialPort) {
        $script:serialCaptureSkipped = $true
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; note="Port $SerialPort is not available"; detectedPorts=$ports })
        Write-Warning "Serial port $SerialPort is unavailable. Close the serial monitor and retry."
        return $false
    }

    $script:serialPortObject = [System.IO.Ports.SerialPort]::new($SerialPort, $SerialBaudRate)
    $serialPortObject.NewLine = "`n"; $serialPortObject.ReadTimeout = 250; $serialPortObject.WriteTimeout = 2000
    # Keep both modem-control lines deasserted while opening COM. Some ESP32
    # adapters wire these lines to EN/IO0 and can reset the board on open.
    $serialPortObject.DtrEnable = $false; $serialPortObject.RtsEnable = $false
    try {
        $serialPortObject.Open()
        $script:serialPortUsed = $SerialPort
        Add-Content -LiteralPath $serialPath -Value "Continuous serial capture on $SerialPort at $SerialBaudRate baud; DTR/RTS held false; $(Get-Date -Format o)" -Encoding UTF8
        $script:serialReaderState = [hashtable]::Synchronized(@{
            Stop = $false
            Sync = [object]::new()
            Buffer = [System.Text.StringBuilder]::new()
            BootBanner = $false
            HttpReady = $false
            Error = ''
        })
        $script:serialReader = [System.Management.Automation.PowerShell]::Create()
        [void]$serialReader.AddScript({
            param($port,$state,$path)
            while (-not $state.Stop) {
                try {
                    if ($port.BytesToRead -gt 0) {
                        $data = $port.ReadExisting()
                        if ($data.Length -gt 0) {
                            [System.IO.File]::AppendAllText($path,$data,[System.Text.Encoding]::UTF8)
                            $event = @{ time=[datetimeoffset]::Now.ToString('o'); text=$data } | ConvertTo-Json -Compress
                            [System.IO.File]::AppendAllText($path.Replace('-serial.txt','-serial-events.jsonl'),$event+"`r`n",[System.Text.Encoding]::UTF8)
                            [System.Threading.Monitor]::Enter($state.Sync)
                            try { [void]$state.Buffer.Append($data) } finally { [System.Threading.Monitor]::Exit($state.Sync) }
                            if ($data.Contains('System initialization') -or $data.Contains('rst:0x')) { $state.BootBanner = $true }
                            if ($data.Contains('[HTTP] Dashboard and API are ready.')) { $state.HttpReady = $true }
                        }
                    } else { Start-Sleep -Milliseconds 10 }
                } catch {
                    $state.Error = $_.Exception.GetBaseException().Message
                    break
                }
            }
        }).AddArgument($serialPortObject).AddArgument($serialReaderState).AddArgument($serialPath)
        $script:serialReaderHandle = $serialReader.BeginInvoke()
        Start-Sleep -Milliseconds 700
        if ($serialReaderState.BootBanner) {
            $script:serialResetObserved = $true
            $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; event='boot banner observed while attaching COM; possible reset on port open' })
            Write-Warning 'Serial boot output appeared when COM opened. DTR/RTS were held false; waiting for web startup before probing.'
            $deadline = [datetime]::UtcNow.AddSeconds(30)
            while (-not $serialReaderState.HttpReady -and [datetime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 100 }
        }
        return $true
    } catch {
        $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; port=$SerialPort; error=$_.Exception.GetBaseException().Message })
        Write-Warning "Could not start continuous serial capture: $($_.Exception.GetBaseException().Message)"
        if ($serialPortObject -and $serialPortObject.IsOpen) { $serialPortObject.Close() }
        if ($serialPortObject) { $serialPortObject.Dispose() }
        $script:serialPortObject = $null
        return $false
    }
}

function Get-SerialBufferText {
    [System.Threading.Monitor]::Enter($serialReaderState.Sync)
    try { return $serialReaderState.Buffer.ToString() }
    finally { [System.Threading.Monitor]::Exit($serialReaderState.Sync) }
}

function Send-SerialDiagnosticCommand {
    param([string]$Command,[int]$WaitSeconds)
    if (-not $serialPortObject -or -not $serialPortObject.IsOpen -or -not $serialReaderState) { return '' }
    $startLength = 0
    [System.Threading.Monitor]::Enter($serialReaderState.Sync)
    try { $startLength = $serialReaderState.Buffer.Length }
    finally { [System.Threading.Monitor]::Exit($serialReaderState.Sync) }
    $sentAt = Get-Date
    $serialPortObject.WriteLine($Command)
    $timeline.Add([pscustomobject]@{ time=$sentAt.ToString('o'); interface='serial'; event='command sent'; command=$Command })
    Start-Sleep -Seconds $WaitSeconds
    $all = Get-SerialBufferText
    $reply = if ($all.Length -gt $startLength) { $all.Substring($startLength) } else { '' }
    $timeline.Add([pscustomobject]@{ time=(Get-Date).ToString('o'); interface='serial'; command=$Command; response=$reply.Trim() })
    return $reply
}

function Stop-SerialCapture {
    if ($serialReaderState) { Start-Sleep -Milliseconds 150 }
    if ($serialReaderState) { $serialReaderState.Stop = $true }
    if ($serialReader -and $serialReaderHandle) {
        try { [void]$serialReader.EndInvoke($serialReaderHandle) } catch {}
        $serialReader.Dispose()
    }
    if ($serialPortObject) {
        if ($serialPortObject.IsOpen) { $serialPortObject.Close() }
        $serialPortObject.Dispose()
    }
}

Add-Type -AssemblyName System.Net.Http
$handler = [System.Net.Http.HttpClientHandler]::new()
$handler.UseProxy = $false
$client = [System.Net.Http.HttpClient]::new($handler)
$client.Timeout = [System.Threading.Timeout]::InfiniteTimeSpan

function Invoke-HttpProbe {
    param([string]$BaseUrl, [string]$Path, [int]$TimeoutSeconds, [string]$OutputFile = '')
    $request = [System.Net.Http.HttpRequestMessage]::new([System.Net.Http.HttpMethod]::Get, "$BaseUrl$Path")
    $cancel = [System.Threading.CancellationTokenSource]::new([TimeSpan]::FromSeconds($TimeoutSeconds))
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $response = $null; $stream = $null; $status = $null; $length = $null; $bytes = [long]0; $errorText = $null
    $memory = [System.IO.MemoryStream]::new()
    try {
        $response = $client.SendAsync($request,[System.Net.Http.HttpCompletionOption]::ResponseHeadersRead,$cancel.Token).GetAwaiter().GetResult()
        $status = [int]$response.StatusCode
        if ($null -ne $response.Content.Headers.ContentLength) { $length = [long]$response.Content.Headers.ContentLength }
        $stream = $response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
        $buffer = [byte[]]::new(8192)
        while (($n=$stream.ReadAsync($buffer,0,$buffer.Length,$cancel.Token).GetAwaiter().GetResult()) -gt 0) {
            $memory.Write($buffer,0,$n); $bytes += $n
        }
        if ($OutputFile) { [System.IO.File]::WriteAllBytes($OutputFile,$memory.ToArray()) }
    } catch { $errorText=$_.Exception.GetBaseException().Message }
    finally {
        $watch.Stop(); $memory.Dispose()
        if ($stream) {$stream.Dispose()}; if ($response) {$response.Dispose()}
        $request.Dispose(); $cancel.Dispose()
    }
    $body = if ($Path -eq '/api/status' -and $bytes -le 1048576 -and $status -eq 200) { [System.Text.Encoding]::UTF8.GetString([System.IO.File]::ReadAllBytes($OutputFile)) } else { $null }
    [pscustomobject]@{ time=(Get-Date).ToString('o'); path=$Path; status=$status; elapsedMs=[math]::Round($watch.Elapsed.TotalMilliseconds,1); bytesReceived=$bytes; contentLength=$length; error=$errorText; body=$body; outputFile=$OutputFile }
}

function Invoke-NetworkTarget {
    param([string]$Name,[string]$BaseUrl)
    $BaseUrl=$BaseUrl.TrimEnd('/')
    $hostIp=([uri]$BaseUrl).Host
    $roots=[System.Collections.Generic.List[object]]::new()
    Write-Host "Testing $Name at $BaseUrl"
    for($i=1;$i -le $RootAttempts;$i++) {
        $rootFile=Join-Path $outputDirectory ("root-{0}-{1:D2}.html" -f $Name,$i)
        $r=Invoke-HttpProbe -BaseUrl $BaseUrl -Path '/' -TimeoutSeconds $RequestTimeoutSeconds -OutputFile $rootFile
        $r | Add-Member -NotePropertyName network -NotePropertyValue $Name
        $r | Add-Member -NotePropertyName address -NotePropertyValue $hostIp
        $r | Add-Member -NotePropertyName attempt -NotePropertyValue $i
        $roots.Add($r); $timeline.Add($r)
        Write-Host ("{0} root {1}/{2}: HTTP {3}; {4}/{5} bytes; {6} ms{7}" -f $Name,$i,$RootAttempts,$r.status,$r.bytesReceived,$r.contentLength,$r.elapsedMs,$(if($r.error){"; $($r.error)"}else{''}))
        Start-Sleep -Milliseconds 400
    }
    $statusFile=Join-Path $outputDirectory "root-$Name-status.json"
    $status=Invoke-HttpProbe -BaseUrl $BaseUrl -Path '/api/status' -TimeoutSeconds ([math]::Min($RequestTimeoutSeconds,15)) -OutputFile $statusFile
    $status | Add-Member -NotePropertyName network -NotePropertyValue $Name
    $status | Add-Member -NotePropertyName address -NotePropertyValue $hostIp
    $timeline.Add($status)
    $statusData=$null
    if($status.status -eq 200) {
        try {
            $statusData=Get-Content -LiteralPath $statusFile -Raw | ConvertFrom-Json
            $statusData | ConvertTo-Json -Depth 20 | Set-Content -LiteralPath (Join-Path $outputDirectory "root-$Name-status-parsed.json") -Encoding UTF8
            Write-Host ("{0} firmware/status: {1}; AP {2}; STA {3}; root body {4}/{5} bytes; handler {6} us" -f $Name,$statusData.firmware,$statusData.apIp,$statusData.staIp,$statusData.httpRootLastBodyAcceptedBytes,$statusData.httpRootLastBodyRequestedBytes,$statusData.httpLastDurationUs)
        } catch { $timeline.Add([pscustomobject]@{time=(Get-Date).ToString('o');network=$Name;note='Status JSON parse failed';error=$_.Exception.Message}) }
    }
    $targetResults.Add([pscustomobject]@{name=$Name;url=$BaseUrl;rootProbes=$roots;status=$status;statusData=$statusData})
    return $statusData
}

try {
    Write-Host "Capturing bounded port 80 traffic on interface $InterfaceNumber; artifacts: $outputDirectory"
    $arguments=@('-i',"$InterfaceNumber",'-f',"`"$filter`"",'-a',"duration:$CaptureSeconds",'-w',"`"$pcapPath`"")
    $capture=Start-Process -FilePath $DumpcapPath -ArgumentList $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput $dumpcapOut -RedirectStandardError $dumpcapErr
    Start-Sleep -Seconds 2
    if($capture.HasExited){$capture.Refresh();throw "dumpcap exited before probes began (code $($capture.ExitCode)). See $dumpcapErr"}

    if (Start-SerialCapture) {
        # Read STA's current address while the background reader continues
        # logging all COM traffic during the network probes.
        for ($attempt=1; $attempt -le 4 -and -not $script:StaIp -and -not $script:staIpFromSerial; $attempt++) {
            $wifiText=Send-SerialDiagnosticCommand -Command 'wifi status' -WaitSeconds 3
            $m=[regex]::Match($wifiText,'(?im)^\s*STA IP:\s*((?:\d{1,3}\.){3}\d{1,3})')
            if($m.Success -and $m.Groups[1].Value -ne '0.0.0.0') {
                $script:staIpFromSerial=$m.Groups[1].Value
                $script:staIpSource='serial wifi status'
            }
        }
    }

    $apStatus=Invoke-NetworkTarget -Name 'AP' -BaseUrl $ApUrl
    if(-not $StaIp -and $staIpFromSerial){$StaIp=$staIpFromSerial;$staIpSource='serial wifi status'}
    if(-not $StaIp -and $apStatus -and $apStatus.staIp -and $apStatus.staIp -ne '0.0.0.0'){$StaIp=[string]$apStatus.staIp;$staIpSource='AP /api/status'}
    if(-not $StaIp){$StaIp='192.168.1.204';$staIpSource='fallback address; override with -StaIp'}
    if($StaIp -eq ([uri]$ApUrl).Host){$timeline.Add([pscustomobject]@{time=(Get-Date).ToString('o');note='STA address equals AP address; duplicate STA probe skipped'})}
    else {[void](Invoke-NetworkTarget -Name 'STA' -BaseUrl "http://$StaIp")}

    if ($serialPortObject -and $serialPortObject.IsOpen) {
        foreach ($item in @(
            @{command='web status';seconds=3},
            @{command='status';seconds=8},
            @{command='loopevents';seconds=3},
            @{command='httperrors';seconds=3}
        )) { [void](Send-SerialDiagnosticCommand -Command $item.command -WaitSeconds $item.seconds) }
        $serialText=Get-SerialBufferText
        if($serialText -match '(?m)System initialization|rst:0x'){$script:serialResetObserved=$true}
        if($serialReaderState.Error){$timeline.Add([pscustomobject]@{time=(Get-Date).ToString('o');interface='serial';error=$serialReaderState.Error})}
    }

    $timeline | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $reportPath -Encoding UTF8
} catch {
    $timeline.Add([pscustomobject]@{time=(Get-Date).ToString('o');note='Collector error';error=$_.Exception.GetBaseException().Message})
    Write-Warning $_.Exception.GetBaseException().Message
} finally {
    Stop-SerialCapture
    $client.Dispose(); $handler.Dispose()
}

if($capture -and -not $capture.HasExited){Write-Host "Waiting for capture to finish ($CaptureSeconds seconds total)...";Wait-Process -Id $capture.Id}
if($capture){$capture.Refresh()}
$captureOutput=@($dumpcapOut,$dumpcapErr|ForEach-Object{if(Test-Path -LiteralPath $_){Get-Content -Raw -LiteralPath $_}})-join "`n"
$summary=[regex]::Match($captureOutput,'Packets captured:\s*(\d+)')
if(-not(Test-Path -LiteralPath $pcapPath) -or -not $summary.Success){Write-Warning "Capture may be incomplete. See $dumpcapErr"}
elseif([int]$summary.Groups[1].Value -eq 0){Write-Warning 'Capture completed with no port 80 packets.'}

$report=[pscustomobject]@{
    startedAt=$stamp;finishedAt=(Get-Date).ToString('o');apUrl=$ApUrl;staIp=$StaIp;staIpSource=$staIpSource
    interfaceNumber=$InterfaceNumber;captureFilter=$filter;captureSeconds=$CaptureSeconds;rootAttempts=$RootAttempts
    serialPortRequested=$SerialPort;serialPortUsed=$serialPortUsed;serialBaudRate=$SerialBaudRate;serialCaptureSkipped=$serialCaptureSkipped
    serialResetObserved=$serialResetObserved;serialReaderError=$(if($serialReaderState){$serialReaderState.Error}else{''})
    targets=$targetResults;timeline=$timeline
}
$report | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $reportPath -Encoding UTF8
@($pcapPath,$reportPath,$serialPath,$serialEventsPath) | Where-Object {Test-Path -LiteralPath $_} | ForEach-Object {Get-Item -LiteralPath $_} | Select-Object FullName,Length
Write-Host "STA address source: $staIpSource"
Write-Host "Serial reset banner observed: $serialResetObserved"
Write-Host "Serial capture overlapped the HTTP probes; timestamped chunks are in $serialEventsPath"
Write-Host "Capture filter: $filter"
Write-Host "Run this script once while connected to the AP and once while connected to the STA network. Share $outputDirectory when you are back online."

