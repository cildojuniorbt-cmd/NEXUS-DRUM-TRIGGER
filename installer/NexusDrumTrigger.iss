; Instalador do Nexus MDK1 para Windows (Inno Setup 6)
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SrcExe
  #define SrcExe "..\build\NexusDrumTrigger_artefacts\Release\Nexus MDK1.exe"
#endif

[Setup]
AppId={{6E2B4C1A-9D57-4F1E-A3B8-5C0D7E92F4A1}
AppName=Nexus MDK1
AppVersion={#AppVersion}
AppVerName=Nexus MDK1 {#AppVersion}
AppPublisher=Nexus Works Digital
AppPublisherURL=https://nexusworksdigital.github.io/nexus-drum-trigger/
AppSupportURL=https://nexusworksdigital.github.io/suporte.html
DefaultDirName={autopf}\Nexus Works Digital\Nexus MDK1
DefaultGroupName=Nexus Works Digital
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=NexusMDK1-Setup
SetupIconFile=..\assets\icon.ico
UninstallDisplayIcon={app}\Nexus MDK1.exe
UninstallDisplayName=Nexus MDK1
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
WizardStyle=modern
CloseApplications=yes

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na área de trabalho"; GroupDescription: "Atalhos:"

[InstallDelete]
Type: filesandordirs; Name: "{app}\Sounds"
; nome antigo do app (Nexus Drum Trigger)
Type: files; Name: "{app}\Nexus Drum Trigger.exe"
Type: files; Name: "{autoprograms}\Nexus Drum Trigger.lnk"
Type: files; Name: "{autodesktop}\Nexus Drum Trigger.lnk"

[Files]
Source: "{#SrcExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\sounds\*"; DestDir: "{app}\Sounds"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Nexus MDK1"; Filename: "{app}\Nexus MDK1.exe"
Name: "{autodesktop}\Nexus MDK1"; Filename: "{app}\Nexus MDK1.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Nexus MDK1.exe"; Description: "Abrir o Nexus MDK1 agora"; Flags: nowait postinstall skipifsilent
