@echo off
rem SET-logo_x64 設定小工具：自動提升權限，選單套用 / 解除鎖定。
rem 用法：set-logo.bat [圖檔路徑]   也可把圖檔拖曳到此檔案上。
chcp 65001 >nul
setlocal
cd /d "%~dp0"

net session >nul 2>&1
if errorlevel 1 goto elevate

set "EXE=%~dp0set-logo_x64.exe"
if not exist "%EXE%" set "EXE=%~dp0build\set-logo_x64.exe"
if not exist "%EXE%" goto noexe

set "IMG=%~1"
if not defined IMG set "IMG=%~dp0wrap-logo.png"
set SETLOGO_NOENTER=1

:menu
cls
echo ==== SET-logo_x64 帳戶頭像統一工具 ====
echo 來源圖檔：%IMG%
echo.
echo   [1] 套用（已套用且狀態一致則略過）
echo   [2] 解除鎖定
echo   [3] 查詢套用狀態
echo   [4] 強制重新套用
echo   [Q] 離開
echo.
choice /c 1234Q /n /m "請選擇："
if errorlevel 5 exit /b 0
if errorlevel 4 goto force
if errorlevel 3 goto status
if errorlevel 2 goto unlock

:apply
if not exist "%IMG%" goto noimg
start /wait "" "%EXE%" --source "%IMG%" --apply
goto done

:force
if not exist "%IMG%" goto noimg
start /wait "" "%EXE%" --source "%IMG%" --apply --force
goto done

:status
start /wait "" "%EXE%" --source "%IMG%" --status
goto done

:unlock
start /wait "" "%EXE%" --unlock
goto done

:done
echo.
echo 結束碼：%errorlevel%（0 = 成功）
pause
goto menu

:noimg
echo.
echo [錯誤] 找不到圖檔：%IMG%
pause
goto menu

:noexe
echo [錯誤] 找不到 set-logo_x64.exe，請先執行 build.bat 建置。
pause
exit /b 1

:elevate
powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0' -ArgumentList '""%~1""'"
exit /b
