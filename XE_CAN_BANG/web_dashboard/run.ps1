# Script khởi động Web Monitor Xe Cân Bằng STM32F411
param(
    [int]$HttpPort = 8080,
    [int]$WsPort = 8766
)

Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host "  KHỞI ĐỘNG HỆ THỐNG GIÁM SÁT XE HAI BÁNH TỰ CÂN BẰNG (STM32F411)" -ForegroundColor Cyan
Write-Host "  URL Giao diện Web: http://127.0.0.1:$HttpPort" -ForegroundColor Green
Write-Host "  WebSocket Hub:     ws://127.0.0.1:$WsPort" -ForegroundColor Green
Write-Host "  Chỉ bind địa chỉ:  127.0.0.1 (Bảo mật nội bộ máy tính)" -ForegroundColor Yellow
Write-Host "======================================================================" -ForegroundColor Cyan

Set-Location -Path "$PSScriptRoot\backend"
python server.py --http-port $HttpPort --ws-port $WsPort $args
