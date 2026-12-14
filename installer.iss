; =====================================================================
; Smart Encoder v2 (C++/Qt) - instalador Inno Setup
; Pre-requisito: correr scripts\deploy.cmd (gera dist\SmartEncoder com
; o exe + DLLs do Qt + FFmpeg embutido).
; Compilar: ISCC.exe installer.iss
; =====================================================================

#define MyAppName "Smart Encoder"
#define MyAppVersion "2.20.3"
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
Name: "notchcodec"; Description: "Instalar codec NotchLC (exportacao nativa, sem Adobe)"; GroupDescription: "Codecs:"

[Files]
; Toda a pasta autonoma (exe + se_notchlc + Qt + FFmpeg embutido)
Source: "dist\SmartEncoder\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; Instalador do codec NotchLC (plugin QuickTime/AVI da Notch) - opcional
Source: "Plugins_NotchLC\NotchLC_Quicktime_AVI_Plugin_1.0.0.exe"; DestDir: "{app}\redist"; Flags: ignoreversion; Tasks: notchcodec

[Icons]
Name: "{group}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\Desinstalar Smart Encoder"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; Corre o instalador do codec NotchLC (o assistente da Notch aparece) se a tarefa estiver marcada
Filename: "{app}\redist\NotchLC_Quicktime_AVI_Plugin_1.0.0.exe"; Description: "Instalar codec NotchLC"; Tasks: notchcodec; Flags: postinstall skipifsilent
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,Smart Encoder}"; Flags: nowait postinstall skipifsilent
; Atualizacao automatica (instalacao silenciosa lancada pela propria app): volta a abrir
; o Smart Encoder ja atualizado, como o utilizador normal (nao como administrador).
Filename: "{app}\{#MyAppExeName}"; Flags: nowait runasoriginaluser; Check: WizardSilent
