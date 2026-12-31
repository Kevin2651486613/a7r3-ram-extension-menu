#requires -Version 5.1
<#
.SYNOPSIS
  Rebuild A7R3 SD Card Installer from the staged upstream checkout.

.DESCRIPTION
  Order matters: prepare_runtime wipes/recreates build\runtime, so the camera
  worker must be rebuilt afterwards. This script stops on the first failure.
  It never performs any camera flash operation; all work is local file
  staging, PyInstaller builds, tests output copying and release packaging.
#>
param([switch]$SkipTests)

# Windows PowerShell treats native stderr as a terminating error when
# ErrorActionPreference=Stop. Python's unittest/tool logs use stderr, so keep
# this at Continue and check $LASTEXITCODE explicitly after every command.
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location -LiteralPath $root
$python = Join-Path $root '.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) {
    throw "未找到 .venv。请先按 README.md 创建虚拟环境并安装 requirements-build.txt。"
}

function Invoke-Step([string]$label, [string]$script, [string[]]$scriptArgs = @()) {
    Write-Host "=== $label ===" -ForegroundColor Cyan
    & $python $script @scriptArgs
    if ($LASTEXITCODE -ne 0) { throw "$label 失败（退出码 $LASTEXITCODE）" }
}

$repo = Join-Path (Split-Path -Parent $root) 'a7r3-ram-extension-menu'
if (-not (Test-Path -LiteralPath (Join-Path $repo 'sd_card\A7R3EXT\PLUGIN.SO'))) {
    # 上游仓库内布局：sd-installer/ 与 sd_card/ 同级，仓库根就是上级目录
    $parent = Split-Path -Parent $root
    if (Test-Path -LiteralPath (Join-Path $parent 'sd_card\A7R3EXT\PLUGIN.SO')) { $repo = $parent }
}
if (-not (Test-Path -LiteralPath (Join-Path $repo 'sd_card\A7R3EXT\PLUGIN.SO'))) {
    throw "找不到上游仓库或 SD 资源包：$repo。请先更新仓库并确认 sd_card/ 存在。"
}

Invoke-Step '1/6 暂存上游 SD 资源包与工作器根' 'tools\prepare_runtime.py' @('--repo', $repo)
Invoke-Step '2/6 冻结官方相机工作器' 'tools\build_worker.py' @('--clean')
Invoke-Step '3/6 生成应用图标' 'tools\make_icon.py'

# "python -m ..." cannot go through the script-only helper above, so run tests directly.
if (-not $SkipTests) {
    Write-Host '=== 4/6 自动测试 ===' -ForegroundColor Cyan
    & $python -m unittest discover -s tests
    if ($LASTEXITCODE -ne 0) { throw "unittest failed ($LASTEXITCODE)" }
    & $python tools\ui_smoke_test.py
    if ($LASTEXITCODE -ne 0) { throw "UI smoke test failed ($LASTEXITCODE)" }
    & $python tools\dialog_screenshots.py
    if ($LASTEXITCODE -ne 0) { throw "dialog screenshot render failed ($LASTEXITCODE)" }
    & $python tools\check_worker.py
    if ($LASTEXITCODE -ne 0) { throw "worker protocol check failed ($LASTEXITCODE)" }
    $env:A7R3_SD_DATA_DIR = Join-Path $root 'build\demo-data'
    & $python -m app.main --self-test
    if ($LASTEXITCODE -ne 0) { throw "source self-test failed ($LASTEXITCODE)" }
    Remove-Item Env:A7R3_SD_DATA_DIR -ErrorAction SilentlyContinue
}

Invoke-Step '5/6 构建单文件 GUI 可执行文件' 'tools\build_gui.py' @('--clean')

Write-Host '=== 6/6 组装发布目录 ===' -ForegroundColor Cyan
& $python tools\package_release.py
if ($LASTEXITCODE -ne 0) { throw "release packaging failed ($LASTEXITCODE)" }

Write-Host '完成。发布目录与 ZIP 位于 ..\release\' -ForegroundColor Green
