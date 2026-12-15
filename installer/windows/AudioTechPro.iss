; The Windows installer for Audio Terminal (Inno Setup 6): makes "Audio Terminal <version> Setup.exe".
; Installs the app into Program Files with a Start menu shortcut (and a desktop one if you like),
; and adds Audio Terminal to Settings > Apps, where it can be uninstalled.
;
;   iscc /DAppVersion=0.73.0 /DBuildDir=..\..\build-windows\AudioTechPro_artefacts\Release installer\windows\AudioTechPro.iss
; (scripts\make-windows-installer.bat does this after building)

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build-windows\AudioTechPro_artefacts\Release"
#endif
#ifndef OutputDir
  #define OutputDir "..\.."
#endif

[Setup]
AppId={{B4E2D917-5C3A-4F68-A1D0-7E92C4B58F31}
AppName=Audio Terminal
AppVersion={#AppVersion}
AppPublisher=Audio Terminal
DefaultDirName={autopf}\Audio Terminal
DefaultGroupName=Audio Terminal
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\Audio Terminal.exe
OutputDir={#OutputDir}
OutputBaseFilename=Audio Terminal {#AppVersion} Setup
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
PrivilegesRequired=admin
CloseApplications=yes

[Tasks]
Name: "desktopicon"; Description: "Make a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#BuildDir}\Audio Terminal.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\Nemix Library\*"; DestDir: "{app}\Nemix Library"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\Manual\*"; DestDir: "{app}\Manual"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Audio Terminal"; Filename: "{app}\Audio Terminal.exe"
Name: "{group}\Uninstall Audio Terminal"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Audio Terminal"; Filename: "{app}\Audio Terminal.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Audio Terminal.exe"; Description: "Open Audio Terminal now"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Its settings, autosaves and themes (your projects and recordings in Music are kept)
Type: filesandordirs; Name: "{userappdata}\Audio Terminal"
Type: files; Name: "{userappdata}\Audio Terminal.settings"
