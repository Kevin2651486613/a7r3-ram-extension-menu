@echo off
chcp 65001 >nul
cd /d "%~dp0"
echo === A7R3 v3.10 固化入口一键安装/升级工具 ===
python tools\install_persistent_entry.py install
echo.
pause
