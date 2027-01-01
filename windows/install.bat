@echo off
setlocal
set DEST=%LOCALAPPDATA%\Pong3D
if not exist "%DEST%" mkdir "%DEST%"
copy /Y "%~dp0Pong3D.exe" "%DEST%\Pong3D.exe" >nul
rem pong3d_core.dll est un SDK separe : Pong3D.exe reste lie en statique.
for %%F in ("%~dp0*.dll") do (
  if /I not "%%~nxF"=="pong3d_core.dll" copy /Y "%%F" "%DEST%\" >nul
)
if exist "%~dp0assets\audio" (
  if not exist "%DEST%\assets" mkdir "%DEST%\assets"
  xcopy /E /I /Y "%~dp0assets\audio" "%DEST%\assets\audio" >nul
)
if not exist "%DEST%\assets\audio\sfx\pong3d\frappe_raquette.wav" (
  echo Sons introuvables dans %DEST%\assets\audio
  exit /b 1
)
if not exist "%DEST%\assets\audio\manifest.txt" (
  echo Manifeste audio introuvable dans %DEST%\assets\audio
  exit /b 1
)
echo Pong 3D installe dans %DEST%
echo Sons installes : %DEST%\assets\audio
type "%~dp0VERSION.txt"
powershell -NoProfile -Command "$s=(New-Object -COM WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Desktop')+'\Pong 3D.lnk'); $s.TargetPath='%DEST%\Pong3D.exe'; $s.WorkingDirectory='%DEST%'; $s.Save()"
echo Raccourci "Pong 3D" pose sur le bureau.
endlocal
