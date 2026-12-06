#define AppName "Photo Snap"
#define AppPublisher "Photo Snap"
#ifndef AppVersion
  #define AppVersion "1.1.1"
#endif

[Setup]
AppId={{5FBB6D27-5BC4-4DC6-A238-BB6C7A5DBB82}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
UninstallDisplayIcon={app}\bin\photo-snap.exe
OutputDir=..\output
OutputBaseFilename=Photo-Snap-Setup
SetupIconFile=..\resources\photosnap.ico
Compression=lzma
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Additional icons:"
Name: "fileassoc"; Description: "Associate .jpg, .jpeg, .png, .bmp, and .gif files with Photo Snap"; GroupDescription: "Additional options:"; Flags: unchecked

[InstallDelete]
Type: files; Name: "{app}\photo-snap.exe"
Type: files; Name: "{app}\photo-snap-cache-scanner.exe"

[Files]
Source: "..\output\bin\*"; DestDir: "{app}\bin"; Flags: ignoreversion recursesubdirs
Source: "..\output\plugins\*"; DestDir: "{app}\plugins"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\resources\photosnap.ico"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
Root: HKCR; Subkey: ".jpg"; ValueType: string; ValueName: ""; ValueData: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".jpeg"; ValueType: string; ValueName: ""; ValueData: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".png"; ValueType: string; ValueName: ""; ValueData: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".bmp"; ValueType: string; ValueName: ""; ValueData: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".gif"; ValueType: string; ValueName: ""; ValueData: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".jpg\OpenWithProgids"; ValueType: none; ValueName: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".jpeg\OpenWithProgids"; ValueType: none; ValueName: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".png\OpenWithProgids"; ValueType: none; ValueName: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".bmp\OpenWithProgids"; ValueType: none; ValueName: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: ".gif\OpenWithProgids"; ValueType: none; ValueName: "PhotoSnap.Image"; Flags: uninsdeletevalue; Tasks: fileassoc
Root: HKCR; Subkey: "PhotoSnap.Image"; ValueType: string; ValueName: ""; ValueData: "Photo Snap Image"; Flags: uninsdeletekey; Tasks: fileassoc
Root: HKCR; Subkey: "PhotoSnap.Image\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\photosnap.ico"",0"; Tasks: fileassoc
Root: HKCR; Subkey: "PhotoSnap.Image\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\photo-snap.exe"" ""%1"""; Tasks: fileassoc

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\bin\photo-snap.exe"; IconFilename: "{app}\photosnap.ico"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\bin\photo-snap.exe"; IconFilename: "{app}\photosnap.ico"; Tasks: desktopicon
