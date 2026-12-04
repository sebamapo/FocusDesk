#define AppVersion "0.9.2"
#ifndef AppSource
  #define AppSource SourcePath + "..\..\FocusDesk-0.9.2"
#endif
[Setup]
AppId={{8D1E4A8C-E012-4FC4-9FE3-8B1B57DFBD32}
AppName=FocusDesk
AppVersion={#AppVersion}
AppPublisher=FocusDesk
DefaultDirName={localappdata}\Programs\FocusDesk
DefaultGroupName=FocusDesk
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\..
OutputBaseFilename=FocusDesk-Setup
SetupIconFile=..\assets\focusdesk.ico
UninstallDisplayIcon={app}\versions\{#AppVersion}\FocusDesk.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
AppMutex=Local\FocusDesk.Application.Running
CloseApplications=no
RestartApplications=no
Uninstallable=not PortableCheck
CreateUninstallRegKey=not PortableCheck
[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"; Flags: unchecked; Check: not PortableCheck
[Files]
Source: "{#AppSource}\*"; DestDir: "{app}\versions\{#AppVersion}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "data\*,*.pdb"
[Icons]
Name: "{group}\FocusDesk"; Filename: "{app}\versions\{#AppVersion}\FocusDesk.exe"; IconFilename: "{app}\versions\{#AppVersion}\FocusDesk.exe"; Check: not PortableCheck
Name: "{autodesktop}\FocusDesk"; Filename: "{app}\versions\{#AppVersion}\FocusDesk.exe"; Tasks: desktopicon; Check: not PortableCheck
[Run]
Filename: "{app}\versions\{#AppVersion}\FocusDesk.exe"; Description: "Open FocusDesk"; Flags: nowait postinstall skipifsilent
[Code]
function PortableCheck: Boolean;
begin
  Result := ExpandConstant('{param:portable|0}') = '1';
end;
