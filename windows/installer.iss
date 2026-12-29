; Installeur Inno Setup 6 — Pong 3D + Nibbles 3D
; Krackhead Productions — Windows 10/11 x64
; Compiler depuis la racine du dépôt, après windows/pack-windows.sh :
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" windows\installer.iss
;
; SourceDir est le dossier de ce script (windows/).
; Le stage portable est windows/dist/Pong3D-portable (produit par pack-windows.sh).
; pg_audio_fs.c cherche assets\audio dans le dossier de l'exécutable :
; le stage place donc assets\ à côté de Pong3D.exe, et WorkingDir = {app}.

#define MyAppName "Pong 3D + Nibbles 3D"
#define MyAppShortName "Pong 3D"
#define MyNibblesName "Nibbles 3D"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Krackhead Productions"
#define MyAppExeName "Pong3D.exe"
#define MyNibblesExeName "Nibbles3D.exe"
#define MyAppId "{{8F3C2A91-6B47-4E1D-9C58-A1D0E7B4F206}"

#ifndef StageDir
  #define StageDir "dist\Pong3D-portable"
#endif

#ifnexist StageDir + "\Pong3D.exe"
  #error Stage incomplet : Pong3D.exe absent. Lancer bash windows/pack-windows.sh
#endif
#ifnexist StageDir + "\assets\audio\manifest.txt"
  #error Stage incomplet : assets\audio\manifest.txt absent
#endif
#ifnexist StageDir + "\assets\audio\intro-bed.wav"
  #error Stage incomplet : assets\audio\intro-bed.wav absent
#endif
#ifnexist StageDir + "\assets\audio\sfx\manifest_sfx.json"
  #error Stage incomplet : assets\audio\sfx\manifest_sfx.json absent
#endif
#ifnexist StageDir + "\assets\audio\sfx\pong3d\frappe_raquette.wav"
  #error Stage incomplet : assets\audio\sfx\pong3d\frappe_raquette.wav absent
#endif
#ifnexist StageDir + "\assets\audio\sfx\commun\menu_selection.wav"
  #error Stage incomplet : assets\audio\sfx\commun\menu_selection.wav absent
#endif
#ifnexist StageDir + "\assets\audio\sfx\nibbles3d\pomme_collecte.wav"
  #error Stage incomplet : assets\audio\sfx\nibbles3d\pomme_collecte.wav absent
#endif
#ifnexist StageDir + "\assets\audio\sfx\pong3d\victoire_match.wav"
  #error Stage incomplet : assets\audio\sfx\pong3d\victoire_match.wav absent
#endif
#ifnexist StageDir + "\assets\fonts\Audiowide-Regular.ttf"
  #error Stage incomplet : assets\fonts\Audiowide-Regular.ttf absent
#endif
#ifnexist StageDir + "\installer.bat"
  #error Stage incomplet : installer.bat absent (contenu de windows/package.sh)
#endif

#define HasNibblesExe 0
#ifexist StageDir + "\" + MyNibblesExeName
  #define HasNibblesExe 1
#endif

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright=Copyright (C) Krackhead Productions
DefaultDirName={localappdata}\Krackhead Productions\Pong 3D
DefaultGroupName=Krackhead Productions
DisableProgramGroupPage=yes
OutputDir=dist
OutputBaseFilename=Pong3D-Nibbles3D-Setup-{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}
SetupLogging=yes
CloseApplications=yes
RestartIfNeededByRun=no
ChangesAssociations=no
AllowNoIcons=yes
DirExistsWarning=auto
UsePreviousAppDir=yes
VersionInfoCompany={#MyAppPublisher}
VersionInfoProductName={#MyAppName}
VersionInfoProductVersion={#MyAppVersion}
VersionInfoDescription=Installeur {#MyAppName}
SetupIconFile=pong3d.ico

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Tout le stage, y compris assets\audio au complet, à côté de Pong3D.exe.
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Pong 3D"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Comment: "Pong 3D — Krackhead Productions"
#if HasNibblesExe
Name: "{group}\Nibbles 3D"; Filename: "{app}\{#MyNibblesExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Comment: "Nibbles 3D — Krackhead Productions"
#else
Name: "{group}\Nibbles 3D"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--game nibbles"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Comment: "Nibbles 3D — Krackhead Productions"
#endif
Name: "{group}\Désinstaller {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Pong 3D"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Tasks: desktopicon
#if HasNibblesExe
Name: "{autodesktop}\Nibbles 3D"; Filename: "{app}\{#MyNibblesExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Tasks: desktopicon
#else
Name: "{autodesktop}\Nibbles 3D"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--game nibbles"; WorkingDir: "{app}"; IconFilename: "{app}\pong3d.ico"; Tasks: desktopicon
#endif

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,Pong 3D}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
function InitializeSetup(): Boolean;
begin
  Result := True;
end;
