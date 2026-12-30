[Setup]
AppId=blindicide.visor
AppName=Visor
AppVersion=0.1
AppPublisher=Ruslan Yakunin
AppPublisherURL=https://github.com/blindicide/visor
DefaultDirName={localappdata}\Programs\Visor
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\visor-gui.exe
SetupIconFile=visor.ico
WizardStyle=modern
OutputDir=..\dist
OutputBaseFilename=Visor-0.1-win64-setup
Compression=lzma2
SolidCompression=yes

[Files]
Source: "..\stage\bin\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"; Flags: unchecked

[Icons]
Name: "{userprograms}\Visor"; Filename: "{app}\visor-gui.exe"
Name: "{userdesktop}\Visor"; Filename: "{app}\visor-gui.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\visor-gui.exe"; Description: "Launch Visor"; Flags: nowait postinstall skipifsilent
