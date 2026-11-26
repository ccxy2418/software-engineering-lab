param([int]$Port = 18081)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$database = Join-Path $root ('build/http-test-' + [guid]::NewGuid().ToString('N') + '.db')
$outLog = $database + '.out.log'
$errLog = $database + '.err.log'
$process = $null
try {
    $process = Start-Process -FilePath (Join-Path $root 'build/campus_server.exe') -ArgumentList @('--db',('"' + $database + '"'),'--port',"$Port",'--seed') -WindowStyle Hidden -PassThru -RedirectStandardOutput $outLog -RedirectStandardError $errLog
    $base = "http://127.0.0.1:$Port"
    $ready = $false
    for ($i=0; $i -lt 120; $i++) {
        if ($process.HasExited) { throw ('Server exited: ' + (Get-Content $errLog -Raw)) }
        try { $health = Invoke-RestMethod "$base/health" -TimeoutSec 1; $ready = $true; break } catch { Start-Sleep -Milliseconds 250 }
    }
    if (!$ready) { throw 'Server did not become ready' }
    $login = Invoke-RestMethod "$base/api/auth/login" -Method Post -ContentType 'application/json' -Body '{"username":"customer","password":"Demo12345!"}'
    $headers = @{ Authorization = "Bearer $($login.data.token)"; 'Idempotency-Key' = 'http-create' }
    $body = '{"store_id":1,"area_id":1,"address":"Dorm 101","expected_delivery_fee":200,"items":[{"dish_id":1,"quantity":1,"expected_price":1800}]}'
    $order = Invoke-RestMethod "$base/api/orders" -Method Post -Headers $headers -ContentType 'application/json' -Body $body
    $repeat = Invoke-RestMethod "$base/api/orders" -Method Post -Headers $headers -ContentType 'application/json' -Body $body
    if ($order.data.id -ne $repeat.data.id -or $order.data.amount -ne 2000) { throw 'HTTP idempotency or amount failed' }
    $headers['Idempotency-Key'] = 'http-pay'
    $paid = Invoke-RestMethod "$base/api/orders/$($order.data.id)/pay" -Method Post -Headers $headers -ContentType 'application/json' -Body '{}'
    if ($paid.data.state -ne 'pending_accept') { throw 'HTTP payment failed' }
    $bad = $false
    try { Invoke-RestMethod "$base/api/orders" -Method Get | Out-Null } catch { $bad = [int]$_.Exception.Response.StatusCode -eq 401 }
    if (!$bad) { throw 'Missing-token authorization check failed' }
    $dishes = Invoke-RestMethod "$base/api/dishes?store_id=1&price_min=1000&price_max=2000&open=1" -Headers $headers
    if ($dishes.data.Count -ne 2) { throw 'Combined query failed' }
    Write-Host 'PASS: HTTP health, login, order, retry, payment, authorization and combined query'
} finally {
    if ($process -and !$process.HasExited) { Stop-Process -Id $process.Id; $process.WaitForExit() }
    foreach ($file in @($database,($database+'-wal'),($database+'-shm'),$outLog,$errLog)) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}
