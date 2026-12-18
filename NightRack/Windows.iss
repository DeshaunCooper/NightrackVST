[Setup]
AppName=NightRack
AppVersion=0.1.0
DefaultDirName={autopf}\NightRack
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=dist
OutputBaseFilename=NightRack-Setup-Win64
Compression=lzma2
SolidCompression=yes
[Files]
Source: "build-win\NightRack_artefacts\Release\VST3\NightRack.vst3\*"; DestDir: "{commoncf64}\VST3\NightRack.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "build-win\NightRack_artefacts\Release\Standalone\NightRack.exe"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{commonprograms}\NightRack"; Filename: "{app}\NightRack.exe"
