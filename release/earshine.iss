; The Windows installer, made by release/windows.sh: for this person only, and without an administrator.
#ifndef Version
  #error Run release/windows.sh
#endif
#define Exe "earshine.exe"
#define Classes "Software\Classes"

[Setup]
AppId={{6F0B1C52-3D0E-4B7B-9C59-5B0C0F7E5A11}
AppName=Earshine
AppVersion={#Version}
AppVerName=Earshine {#Version}
VersionInfoVersion={#Version}
AppPublisherURL=https://github.com/seandearnaley/earshine
AppSupportURL=https://github.com/seandearnaley/earshine/issues
DefaultDirName={autopf}\Earshine
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
DisableProgramGroupPage=yes
DisableDirPage=auto
WizardStyle=modern dynamic
Compression=lzma2/max
SolidCompression=yes
ChangesAssociations=yes
UninstallDisplayIcon={app}\{#Exe}
UninstallDisplayName=Earshine
OutputDir={#Out}
OutputBaseFilename=Earshine-{#Version}-windows-x64-setup
#ifdef Icon
SetupIconFile={#Icon}
#endif
; A running Earshine is asked to close, and saves its list.
CloseApplications=yes
RestartApplications=no

[Messages]
ConfirmUninstall=Remove Earshine from this computer?%n%nYour lists, edits and visuals stay. They are in %1's own folder: AppData\Roaming\Earshine.

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; What an older or newer version had in them and this one does not. Only what is ours, each by its name: the folder may have been
; somebody's before, and somebody may have put a visual beside these. One that we no longer ship stays in this list.
Type: filesandordirs; Name: "{app}\visuals\beam"; Check: IsUpdate
Type: filesandordirs; Name: "{app}\visuals\corona"; Check: IsUpdate

[Files]
Source: "{#From}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Earshine"; Filename: "{app}\{#Exe}"
Name: "{autodesktop}\Earshine"; Filename: "{app}\{#Exe}"; Tasks: desktopicon

[Registry]
; "Open with" and Settings, Default apps offer Earshine. What opens music now stays what it was.
Root: HKA; Subkey: "{#Classes}\Earshine.Music"; ValueType: string; ValueData: "Music"; Flags: uninsdeletekey
Root: HKA; Subkey: "{#Classes}\Earshine.Music\DefaultIcon"; ValueType: string; ValueData: "{app}\{#Exe},0"
; Without "Player" Explorer opens nothing when more than 15 songs are chosen.
Root: HKA; Subkey: "{#Classes}\Earshine.Music\shell\open"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"
Root: HKA; Subkey: "{#Classes}\Earshine.Music\shell\open\command"; ValueType: string; ValueData: """{app}\{#Exe}"" ""%1"""
Root: HKA; Subkey: "{#Classes}\Applications\{#Exe}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "Earshine"; Flags: uninsdeletekey
Root: HKA; Subkey: "{#Classes}\Applications\{#Exe}\shell\open"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"
Root: HKA; Subkey: "{#Classes}\Applications\{#Exe}\shell\open\command"; ValueType: string; ValueData: """{app}\{#Exe}"" ""%1"""
Root: HKA; Subkey: "Software\Earshine"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Earshine\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Earshine"
Root: HKA; Subkey: "Software\Earshine\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Plays your music, with visuals"
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "Earshine"; ValueData: "Software\Earshine\Capabilities"; Flags: uninsdeletevalue
; Keys that were not there before go again when nothing else is in them: the inner one first, so it comes last.
#define Kind(E) \
  'Root: HKA; Subkey: "' + Classes + '\.' + E + '"; Flags: uninsdeletekeyifempty' + NewLine + \
  'Root: HKA; Subkey: "' + Classes + '\.' + E + '\OpenWithProgids"; Flags: uninsdeletekeyifempty' + NewLine + \
  'Root: HKA; Subkey: "' + Classes + '\.' + E + '\OpenWithProgids"; ValueType: string; ValueName: "Earshine.Music"; ValueData: ""; Flags: uninsdeletevalue' + NewLine + \
  'Root: HKA; Subkey: "' + Classes + '\Applications\' + Exe + '\SupportedTypes"; ValueType: string; ValueName: ".' + E + '"; ValueData: ""' + NewLine + \
  'Root: HKA; Subkey: "Software\Earshine\Capabilities\FileAssociations"; ValueType: string; ValueName: ".' + E + '"; ValueData: "Earshine.Music"'
#emit Kind('mp3')
#emit Kind('m4a')
#emit Kind('m4b')
#emit Kind('aac')
#emit Kind('flac')
#emit Kind('wav')
#emit Kind('m3u')
#emit Kind('m3u8')

[Run]
Filename: "{app}\{#Exe}"; Description: "{cm:LaunchProgram,Earshine}"; Flags: nowait postinstall skipifsilent

[Code]
function IsUpdate: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\{#Exe}'));
end;

// What runs cannot be removed: half of Earshine would stay behind. Installing asks Windows to close it, removing cannot.
function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and CheckForMutexes('Earshine') do
    Result := SuppressibleMsgBox('Earshine is still open. Close it, and then go on.', mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;
