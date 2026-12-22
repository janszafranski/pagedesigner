; The Windows installer for just a... PAGEdesigner (JAN-977).
;
; Built by .github/workflows/windows.yml, which passes the version and the
; windeployqt'd directory in:
;
;   iscc /DAppVersion=2.612-03 /DSourceDir=C:\...\deploy /DOutputDir=C:\...\dist pagedesigner.iss
;
; Unsigned: Windows SmartScreen warns on first run ("More info" -> "Run anyway").
; Per-user by default so no administrator prompt; the wizard offers all users.

#ifndef AppVersion
  #error AppVersion is required (/DAppVersion=...)
#endif
#ifndef SourceDir
  #error SourceDir is required (/DSourceDir=...)
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
AppId={{5B0E6C1E-8E7A-4D5B-9C1F-0A9D2E7F3B41}
AppName=just a... PAGEdesigner
AppVersion={#AppVersion}
AppPublisher=janszafranski
AppPublisherURL=https://github.com/janszafranski/pagedesigner
DefaultDirName={autopf}\PAGEdesigner
DefaultGroupName=just a... PAGEdesigner
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=PAGEdesigner-{#AppVersion}-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\pagedesigner.exe

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\just a... PAGEdesigner"; Filename: "{app}\pagedesigner.exe"
Name: "{autodesktop}\just a... PAGEdesigner"; Filename: "{app}\pagedesigner.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\pagedesigner.exe"; Description: "{cm:LaunchProgram,just a... PAGEdesigner}"; Flags: nowait postinstall skipifsilent
