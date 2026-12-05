; StreamPrelude - Windows installer (Inno Setup 6).
; Built by .github/scripts/Package-Windows.ps1, which passes:
;   /DAppVersion=x.y.z /DSourceDir=<release/<config>/streamprelude>
;   /DOutputDir=<release> /DOutputBaseName=<name>
;
; Installs into the per-machine OBS plugin folder supported by OBS 28+:
;   %ProgramData%\obs-studio\plugins\streamprelude\{bin\64bit,data}
; No file of OBS itself is modified, and no OBS library is redistributed.

#ifndef AppVersion
  #define AppVersion "0.1.2"
#endif
#ifndef SourceDir
  #error SourceDir must be defined
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif
#ifndef OutputBaseName
  #define OutputBaseName "streamprelude-" + AppVersion + "-windows-x64-installer"
#endif

[Setup]
AppId={{6F0C5E1B-3B7D-4C1C-9C55-2B8B3E7E0F12}
AppName=StreamPrelude
AppVersion={#AppVersion}
AppPublisher=StreamPrelude contributors
AppPublisherURL=https://github.com/streamprelude/streamprelude
DefaultDirName={commonappdata}\obs-studio\plugins\streamprelude
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile={#SourcePath}\..\..\LICENSE
UninstallDisplayName=StreamPrelude (OBS Studio plugin)
CloseApplications=yes
CloseApplicationsFilter=obs64.exe

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
en.FinishedLabel=StreamPrelude has been installed. Restart OBS Studio, then open Docks > StreamPrelude.
fr.FinishedLabel=StreamPrelude a été installé. Redémarrez OBS Studio puis ouvrez Docks > StreamPrelude.
