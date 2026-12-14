$proc = Start-Process -FilePath ".\main.exe" -PassThru
Start-Sleep -Seconds 2

try {
    Write-Host "`n=========================================="
    Write-Host "1. GET /api/state"
    Write-Host "=========================================="
    $res1 = Invoke-RestMethod -Uri "http://localhost:8080/api/state" -Method Get
    $res1 | ConvertTo-Json -Depth 4

    Write-Host "`n=========================================="
    Write-Host "2. POST /api/advance { minutes: 30 }"
    Write-Host "=========================================="
    $res2 = Invoke-RestMethod -Uri "http://localhost:8080/api/advance" -Method Post -Body '{"minutes": 30}' -ContentType "application/json"
    $res2 | ConvertTo-Json -Depth 4

    Write-Host "`n=========================================="
    Write-Host "3. POST /api/advance-next-event"
    Write-Host "=========================================="
    $res3 = Invoke-RestMethod -Uri "http://localhost:8080/api/advance-next-event" -Method Post
    $res3 | ConvertTo-Json -Depth 4

    Write-Host "`n=========================================="
    Write-Host "4. GET /api/log"
    Write-Host "=========================================="
    $res4 = Invoke-RestMethod -Uri "http://localhost:8080/api/log" -Method Get
    $res4 | ConvertTo-Json -Depth 4

    Write-Host "`n=========================================="
    Write-Host "5. POST /api/reset-demo"
    Write-Host "=========================================="
    $res5 = Invoke-RestMethod -Uri "http://localhost:8080/api/reset-demo" -Method Post
    $res5 | ConvertTo-Json -Depth 4

    Write-Host "`n=========================================="
    Write-Host "6. Validation: POST /api/advance with negative minutes"
    Write-Host "=========================================="
    try {
        Invoke-RestMethod -Uri "http://localhost:8080/api/advance" -Method Post -Body '{"minutes": -5}' -ContentType "application/json"
    } catch {
        Write-Host "Expected HTTP 400 error caught:" $_.Exception.Message
    }
} finally {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
}
