@echo off
chcp 65001 >nul
cd /d "%~dp0"
echo === A7R3 v3.10 固化入口一键安装/升级工具 ===
echo [!] 本工具会修改相机内部闪存，存在变砖与失保风险；请确保电量充足且勿拔线！
python tools\install_persistent_entry.py install
echo.
pause
