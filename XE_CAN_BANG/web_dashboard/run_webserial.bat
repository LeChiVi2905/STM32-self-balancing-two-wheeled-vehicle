@echo off
chcp 65001 > nul
title Bang dieu khien xe can bang (Web Serial)

rem Phuc vu thu muc web_dashboard tai 127.0.0.1 va mo trang bang Chrome/Edge.
rem Neu khong co Python, mo truc tiep webserial\index.html bang Chrome hoac Edge.
rem 8090 bi Flexera lmadmin chiem tren may thu.
set PORT=8383
cd /d "%~dp0"
start "" "http://127.0.0.1:%PORT%/webserial/index.html"
python -m http.server %PORT% --bind 127.0.0.1
pause
