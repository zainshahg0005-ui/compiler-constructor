#define MyAppName "Zaincompiler"
#define MyAppVersion "2.0.0"
#define MyAppPublisher "Zain Shah"
#define MyAppExeName "minicpp_ide.exe"
#define MyCliExeName "minicpp.exe"

[Setup]
AppId={{9A7612DE-5626-48EF-A799-FF97FD5B7AF0}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
VersionInfoVersion=2.0.0.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription=Zaincompiler Modern C++ Compiler & Studio Installer
VersionInfoCopyright=Copyright (c) 2026 Zain Shah
VersionInfoProductName={#MyAppName}
VersionInfoProductVersion=2.0.0.0
MinVersion=10.0
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
DisableWelcomePage=no
UsePreviousAppDir=yes
UsePreviousTasks=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ChangesEnvironment=yes
ChangesAssociations=yes
SetupLogging=yes
LicenseFile=..\LICENSE
InfoBeforeFile=..\THIRD_PARTY_NOTICES.md
SetupIconFile=..\src\app.ico
WizardImageFile=wizard_banner.bmp
WizardSmallImageFile=wizard_small.bmp
UninstallDisplayIcon={app}\{#MyAppExeName}
OutputDir=..\final_compiler
OutputBaseFilename=Zaincompiler_Setup_v2.0
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x86compatible

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "addtopath"; Description: "Add {#MyCliExeName} CLI compiler to user PATH"; GroupDescription: "System Integration:"
Name: "assocmc"; Description: "Associate .mc Mini-C++ source files with {#MyAppName}"; GroupDescription: "File Associations:"
Name: "assoccpp"; Description: "Associate .cpp C++ source files with {#MyAppName}"; GroupDescription: "File Associations:"; Flags: unchecked

[Files]
Source: "..\minicpp_ide.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\minicpp.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "setup_cpp23_toolchain.cmd"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\examples\*"; DestDir: "{app}\examples"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Setup C++20-23 Toolchain (Optional)"; Filename: "{app}\setup_cpp23_toolchain.cmd"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; User PATH integration
Root: HKCU; Subkey: "Environment"; ValueType: expandsz; ValueName: "Path"; ValueData: "{olddata};{app}"; Tasks: addtopath; Check: NeedsAddPath(ExpandConstant('{app}'))

; Per-user .mc association (no Admin required)
Root: HKCU; Subkey: "Software\Classes\.mc"; ValueType: string; ValueName: ""; ValueData: "Zaincompiler.mc"; Flags: uninsdeletevalue; Tasks: assocmc
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.mc"; ValueType: string; ValueName: ""; ValueData: "Mini-C++ Source File"; Flags: uninsdeletekey; Tasks: assocmc
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.mc\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: assocmc
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.mc\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: assocmc

; Optional per-user .cpp association
Root: HKCU; Subkey: "Software\Classes\.cpp"; ValueType: string; ValueName: ""; ValueData: "Zaincompiler.cpp"; Flags: uninsdeletevalue; Tasks: assoccpp
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.cpp"; ValueType: string; ValueName: ""; ValueData: "C++ Source File"; Flags: uninsdeletekey; Tasks: assoccpp
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.cpp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: assoccpp
Root: HKCU; Subkey: "Software\Classes\Zaincompiler.cpp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: assoccpp

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[Code]
function NeedsAddPath(Param: string): Boolean;
var
  OrigPath: string;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', OrigPath) then
  begin
    Result := True;
    exit;
  end;
  Result := Pos(';' + UpperCase(Param) + ';', ';' + UpperCase(OrigPath) + ';') = 0;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  OrigPath, AppDir, UpdatedPath: string;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    if RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', OrigPath) then
    begin
      AppDir := ExpandConstant('{app}');
      UpdatedPath := OrigPath;
      StringChangeEx(UpdatedPath, ';' + AppDir, '', True);
      StringChangeEx(UpdatedPath, AppDir + ';', '', True);
      if CompareText(UpdatedPath, AppDir) = 0 then UpdatedPath := '';
      if UpdatedPath <> OrigPath then
      begin
        RegWriteExpandStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', UpdatedPath);
      end;
    end;
  end;
end;

