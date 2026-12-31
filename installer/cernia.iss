#ifndef AppVersion
  #define AppVersion "1.2.0-tester"
#endif
#ifndef StageDir
  #define StageDir "..\dist\Cernia-Desktop-v1.2.0-tester-win64"
#endif

[Setup]
AppId={{8D6B4F39-2C7E-4B18-9F53-0D7E52C31A9E}
AppName=Cernia Desktop
AppVersion={#AppVersion}
AppVerName=Cernia Desktop {#AppVersion}
AppPublisher=c0mplexunreal
AppPublisherURL=https://github.com/c0mplexunreal/Cernia-Desktop
AppSupportURL=https://github.com/c0mplexunreal/Cernia-Desktop/issues
AppUpdatesURL=https://github.com/c0mplexunreal/Cernia-Desktop/releases
DefaultDirName={autopf}\Cernia Desktop
DefaultGroupName=Cernia Desktop
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\LICENSE
SetupIconFile=..\resources\icons\cernia.ico
UninstallDisplayIcon={app}\cernia.exe
UninstallDisplayName=Cernia Desktop
ChangesAssociations=yes
OutputDir=..\dist
OutputBaseFilename=Cernia-Desktop-v{#AppVersion}-Setup-x64
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern dynamic

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "assoc"; Description: "Associate .cernia project files with Cernia Desktop"; GroupDescription: "File associations:"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Cernia Desktop"; Filename: "{app}\cernia.exe"; IconFilename: "{app}\cernia.exe"
Name: "{autodesktop}\Cernia Desktop"; Filename: "{app}\cernia.exe"; IconFilename: "{app}\cernia.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.cernia"; ValueType: string; ValueName: ""; ValueData: "CerniaProjectFile"; Flags: uninsdeletevalue; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\CerniaProjectFile"; ValueType: string; ValueName: ""; ValueData: "Cernia Project"; Flags: uninsdeletekey; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\CerniaProjectFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\cernia.exe,0"; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\CerniaProjectFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\cernia.exe"" ""%1"""; Tasks: assoc

[Run]
Filename: "{app}\cernia.exe"; Description: "{cm:LaunchProgram,Cernia Desktop}"; Flags: nowait postinstall skipifsilent
