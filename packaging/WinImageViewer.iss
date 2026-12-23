; Build through build.sh --package so the version and executable are checked.
#ifndef AppVersion
  #error AppVersion must be supplied by build.sh --package
#endif
#ifndef SourceDir
  #error SourceDir must be supplied by build.sh --package
#endif
#ifndef AppExecutable
  #error AppExecutable must be supplied by build.sh --package
#endif
#ifndef PackageOutput
  #error PackageOutput must be supplied by build.sh --package
#endif

[Setup]
AppId={{59AF87CA-3319-4C19-9E21-493A9DBE69F2}
AppName=WinImageViewer
AppVersion={#AppVersion}
AppVerName=WinImageViewer {#AppVersion}
AppPublisher=ToolboxLite
AppPublisherURL=https://github.com/ToolboxLite/WinImageViewer
AppSupportURL=https://github.com/ToolboxLite/WinImageViewer/issues
AppUpdatesURL=https://github.com/ToolboxLite/WinImageViewer/releases
DefaultDirName={localappdata}\Programs\WinImageViewer
DefaultGroupName=WinImageViewer
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#PackageOutput}
OutputBaseFilename=WinImageViewer-{#AppVersion}-windows-x64-setup
SetupIconFile={#SourceDir}\res\icon.ico
UninstallDisplayIcon={app}\WinImageViewer.exe
UninstallDisplayName=WinImageViewer
WizardStyle=modern
Compression=none
CloseApplications=yes
CloseApplicationsFilter=WinImageViewer.exe
RestartApplications=no
SetupLogging=yes
ChangesAssociations=yes
VersionInfoVersion={#AppVersion}.0
VersionInfoProductName=WinImageViewer
VersionInfoProductVersion={#AppVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts"; Flags: unchecked

[Files]
Source: "{#AppExecutable}"; DestDir: "{app}"; DestName: "WinImageViewer.exe"; Flags: ignoreversion
Source: "{#SourceDir}\packaging\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
Root: HKCU; Subkey: "Software\Classes\WinImageViewer.Image"; ValueType: string; ValueData: "WinImageViewer Image"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\WinImageViewer.Image\DefaultIcon"; ValueType: string; ValueData: "{app}\WinImageViewer.exe,0"
Root: HKCU; Subkey: "Software\Classes\WinImageViewer.Image\shell\open\command"; ValueType: string; ValueData: """{app}\WinImageViewer.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\Applications\WinImageViewer.exe"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "WinImageViewer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Applications\WinImageViewer.exe\shell\open\command"; ValueType: string; ValueData: """{app}\WinImageViewer.exe"" ""%1"""
Root: HKCU; Subkey: "Software\yszln\WinImageViewer\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "WinImageViewer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\yszln\WinImageViewer\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "View and edit PNG, JPEG, BMP, GIF, TIFF and WebP images."
Root: HKCU; Subkey: "Software\yszln\WinImageViewer\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: "{app}\WinImageViewer.exe,0"
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "WinImageViewer"; ValueData: "Software\yszln\WinImageViewer\Capabilities"; Flags: uninsdeletevalue

#dim Extensions[10] {".png", ".jpg", ".jpeg", ".jfif", ".bmp", ".dib", ".gif", ".tif", ".tiff", ".webp"}
#define ExtensionIndex
#sub RegisterImageExtension
Root: HKCU; Subkey: "Software\Classes\{#Extensions[ExtensionIndex]}\OpenWithProgids"; ValueType: none; ValueName: "WinImageViewer.Image"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\Applications\WinImageViewer.exe\SupportedTypes"; ValueType: string; ValueName: "{#Extensions[ExtensionIndex]}"; ValueData: ""
Root: HKCU; Subkey: "Software\yszln\WinImageViewer\Capabilities\FileAssociations"; ValueType: string; ValueName: "{#Extensions[ExtensionIndex]}"; ValueData: "WinImageViewer.Image"
#endsub
#for {ExtensionIndex = 0; ExtensionIndex < DimOf(Extensions); ExtensionIndex++} RegisterImageExtension

[Icons]
Name: "{autoprograms}\WinImageViewer"; Filename: "{app}\WinImageViewer.exe"
Name: "{autodesktop}\WinImageViewer"; Filename: "{app}\WinImageViewer.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\WinImageViewer.exe"; Description: "Launch WinImageViewer"; Flags: nowait postinstall skipifsilent unchecked

[Code]
const
  ImageProgID = 'WinImageViewer.Image';
  AssociationBackup = 'Software\yszln\WinImageViewer\FileAssociations\';

function SupportedExtensions: TArrayOfString;
begin
  SetArrayLength(Result, {#DimOf(Extensions)});
#sub EmitImageExtension
  Result[{#ExtensionIndex}] := '{#Extensions[ExtensionIndex]}';
#endsub
#for {ExtensionIndex = 0; ExtensionIndex < DimOf(Extensions); ExtensionIndex++} EmitImageExtension
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Extensions: TArrayOfString;
  I: Integer;
  Key, Backup, Previous: String;
begin
  if CurStep <> ssPostInstall then
    Exit;
  Extensions := SupportedExtensions;
  for I := 0 to GetArrayLength(Extensions) - 1 do
  begin
    Key := 'Software\Classes\' + Extensions[I];
    Backup := AssociationBackup + Extensions[I];
    { Keep the original default across upgrades. Never change UserChoice. }
    if not RegValueExists(HKCU, Backup, 'HadDefault') then
    begin
      if RegQueryStringValue(HKCU, Key, '', Previous) then
      begin
        if not RegWriteStringValue(HKCU, Backup, 'PreviousProgID', Previous) then
          RaiseException('Could not save the previous association for ' + Extensions[I]);
        if not RegWriteDWordValue(HKCU, Backup, 'HadDefault', 1) then
          RaiseException('Could not save the previous association for ' + Extensions[I]);
      end
      else if not RegWriteDWordValue(HKCU, Backup, 'HadDefault', 0) then
        RaiseException('Could not save the previous association for ' + Extensions[I]);
    end;
    if not RegWriteStringValue(HKCU, Key, '', ImageProgID) then
      RaiseException('Could not register the association for ' + Extensions[I]);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Extensions: TArrayOfString;
  I: Integer;
  HadDefault: Cardinal;
  Key, Backup, Current, Previous: String;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  Extensions := SupportedExtensions;
  for I := 0 to GetArrayLength(Extensions) - 1 do
  begin
    Key := 'Software\Classes\' + Extensions[I];
    Backup := AssociationBackup + Extensions[I];
    { Restore only defaults still owned by this installation. }
    if RegQueryStringValue(HKCU, Key, '', Current) and
       (CompareText(Current, ImageProgID) = 0) and
       RegQueryDWordValue(HKCU, Backup, 'HadDefault', HadDefault) then
    begin
      if HadDefault = 1 then
      begin
        if RegQueryStringValue(HKCU, Backup, 'PreviousProgID', Previous) then
          RegWriteStringValue(HKCU, Key, '', Previous);
      end
      else
        RegDeleteValue(HKCU, Key, '');
    end;
    RegDeleteKeyIncludingSubkeys(HKCU, Backup);
  end;
  RegDeleteKeyIfEmpty(HKCU, 'Software\yszln\WinImageViewer\FileAssociations');
end;
