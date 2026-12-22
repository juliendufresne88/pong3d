; Installeur Inno Setup 6 — Pong 3D + Nibbles 3D
; Krackhead Productions — Windows 10/11 x64
; Compiler depuis la racine du dépôt, après windows/pack-windows.sh :
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" windows\installer.iss
;
; SourceDir est le dossier de ce script (windows/).
; Le stage portable est windows/dist/Pong3D-portable (produit par pack-windows.sh).

#define MyAppName "Pong 3D + Nibbles 3D"
#define MyAppShortName "Pong 3D"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Krackhead Productions"
#define MyAppExeName "Pong3D.exe"
#define MyAppId "{{8F3C2A91-6B47-4E1D-9C58-A1D0E7B4F206}"

#ifndef StageDir
  #define StageDir "dist\Pong3D-portable"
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
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Comment: "Pong 3D et Nibbles 3D — Krackhead Productions"
Name: "{group}\Désinstaller {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
function InitializeSetup(): Boolean;
begin
  Result := True;
end;
