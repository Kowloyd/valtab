; Inno Setup 6 script. Build: iscc /DAppVersion=1.0.0 /DBuildDir=..\..\build packaging\windows\EWS-4.iss
; Signing: configure a sign tool named "ews" in Inno Setup (Tools > Configure Sign Tools) and add /DSign=1.
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\EWS4_artefacts\Release"

[Setup]
AppId={{6F3B2C1A-6E2D-4C47-9A55-3F0E9D4B7E41}
AppName=EWS-4
AppVersion={#AppVersion}
AppPublisher=EWS Audio
DefaultDirName={autopf}\EWS-4
DefaultGroupName=EWS-4
DisableProgramGroupPage=yes
OutputDir={#BuildDir}\package
OutputBaseFilename=EWS-4-{#AppVersion}-Windows-x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=admin
#ifdef Sign
SignTool=ews
SignedUninstaller=yes
#endif

[Types]
Name: "full"; Description: "VST3 plugin and standalone application"
Name: "custom"; Description: "Choose components"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom; Flags: fixed
Name: "app"; Description: "Standalone application"; Types: full

[Files]
Source: "{#Art}\VST3\EWS-4.vst3\*"; DestDir: "{commoncf64}\VST3\EWS-4.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\Standalone\EWS-4.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\EWS-4"; Filename: "{app}\EWS-4.exe"; Components: app

[Run]
Filename: "{app}\EWS-4.exe"; Description: "Start EWS-4"; Components: app; Flags: postinstall nowait skipifsilent unchecked
