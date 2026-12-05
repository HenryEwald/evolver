; Phase 23: the Windows installer for the Surface Evolver desktop GUI.
; Built by stage.ps1 with Inno Setup 6.7.3, which passes /DStage=<staged
; install tree>, /DOutputDir=<directory> and /DAppVersion=<version>.
; The staged tree is installed as is; it holds the GUI, the engine, the
; command-line program, the samples (fe), the manual (doc) and licenses.

#if Ver < EncodeVer(6,7,3) || Ver >= EncodeVer(6,7,4)
  #error Inno Setup 6.7.3 is the pinned installer toolchain
#endif
#ifndef Stage
  #error Pass /DStage=<staged install tree>
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif
#ifndef AppVersion
  #define AppVersion "2.30c"
#endif

[Setup]
AppId={{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}
AppName=Surface Evolver
AppVersion={#AppVersion}
AppVerName=Surface Evolver {#AppVersion}
AppPublisher=Surface Evolver desktop GUI project
AppComments=Kenneth A. Brakke's Surface Evolver with a native Windows desktop GUI
VersionInfoVersion=2.30.0.0
; A per-user install needs no administrator rights; the dialog lets an
; administrator install for all users instead (Program Files).
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
DefaultDirName={autopf}\Surface Evolver
DefaultGroupName=Surface Evolver
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutputDir}
OutputBaseFilename=SurfaceEvolver-{#AppVersion}-win64-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\..\gui\resources\app\evolver.ico
UninstallDisplayIcon={app}\evolver-gui.exe
UninstallDisplayName=Surface Evolver {#AppVersion}
InfoBeforeFile={#Stage}\licenses\NOTICES.txt
; The GUI and its engine must not be running while files are replaced.
CloseApplications=yes
RestartApplications=no

[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Surface Evolver\Desktop user guide"; Filename: "{app}\user-guide.html"
Name: "{autoprograms}\Surface Evolver\Surface Evolver"; Filename: "{app}\evolver-gui.exe"; WorkingDir: "{app}"; Comment: "Surface Evolver desktop GUI"
Name: "{autoprograms}\Surface Evolver\Surface Evolver command line"; Filename: "{cmd}"; Parameters: "/k ""{app}\evolver-cli.cmd"""; WorkingDir: "{userdocs}"; Comment: "Surface Evolver in a command window"
Name: "{autoprograms}\Surface Evolver\Surface Evolver manual"; Filename: "{app}\doc\index.htm"
Name: "{autoprograms}\Surface Evolver\Uninstall Surface Evolver"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\evolver-gui.exe"; Description: "Start Surface Evolver"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Only the install directory itself; the user's working directory
; (Documents\Surface Evolver) and saved files are never removed.
Type: dirifempty; Name: "{app}"
