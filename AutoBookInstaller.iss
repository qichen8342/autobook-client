; AutoBookInstaller.iss - basic Inno Setup script for AutoBook

#define MyAppName "AutoBook"
#define MyAppVersion "1.01"
#define MyAppPublisher "AutoBook Oy"
#define MyAppExeName "AutoBook.exe"

; Source directory: the release build + windeployqt output. See CLAUDE.md
; for the fixed build-directory convention (build_release, not build\...).
#define MyAppSourceDir SourcePath + "build_release\AutoBook_release_dist"

[Setup]
AppId={{A0F0B7C2-ABCD-4A12-9E34-1234567890AB}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
SetupIconFile={#SourcePath}autobook-dark.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
LicenseFile={#SourcePath}installer\license\license_en.txt
DefaultDirName={pf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=.
OutputBaseFilename=AutoBook-Setup-{#MyAppVersion}
Compression=lzma
SolidCompression=yes
; .abk (ja vanhat .kitsas) -kirjanpitotiedostot avautuvat AutoBookilla
ChangesAssociations=yes
; WinSparkle launches this installer with /SILENT or /VERYSILENT and waits for
; it to exit before relaunching AutoBook -- both flags work out of the box
; with Inno Setup's generated Setup.exe, no extra [Run]/[Code] wiring needed.

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop icon"; GroupDescription: "Additional icons:"; Flags: unchecked

[Files]
; *.pdb excluded: debug symbols aren't needed by end users, and AutoBook.vc.pdb
; (MSVC's incremental-link master PDB) grows unpredictably across incremental
; builds without ever shrinking, which used to make installer size vary wildly
; (~30MB+) between packaging runs for no real content reason.
Source: "{#MyAppSourceDir}\*"; DestDir: "{app}"; Excludes: "assistant\*,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; The Electron AI assistant is no longer shipped (it now runs inside
; AutoBook.exe): remove the copy left by older installers.
Type: filesandordirs; Name: "{app}\assistant"

[Registry]
; Kirjanpitotiedostot: .abk (uusi) ja .kitsas (vanha) avataan AutoBookilla.
; Poistetaan asennuksen poistossa (uninsdeletevalue / uninsdeletekey).
Root: HKA; Subkey: "Software\Classes\.abk"; ValueType: string; ValueName: ""; ValueData: "AutoBook.Kirjanpito"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.kitsas"; ValueType: string; ValueName: ""; ValueData: "AutoBook.Kirjanpito"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\AutoBook.Kirjanpito"; ValueType: string; ValueName: ""; ValueData: "AutoBook"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\AutoBook.Kirjanpito\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"
Root: HKA; Subkey: "Software\Classes\AutoBook.Kirjanpito\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent
