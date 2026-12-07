; =====================================================================
; Smart Encoder - script de instalacao Inno Setup
; Compilar: abrir no Inno Setup Compiler (6.x) e carregar em Build,
; ou "ISCC.exe installer.iss" na linha de comandos.
; Pre-requisito: ter o SmartEncoder.exe gerado em dist\ (python build.py)
; =====================================================================

#define MyAppName "Smart Encoder"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Smart Encoder"
#define MyAppExeName "SmartEncoder.exe"

[Setup]
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\Smart Encoder
DefaultGroupName=Smart Encoder
DisableProgramGroupPage=yes
ArchitecturesInstallIn64BitMode=x64compatible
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
Name: "installffmpeg"; Description: "Instalar o FFmpeg automaticamente (winget, requer internet)"; GroupDescription: "Dependencias:"; Flags: unchecked

[Files]
; Executavel principal (gerado por PyInstaller em dist\)
Source: "dist\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
; Dependencias locais incluidas (opcional): tudo o que estiver em deps\
Source: "deps\*"; DestDir: "{app}\deps"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
; Assets (opcional, para referencia junto ao executavel)
Source: "assets\app.ico"; DestDir: "{app}\assets"; Flags: ignoreversion skipifsourcedoesntexist
Source: "assets\logo.png"; DestDir: "{app}\assets"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\Desinstalar Smart Encoder"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Smart Encoder"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; Instalacao silenciosa e opcional do FFmpeg via winget.
; Nao aborta a instalacao se winget nao existir, ja estiver instalado,
; ou nao houver ligacao a internet (erros sao ignorados).
Filename: "{cmd}"; \
  Parameters: "/c winget install --id Gyan.FFmpeg -e --accept-source-agreements --accept-package-agreements"; \
  StatusMsg: "A instalar o FFmpeg (winget)..."; \
  Flags: runhidden waituntilterminated skipifdoesntexist; \
  Tasks: installffmpeg

; Oferece arrancar a aplicacao no fim.
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,Smart Encoder}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\deps"
Type: filesandordirs; Name: "{app}\assets"
