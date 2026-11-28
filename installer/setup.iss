#ifndef MyVersion
  #define MyVersion "0.1.0"
#endif

[Setup]
AppId={{6D5B2E0A-3F0B-4C57-9A55-ACB0A7F00001}
AppName=AcrobatX PDF Studio
AppVersion={#MyVersion}
AppPublisher=AcrobatX
DefaultDirName={autopf}\AcrobatX PDF Studio
DefaultGroupName=AcrobatX PDF Studio
OutputDir=Output
OutputBaseFilename=AcrobatX-PDF-Studio-Setup
SetupIconFile=..\resources\app.ico
UninstallDisplayIcon={app}\AcrobatXPDFStudio.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
MinVersion=6.1sp1
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes
LicenseFile=..\LICENSE
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"
Name: assoc; Description: "Register AcrobatX as an app for .pdf files (you then pick it as default in Windows)"; GroupDescription: "File association:"; Flags: unchecked

[Files]
Source: "..\dist\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\AcrobatX PDF Studio"; Filename: "{app}\AcrobatXPDFStudio.exe"
Name: "{autodesktop}\AcrobatX PDF Studio"; Filename: "{app}\AcrobatXPDFStudio.exe"; Tasks: desktopicon

[Registry]
; Only our own keys, plus an OpenWithProgids entry for .pdf. The existing default PDF app is never overwritten.
Root: HKA; Subkey: "Software\Classes\AcrobatXPDFStudio.pdf"; ValueType: string; ValueData: "PDF Document"; Flags: uninsdeletekey; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\AcrobatXPDFStudio.pdf\DefaultIcon"; ValueType: string; ValueData: "{app}\AcrobatXPDFStudio.exe,0"; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\AcrobatXPDFStudio.pdf\shell\open\command"; ValueType: string; ValueData: """{app}\AcrobatXPDFStudio.exe"" ""%1"""; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: none; ValueName: "AcrobatXPDFStudio.pdf"; Flags: uninsdeletevalue; Tasks: assoc
Root: HKA; Subkey: "Software\AcrobatXPDFStudio\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "AcrobatX PDF Studio"; Flags: uninsdeletekey; Tasks: assoc
Root: HKA; Subkey: "Software\AcrobatXPDFStudio\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Fast free PDF reader"; Tasks: assoc
Root: HKA; Subkey: "Software\AcrobatXPDFStudio\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "AcrobatXPDFStudio.pdf"; Tasks: assoc
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "AcrobatXPDFStudio"; ValueData: "Software\AcrobatXPDFStudio\Capabilities"; Flags: uninsdeletevalue; Tasks: assoc

[Run]
Filename: "{app}\AcrobatXPDFStudio.exe"; Description: "Launch AcrobatX PDF Studio"; Flags: nowait postinstall skipifsilent
