; Phase 23: the Windows installer for the Surface Evolver desktop GUI.
; Built by stage.ps1 with Inno Setup 6.7.3, which passes /DStage=<staged
; install tree>, /DOutputDir=<directory>, and the versions derived from VERSION.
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
  #error Build with stage.ps1 to set AppVersion from VERSION
#endif
#ifndef AppFileVersion
  #error Build with stage.ps1 to set AppFileVersion from VERSION
#endif

[Setup]
AppId={{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}
AppName=Surface Evolver
AppVersion={#AppVersion}
AppVerName=Surface Evolver {#AppVersion}
AppPublisher=Surface Evolver desktop GUI project
AppComments=Kenneth A. Brakke's Surface Evolver with a native Windows desktop GUI
VersionInfoVersion={#AppFileVersion}
VersionInfoProductTextVersion={#AppVersion}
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
ChangesAssociations=yes

#ifdef CadStage
; D-259: the optional STEP and IGES helper with OpenCASCADE (LGPL-2.1 with
; the OCCT exception), staged apart by stage.ps1.
[Types]
Name: "full"; Description: "Full installation"
Name: "compact"; Description: "Without CAD import"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "main"; Description: "Surface Evolver"; Types: full compact custom; Flags: fixed
Name: "cad"; Description: "CAD import (STEP and IGES)"; Types: full
#endif

[Files]
#ifdef CadStage
Source: "{#Stage}\*"; DestDir: "{app}"; Components: main; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#CadStage}\*"; DestDir: "{app}"; Components: cad; Flags: ignoreversion recursesubdirs createallsubdirs
#else
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
#endif

[Icons]
Name: "{autoprograms}\Surface Evolver\Desktop user guide"; Filename: "{app}\user-guide.html"
Name: "{autoprograms}\Surface Evolver\Surface Evolver"; Filename: "{app}\evolver-gui.exe"; WorkingDir: "{app}"; Comment: "Surface Evolver desktop GUI"
Name: "{autoprograms}\Surface Evolver\Surface Evolver command line"; Filename: "{cmd}"; Parameters: "/k ""{app}\evolver-cli.cmd"""; WorkingDir: "{userdocs}"; Comment: "Surface Evolver in a command window"
Name: "{autoprograms}\Surface Evolver\Surface Evolver manual"; Filename: "{app}\doc\index.htm"
Name: "{autoprograms}\Surface Evolver\Uninstall Surface Evolver"; Filename: "{uninstallexe}"

[Registry]
; Register both formats in Open with. Inherit existing defaults (especially
; for .dmp, which can also refer to Windows crash dumps).
Root: HKA; Subkey: "Software\Classes\.fe\OpenWithProgids"; ValueType: string; ValueName: "SurfaceEvolver.Datafile"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.dmp\OpenWithProgids"; ValueType: string; ValueName: "SurfaceEvolver.Snapshot"; Flags: uninsdeletevalue uninsdeletekeyifempty
; On uninstall the ProgIDs are removed. Explorer ignores unregistered
; ProgIDs, and leaving the extension values alone preserves newer defaults.
Root: HKA; Subkey: "Software\Classes\.fe"; ValueType: string; ValueData: "SurfaceEvolver.Datafile"; Flags: createvalueifdoesntexist; Check: UnassignedExtension('.fe')
Root: HKA; Subkey: "Software\Classes\.dmp"; ValueType: string; ValueData: "SurfaceEvolver.Snapshot"; Flags: createvalueifdoesntexist; Check: UnassignedExtension('.dmp')
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Datafile"; ValueType: string; ValueData: "Surface Evolver datafile"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Datafile\DefaultIcon"; ValueType: string; ValueData: "{app}\evolver-gui.exe,0"
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Datafile\shell\open\command"; ValueType: string; ValueData: """{app}\evolver-gui.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Snapshot"; ValueType: string; ValueData: "Surface Evolver snapshot"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Snapshot\DefaultIcon"; ValueType: string; ValueData: "{app}\evolver-gui.exe,0"
Root: HKA; Subkey: "Software\Classes\SurfaceEvolver.Snapshot\shell\open\command"; ValueType: string; ValueData: """{app}\evolver-gui.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\Applications\evolver-gui.exe"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "Surface Evolver"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Applications\evolver-gui.exe\SupportedTypes"; ValueType: string; ValueName: ".fe"
Root: HKA; Subkey: "Software\Classes\Applications\evolver-gui.exe\SupportedTypes"; ValueType: string; ValueName: ".dmp"
Root: HKA; Subkey: "Software\Classes\Applications\evolver-gui.exe\shell\open\command"; ValueType: string; ValueData: """{app}\evolver-gui.exe"" ""%1"""

[Run]
Filename: "{app}\evolver-gui.exe"; Description: "Start Surface Evolver"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Only the install directory itself; the user's working directory
; (Documents\Surface Evolver) and saved files are never removed.
Type: dirifempty; Name: "{app}"

[Code]
function UnassignedExtension(Extension: String): Boolean;
var
  Existing: String;
begin
  Result := not RegQueryStringValue(HKCR, Extension, '', Existing) or (Existing = '');
end;

{ D-314: updates replace and add files after Setup wrote its uninstall log.
  The manifests in the installation name every file of the installed release,
  so uninstall removes those too. A name that could lead outside the
  installation is ignored, and files the user added stay. }
function InsideInstallation(Name: String): Boolean;
begin
  Result := (Name <> '') and (Pos(':', Name) = 0) and (Pos('..', Name) = 0) and
    (Copy(Name, 1, 1) <> '\') and (Pos('/', Name) = 0);
end;

procedure RemoveListedFiles(Manifest: String);
var
  Lines: TArrayOfString;
  Name, Folder: String;
  I: Integer;
begin
  if not LoadStringsFromFile(ExpandConstant('{app}\') + Manifest, Lines) then
    exit;
  for I := 0 to GetArrayLength(Lines) - 1 do
  begin
    { 64 hexadecimal digits, two spaces, the relative path }
    Name := Copy(Lines[I], 67, Length(Lines[I]));
    if (Copy(Lines[I], 65, 2) = '  ') and InsideInstallation(Name) then
    begin
      DeleteFile(ExpandConstant('{app}\') + Name);
      Folder := ExtractFileDir(Name);
      { RemoveDir leaves a folder that still holds something. }
      while Folder <> '' do
      begin
        if not RemoveDir(ExpandConstant('{app}\') + Folder) then
          break;
        Folder := ExtractFileDir(Folder);
      end;
    end;
  end;
  DeleteFile(ExpandConstant('{app}\') + Manifest);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep <> usUninstall then
    exit;
  RemoveListedFiles('MANIFEST.sha256');
  RemoveListedFiles('MANIFEST-cad.sha256');
  DelTree(ExpandConstant('{app}\.update'), True, True, True);
end;
