; Installs Clippie for the current user only, so it needs no administrator.
; Built by .github/workflows/windows.yml with /DVersion=... and /DSource=...

[Setup]
AppId={{6E0D7F5B-3C0B-4C43-9B7E-0C1D2B9A7F41}
AppName=Clippie
AppVersion={#Version}
AppPublisher=ThermedWolf
AppPublisherURL=https://github.com/ThermedWolf/Clippie
DefaultDirName={localappdata}\Programs\Clippie
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputBaseFilename=ClippieSetup-{#Version}
SetupIconFile=clippie.ico
UninstallDisplayIcon={app}\bin\clippie.exe
WizardStyle=modern

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "nl"; MessagesFile: "compiler:Languages\Dutch.isl"

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{userprograms}\Clippie"; Filename: "{app}\bin\clippie.exe"

[Registry]
; Clippie turns start on boot on and off itself; this only cleans up after it.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Clippie"; Flags: uninsdeletevalue dontcreatekey

[Run]
Filename: "{app}\bin\clippie.exe"; Description: "{cm:LaunchProgram,Clippie}"; Flags: postinstall nowait skipifsilent
; Clippie updates itself with /SILENT /RELAUNCH=yes.
Filename: "{app}\bin\clippie.exe"; Flags: nowait; Check: UpdatesItself

[UninstallRun]
Filename: "{app}\bin\clippie.exe"; Parameters: "--quit"; RunOnceId: "QuitClippie"

[Code]
const
  QuitTimeMs = 1500;

function UpdatesItself: Boolean;
begin
  Result := WizardSilent and (ExpandConstant('{param:RELAUNCH|no}') = 'yes');
end;

{ Windows cannot replace a program while it runs. }
procedure QuitClippie;
var
  Code: Integer;
begin
  if FileExists(ExpandConstant('{app}\bin\clippie.exe')) then
    if Exec(ExpandConstant('{app}\bin\clippie.exe'), '--quit', '', SW_HIDE, ewWaitUntilTerminated, Code) then
      Sleep(QuitTimeMs);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  QuitClippie;
  Result := '';
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usUninstall then
    Sleep(QuitTimeMs);
end;
