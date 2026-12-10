@echo off
chcp 65001 > nul
title Web Monitor Xe Can Bang STM32F411

set HTTP_PORT=8080
set WS_PORT=8766

echo ======================================================================
echo   KHỞI ĐỘNG HỆ THỐNG GIÁM SÁT XE HAI BÁNH TỰ CÂN BẰNG (STM32F411)
echo   URL Giao diện Web: http://127.0.0.1:%HTTP_PORT%
echo   WebSocket Hub:     ws://127.0.0.1:%WS_PORT%
echo   Chỉ bind địa chỉ:  127.0.0.1 (Bảo mật nội bộ máy tính)
echo ======================================================================

cd /d "%~dp0backend"
python server.py --http-port %HTTP_PORT% --ws-port %WS_PORT% %*
pause
