; =====================================================================
; Smart Encoder v2 (C++/Qt) - instalador Inno Setup
; Pre-requisito: correr scripts\deploy.cmd (gera dist\SmartEncoder com
; o exe + DLLs do Qt + FFmpeg embutido).
; Compilar: ISCC.exe installer.iss
; =====================================================================

#define MyAppName "Smart Encoder"
#define MyAppVersion "2.0.0"
#define MyAppPublisher "Smart"
#define MyAppExeName "SmartEncoder.exe"

[Setup]
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\Smart Encoder
DefaultGroupName=Smart Encoder
DisableProgramGroupPage=yes
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
SetupIconFile=assets\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
OutputDir=installer_output
OutputBaseFilename=SmartEncoder-Setup-{#MyAppVersion}
PrivilegesRequired=admin

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Toda a pasta autonoma (exe + Qt + FFmpeg embutido)
Source: "dist\SmartEncoder\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\Desinstalar Smart Encoder"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,Smart Encoder}"; Flags: nowait postinstall skipifsilent
