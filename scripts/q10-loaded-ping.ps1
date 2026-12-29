# Windows PowerShell 5.1. Use the same target and Wi-Fi network in both runs.
[CmdletBinding()]
param(
    [ipaddress]$Target='211.97.94.136',
    [ipaddress]$Gateway,
    [ValidateRange(1,60)][int]$IdleSeconds=12,
    [ValidateRange(2,300)][int]$LoadSeconds=45,
    [ValidateRange(0,60)][int]$RecoverySeconds=10,
    [string]$OutputDir=$PSScriptRoot,
    [switch]$LoopbackTest
)
$ErrorActionPreference='Stop'
function Get-Q10Route([ipaddress]$Address) {
    $r=Find-NetRoute -RemoteIPAddress $Address.IPAddressToString |
        Where-Object { $_.DestinationPrefix } | Select-Object -First 1
    if (!$r) {throw "没有通往 $Address 的路由。"}
    return $r
}
function Get-Q10Counters {
    $nic=[Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces() |
        Where-Object { $_.Id -eq $script:adapterId } | Select-Object -First 1
    if (!$nic) {throw '测试期间网卡断开，请重新连接后复测。'}
    return $nic.GetIPv4Statistics()
}
function Get-Q10Summary($Rows,[string]$Field) {
    $v=@($Rows | ForEach-Object { $_.$Field } | Where-Object { $null -ne $_ } | Sort-Object)
    if (!$v.Count) {return '无成功回复'}
    $p50=$v[[math]::Ceiling($v.Count*0.5)-1]
    $p95=$v[[math]::Ceiling($v.Count*0.95)-1]
    return "中位 $p50  P95 $p95  峰值 $($v[-1]) ms  未成功 $($Rows.Count-$v.Count)/$($Rows.Count)"
}
if ($LoopbackTest) {
    $Gateway=$Target=[ipaddress]::Loopback
    $adapterId=([Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces() |
        Where-Object NetworkInterfaceType -eq Loopback | Select-Object -First 1).Id
} else {
    $outRoute=Get-Q10Route $Target
    if (!$Gateway) {
        $wifi=@(Get-NetAdapter -Physical | Where-Object { $_.Status -eq 'Up' -and $_.InterfaceType -eq 71 })
        $routes=@(Get-NetRoute -AddressFamily IPv4 -DestinationPrefix '0.0.0.0/0' |
            Where-Object { $_.InterfaceIndex -in $wifi.InterfaceIndex -and $_.NextHop -ne '0.0.0.0' })
        if ($routes.Count -ne 1) {throw "请先连接 Q10 Wi-Fi。外网目标当前走 $($outRoute.InterfaceAlias)。若有多张无线网卡，请用 -Gateway 指定 Q10 地址。"}
        $Gateway=[ipaddress]$routes[0].NextHop
    }
    $lan=Get-Q10Route $Gateway
    if ($outRoute.InterfaceIndex -ne $lan.InterfaceIndex -or $outRoute.NextHop -ne $Gateway.IPAddressToString) {
        throw "网关走 $($lan.InterfaceAlias)，外网目标走 $($outRoute.InterfaceAlias)，下一跳 $($outRoute.NextHop)。请检查 VPN、代理或其他默认路由，确保两路都经过 Q10。"
    }
    $adapterId=([guid](Get-NetAdapter -InterfaceIndex $lan.InterfaceIndex).InterfaceGuid).ToString('B')
    Write-Host "网卡 $($lan.InterfaceAlias)  网关 $Gateway  外网 $Target"
    [void](Read-Host '请核对网关属于 Q10，先暂停测速，按回车开始。看到负载提示后再手动开始下载或测速')
}
$name='Q10-ping-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')
if($LoopbackTest){ $name+='-loopback' }
$file=Join-Path $OutputDir ($name+'.csv')
$clock=[Diagnostics.Stopwatch]::StartNew()
$pending=New-Object Collections.ArrayList
$previous=Get-Q10Counters
$last=$clock.Elapsed.TotalSeconds
$results=New-Object Collections.ArrayList
$total=$IdleSeconds+$LoadSeconds+$RecoverySeconds
try {
    for ($i=0; $i -lt $total; $i++) {
        $wait=1000*$i-$clock.ElapsedMilliseconds
        if ($wait -gt 0) {Start-Sleep -Milliseconds $wait}
        if ($i -eq 0) {Write-Host "空闲基线 $IdleSeconds 秒，请勿测速"}
        if ($i -gt $IdleSeconds -and $i -lt ($IdleSeconds+$LoadSeconds) -and ($i-$IdleSeconds)%5 -eq 0) {
            Write-Host "负载窗口还剩 $($LoadSeconds+$IdleSeconds-$i) 秒"
        }
        if ($i -eq $IdleSeconds) {Write-Host "现在开始下载或测速，负载窗口 $LoadSeconds 秒" -ForegroundColor Green}
        if ($i -eq ($IdleSeconds+$LoadSeconds)) {Write-Host "请停止负载，继续测量恢复 $RecoverySeconds 秒"}
        $phase=if ($i -lt $IdleSeconds) {'idle'} elseif ($i -lt ($IdleSeconds+$LoadSeconds)) {'load'} else {'recovery'}
        $c=Get-Q10Counters
        $now=$clock.Elapsed.TotalSeconds
        $rx=$tx=$null
        if ($i -gt 0 -and $now -gt $last) {
            $rx=[math]::Round(($c.BytesReceived-$previous.BytesReceived)*8/1e6/($now-$last),2)
            $tx=[math]::Round(($c.BytesSent-$previous.BytesSent)*8/1e6/($now-$last),2)
        }
        $previous=$c
        $last=$now
        $row=[ordered]@{phase=$phase;second=$i;sent_at=(Get-Date -Format 'HH:mm:ss.fff');rx_Mbps=$null;tx_Mbps=$null}
        # Counters are for the interval that started at the preceding ping.
        if ($i -gt 0) {$results[$i-1].rx_Mbps=$rx; $results[$i-1].tx_Mbps=$tx}
        [void]$results.Add($row)
        foreach($side in 'lan','wan') {
            $ip=if($side -eq 'lan'){$Gateway}else{$Target}
            $ping=New-Object Net.NetworkInformation.Ping
            $row[$side+'_ms']=$null
            $row[$side+'_status']='Error'
            try {
                $task=$ping.SendPingAsync($ip,3000)
                [void]$pending.Add(@{ping=$ping;task=$task;row=$row;side=$side})
            } catch {$ping.Dispose()}
        }
    }
    $wait=1000*$total-$clock.ElapsedMilliseconds
    if ($wait -gt 0) {Start-Sleep -Milliseconds $wait}
    $c=Get-Q10Counters
    $elapsed=$clock.Elapsed.TotalSeconds-$last
    $results[$total-1].rx_Mbps=[math]::Round(($c.BytesReceived-$previous.BytesReceived)*8/1e6/$elapsed,2)
    $results[$total-1].tx_Mbps=[math]::Round(($c.BytesSent-$previous.BytesSent)*8/1e6/$elapsed,2)
    foreach ($p in $pending) {
        try {
            $answer=$p.task.GetAwaiter().GetResult()
            $p.row[$p.side+'_status']=$answer.Status.ToString()
            if ($answer.Status -eq 'Success') {$p.row[$p.side+'_ms']=[int]$answer.RoundtripTime}
        } catch {$p.row[$p.side+'_status']='Error'}
    }
} finally {
    foreach ($p in $pending) {$p.ping.Dispose()}
}
$data=@($results | ForEach-Object {[pscustomobject]$_})
$data | Export-Csv -LiteralPath $file -NoTypeInformation -Encoding UTF8 -NoClobber
foreach ($phase in 'idle','load','recovery') {
    $part=@($data | Where-Object phase -eq $phase)
    if (!$part.Count) {continue}
    Write-Host "$phase  网关 $(Get-Q10Summary $part 'lan_ms')"
    Write-Host "$phase  外网 $(Get-Q10Summary $part 'wan_ms')"
}
Write-Host "明细已保存到 $file"
if (!$LoopbackTest) {
    $after=Get-Q10Route $Target
    if ($after.InterfaceIndex -ne $lan.InterfaceIndex -or $after.NextHop -ne $Gateway.IPAddressToString) {
        Write-Warning '结束时外网路由已改变，请勿用这轮数据定位。'
    }
}
