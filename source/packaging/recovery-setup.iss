; NGITECH Recovery graphical installer (Inno Setup 6.3+)
; Built only by build-windows.ps1 from a tested, explicitly staged package.
#if Ver < EncodeVer(6,3,0)
  #error "Inno Setup 6.3 or later is required."
#endif
#ifndef AppVersion
  #error "Run build-windows.cmd -Installer to prepare the installation payload."
#endif
#ifndef NumericVersion
  #error "Missing NumericVersion."
#endif
#ifndef PackageDir
  #error "Missing PackageDir."
#endif
#ifndef ReleaseDir
  #error "Missing ReleaseDir."
#endif
#ifndef SetupFileBase
  #error "Missing SetupFileBase."
#endif

[Setup]
AppId={{6E989E82-A03D-4CDA-B1D5-59EF50138D8E}
AppName=NGITECH Recovery
AppVersion={#AppVersion}
AppPublisher=NGITECH Sp. z o.o.
AppPublisherURL=https://ngitech.org/
AppSupportURL=https://github.com/NGITECH-ORG
VersionInfoVersion={#NumericVersion}
VersionInfoProductName=NGITECH Recovery
VersionInfoProductVersion={#NumericVersion}
VersionInfoCompany=NGITECH Sp. z o.o.
VersionInfoDescription=NGITECH Recovery Setup
DefaultDirName={localappdata}\Programs\NGITECH Recovery
DefaultGroupName=NGITECH Recovery
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
UsePreviousAppDir=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
WizardStyle=modern
ShowLanguageDialog=yes
UsePreviousLanguage=no
Compression=lzma2
SolidCompression=yes
OutputDir={#ReleaseDir}
OutputBaseFilename={#SetupFileBase}
UninstallDisplayIcon={app}\NGITECH-Recovery.exe
; Never interrupt a running recovery operation via Restart Manager.
CloseApplications=no
RestartApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"; InfoBeforeFile: "installer-info.en.txt"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"; InfoBeforeFile: "installer-info.pl.txt"

[CustomMessages]
en.NGIDesktopShortcut=Create a desktop shortcut
pl.NGIDesktopShortcut=Utwórz skrót na pulpicie

[Tasks]
Name: "desktopicon"; Description: "{cm:NGIDesktopShortcut}"; Flags: unchecked

[Files]
; Exactly the generated application files and the public documentation.
Source: "{#PackageDir}\NGITECH-Recovery.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\ngi-recovery.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\README.pl.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\SECURITY.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\RELEASE-NOTES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\SHA256SUMS.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\docs\WINDOWS.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "{#PackageDir}\docs\WINDOWS.pl.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "{#PackageDir}\docs\LIMITATIONS.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "{#PackageDir}\docs\LIMITATIONS.pl.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "{#PackageDir}\tests\FIXTURE.md"; DestDir: "{app}\tests"; Flags: ignoreversion
Source: "{#PackageDir}\fixtures\synthetic-mft.raw"; DestDir: "{app}\fixtures"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\NGITECH Recovery"; Filename: "{app}\NGITECH-Recovery.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\NGITECH Recovery"; Filename: "{app}\NGITECH-Recovery.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
; Seed the default UI language for a new user without overriding a choice.
; Leave this harmless preference intact after uninstall; no saved data is removed.
Root: HKCU; Subkey: "Software\NGITECH\Recovery"; ValueType: string; ValueName: "Language"; ValueData: "{language}"; Flags: createvalueifdoesntexist

; Deliberately no [Run], [InstallDelete], or [UninstallDelete] section.
; No automatic scanning, no automatic elevation, no recursive removal of data.
