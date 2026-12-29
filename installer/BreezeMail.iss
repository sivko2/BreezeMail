; BreezeMail - Private Email Client: Windows 11 installer (Inno Setup 6).
; Built by the CMake target "installer", which passes:
;   /DSourceDir=<folder with BreezeMail.exe and the Qt runtime>
;   /DVersionFile=<generated breezemail_version.iss with BreezeMailVersion and BreezeMailBuild>

#ifdef VersionFile
  #include VersionFile
#endif

#ifndef BreezeMailVersion
  #define BreezeMailVersion "0.10"
#endif

#ifndef BreezeMailBuild
  #define BreezeMailBuild "0"
#endif

#ifndef SourceDir
  #define SourceDir "..\build\deploy"
#endif

#define BreezeMailName "BreezeMail"
#define BreezeMailFullName "BreezeMail - Private Email Client"
#define BreezeMailPublisher "Pronic Apps, Roman Verhovšek s.p."
#define BreezeMailExe "BreezeMail.exe"
#define BreezeMailAppId "9FC376E4-526C-43F5-9312-1E794C012E6C"

[Setup]
AppId={{{#BreezeMailAppId}}
AppName={#BreezeMailFullName}
AppVersion={#BreezeMailVersion}-b{#BreezeMailBuild}
AppVerName={#BreezeMailFullName} v{#BreezeMailVersion}-b{#BreezeMailBuild}
AppPublisher={#BreezeMailPublisher}
AppCopyright=Copyright © {#GetDateTimeString('yyyy', '', '')} {#BreezeMailPublisher}
VersionInfoVersion={#BreezeMailVersion}.{#BreezeMailBuild}.0
VersionInfoProductName={#BreezeMailFullName}
VersionInfoCompany={#BreezeMailPublisher}
VersionInfoDescription={#BreezeMailFullName} Setup
DefaultDirName={autopf}\{#BreezeMailName}
DisableDirPage=yes
DefaultGroupName={#BreezeMailName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
OutputBaseFilename=BreezeMailSetup-v{#BreezeMailVersion}-b{#BreezeMailBuild}
SetupIconFile=..\resources\icons\breezemail.ico
UninstallDisplayIcon={app}\{#BreezeMailExe}
UninstallDisplayName={#BreezeMailFullName}
WizardStyle=modern
WizardSmallImageFile=wizard-small-100.bmp,wizard-small-125.bmp,wizard-small-150.bmp,wizard-small-175.bmp,wizard-small-200.bmp
Compression=lzma2/max
SolidCompression=yes
CloseApplications=no
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
; Short texts: the window is lower than usual
english.SelectTasksLabel2=Select the additional tasks, then click Next.
english.FinishedHeadingLabel=[name] is installed
english.FinishedLabel=Start it from the Start menu.
english.FinishedLabelNoIcons=Start it from the Start menu.

[Tasks]
; No group title: it would push the check box out of the low window
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#BreezeMailName}"; Filename: "{app}\{#BreezeMailExe}"; Comment: "{#BreezeMailFullName}"
Name: "{autodesktop}\{#BreezeMailName}"; Filename: "{app}\{#BreezeMailExe}"; Comment: "{#BreezeMailFullName}"; Tasks: desktopicon

[Run]
; "Run BreezeMail" on the last page: unchecked by default, started with the installer's administrator rights
Filename: "{app}\{#BreezeMailExe}"; Description: "Run BreezeMail"; Flags: postinstall nowait skipifsilent unchecked

[Registry]
; Makes BreezeMail available for mailto: links under Settings > Apps > Default apps
Root: HKLM; Subkey: "Software\Classes\BreezeMail.mailto"; ValueType: string; ValueData: "BreezeMail mailto"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\BreezeMail.mailto"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""
Root: HKLM; Subkey: "Software\Classes\BreezeMail.mailto\DefaultIcon"; ValueType: string; ValueData: "{app}\{#BreezeMailExe},0"
Root: HKLM; Subkey: "Software\Classes\BreezeMail.mailto\shell\open\command"; ValueType: string; ValueData: """{app}\{#BreezeMailExe}"" ""%1"""
Root: HKLM; Subkey: "Software\Clients\Mail\BreezeMail"; ValueType: string; ValueData: "BreezeMail"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Clients\Mail\BreezeMail\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "BreezeMail"
Root: HKLM; Subkey: "Software\Clients\Mail\BreezeMail\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "{#BreezeMailFullName}"
Root: HKLM; Subkey: "Software\Clients\Mail\BreezeMail\Capabilities\URLAssociations"; ValueType: string; ValueName: "mailto"; ValueData: "BreezeMail.mailto"
Root: HKLM; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "BreezeMail"; ValueData: "Software\Clients\Mail\BreezeMail\Capabilities"; Flags: uninsdeletevalue

[UninstallDelete]
Type: dirifempty; Name: "{app}"

[Code]
const
  // Insert-after value that places a window above all non-topmost windows
  HWND_TOPMOST = -1;
  // SetWindowPos flags: keep the size and position
  SWP_NOSIZE = $0001;
  SWP_NOMOVE = $0002;
  // Registry key holding BreezeMail's settings, accounts and contacts
  SETTINGS_KEY = 'Software\BreezeMail\BreezeMail';
  // Parent key of the settings
  COMPANY_KEY = 'Software\BreezeMail';
  // Entry of the setting "Start at login", and what the Task Manager notes about it
  RUN_KEY = 'Software\Microsoft\Windows\CurrentVersion\Run';
  APPROVED_KEY = 'Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run';
  // Space around the icon in the upper right corner, in points
  ICON_SPACING = 10;
  // Additional space between the header of a page and the text below it, in points
  HEADER_SPACING = 6;
  // Height of the wizard in percent of the usual height
  HEIGHT_PERCENT = 60;

var
  // The user wants the downloaded language models deleted too (uninstall only)
  DeleteModels: Boolean;

function SetWindowPos(hWnd: HWND; hWndInsertAfter: HWND; X, Y, cx, cy: Integer; uFlags: UINT): BOOL;
  external 'SetWindowPos@user32.dll stdcall';

// Keeps a setup window above all other windows.
procedure MakeTopmost(Handle: HWND);
begin
  SetWindowPos(Handle, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE or SWP_NOMOVE);
end;

// Closes a running BreezeMail: first politely (it signs out and wipes its memory), then by force.
procedure StopBreezeMail(ExePath: String);
var
  ResultCode: Integer;
begin
  if FileExists(ExePath) then
  begin
    Exec(ExePath, '--quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
    Sleep(2500);
  end;
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /T /IM {#BreezeMailExe}', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Sleep(500);
end;

// Returns the uninstall command of an installed BreezeMail, or an empty string.
function InstalledUninstaller(): String;
var
  Key: String;
begin
  Result := '';
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{' + '{#BreezeMailAppId}' + '}_is1';
  if not RegQueryStringValue(HKLM, Key, 'UninstallString', Result) then
  begin
    RegQueryStringValue(HKCU, Key, 'UninstallString', Result);
  end;
end;

// True when the command line contains the given switch.
function HasSwitch(Name: String): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
  begin
    if CompareText(ParamStr(I), Name) = 0 then
    begin
      Result := True;
    end;
  end;
end;

// Places the icon in the upper right corner with the same space above, below and beside it.
procedure PlaceIcon();
var
  Side: Integer;
begin
  Side := WizardForm.MainPanel.Height - 2 * ScaleY(ICON_SPACING);
  WizardForm.WizardSmallBitmapImage.Stretch := True;
  WizardForm.WizardSmallBitmapImage.SetBounds(
    WizardForm.MainPanel.Width - Side - ScaleX(ICON_SPACING), ScaleY(ICON_SPACING), Side, Side);
end;

// Adds a small space between the header of the pages and the text below it. The last page has its own
// header and space (PlaceRunList).
procedure SpaceHeader();
begin
  WizardForm.PageDescriptionLabel.Top := WizardForm.PageDescriptionLabel.Top + ScaleY(HEADER_SPACING);
end;

// Lowers the wizard to a part of its usual height; the pages and buttons follow through their anchors.
procedure ReduceHeight();
var
  Removed: Integer;
begin
  Removed := WizardForm.Height * (100 - HEIGHT_PERCENT) div 100;
  WizardForm.Height := WizardForm.Height - Removed;
  WizardForm.Top := WizardForm.Top + Removed div 2;
end;

procedure InitializeWizard();
begin
  ReduceHeight();
  PlaceIcon();
  SpaceHeader();
  MakeTopmost(WizardForm.Handle);
end;

// Moves the "Run BreezeMail" check box right below the text of the last page.
procedure PlaceRunList();
begin
  // One line only (without "Click Finish to exit Setup"), so the check box fits below it
  WizardForm.FinishedLabel.Caption := 'Start it from the Start menu, or run it now:';
  WizardForm.AdjustLabelHeight(WizardForm.FinishedHeadingLabel);
  WizardForm.FinishedLabel.Top := WizardForm.FinishedHeadingLabel.Top + WizardForm.FinishedHeadingLabel.Height + ScaleY(8);
  WizardForm.AdjustLabelHeight(WizardForm.FinishedLabel);
  WizardForm.RunList.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height + ScaleY(8);
  WizardForm.RunList.Height := WizardForm.FinishedPage.ClientHeight - WizardForm.RunList.Top - ScaleY(4);
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  MakeTopmost(WizardForm.Handle);

  if CurPageID = wpFinished then
  begin
    PlaceRunList();
  end;
end;

// Before files are copied: stop BreezeMail and silently remove any installed version
// (its settings, accounts, contacts and language models are kept).
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Uninstaller: String;
  ResultCode: Integer;
  Tries: Integer;
begin
  Result := '';
  StopBreezeMail(ExpandConstant('{app}\{#BreezeMailExe}'));
  Uninstaller := RemoveQuotes(InstalledUninstaller());
  if (Uninstaller <> '') and FileExists(Uninstaller) then
  begin
    WizardForm.PreparingLabel.Caption := 'Removing the installed version of BreezeMail...';
    if not Exec(Uninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /KEEPSETTINGS', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    begin
      Result := 'The installed version of BreezeMail could not be removed: ' + SysErrorMessage(ResultCode);
    end;

    // The uninstaller deletes itself a moment after it has ended; new files must not mix with that
    Tries := 0;
    while FileExists(Uninstaller) and (Tries < 60) do
    begin
      Sleep(250);
      Tries := Tries + 1;
    end;
  end;
end;

procedure InitializeUninstallProgressForm();
begin
  MakeTopmost(UninstallProgressForm.Handle);
end;

// Asks whether the downloaded language models are deleted too. They are huge, so they stay unless the
// user says yes; an upgrade and a silent uninstall never delete them.
function AskDeleteModels(): Boolean;
begin
  Result := False;
  if not HasSwitch('/KEEPSETTINGS') and not UninstallSilent and DirExists(ExpandConstant('{localappdata}\BreezeMail\models')) then
  begin
    Result := SuppressibleMsgBox('Delete the downloaded language models too?' + #13#10#13#10
      + 'They are several GB. Choose No if you want to install BreezeMail again: then they need not be downloaded again.',
      mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    DeleteModels := AskDeleteModels();
    StopBreezeMail(ExpandConstant('{app}\{#BreezeMailExe}'));
  end;

  // A real uninstall also forgets the settings; an upgrade (/KEEPSETTINGS) keeps them
  if (CurUninstallStep = usPostUninstall) and not HasSwitch('/KEEPSETTINGS') then
  begin
    RegDeleteKeyIncludingSubkeys(HKCU, SETTINGS_KEY);
    RegDeleteKeyIfEmpty(HKCU, COMPANY_KEY);
    RegDeleteValue(HKCU, RUN_KEY, '{#BreezeMailName}');
    if DeleteModels then
    begin
      DelTree(ExpandConstant('{localappdata}\BreezeMail\models'), True, True, True);
    end;
    // Copies of opened attachments a program still held
    DelTree(ExpandConstant('{localappdata}\BreezeMail\opened'), True, True, True);
    RemoveDir(ExpandConstant('{localappdata}\BreezeMail'));
    RegDeleteValue(HKCU, APPROVED_KEY, '{#BreezeMailName}');
  end;
end;
