@echo off
setlocal
set DEST=%LOCALAPPDATA%\Pong3D
if not exist "%DEST%" mkdir "%DEST%"
copy /Y "%~dp0Pong3D.exe" "%DEST%\Pong3D.exe" >nul
if exist "%~dp0*.dll" copy /Y "%~dp0*.dll" "%DEST%\" >nul
echo Pong 3D installe dans %DEST%
type "%~dp0VERSION.txt"
powershell -NoProfile -Command "$s=(New-Object -COM WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Desktop')+'\Pong 3D.lnk'); $s.TargetPath='%DEST%\Pong3D.exe'; $s.WorkingDirectory='%DEST%'; $s.Save()"
echo Raccourci "Pong 3D" pose sur le bureau.
endlocal
