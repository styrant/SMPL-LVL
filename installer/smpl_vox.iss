; Inno Setup script for the SMPL VOX VST3 (Windows x64)
; Built by .github/workflows/build.yml:  ISCC /DAppVersion=x.y.z /DSourceDir=<folder containing "SMPL VOX.vst3"> smpl_vox.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\build\SMPL_VOX_artefacts\Release\VST3"
#endif

[Setup]
AppId={{7C4B2E61-5A3D-4F8B-9E21-53504D4C564F}
AppName=SMPL VOX
AppVersion={#AppVersion}
AppPublisher=SMPL
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
Uninstallable=yes
UninstallFilesDir={commonappdata}\SMPL VOX\uninstall
OutputDir=output
OutputBaseFilename=SMPL-VOX-{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern

[InstallDelete]
; remove the plugin from before the rename, so the DAW doesn't show both
Type: filesandordirs; Name: "{commoncf64}\VST3\SMPL-LVL.vst3"
; clean install of the current version
Type: filesandordirs; Name: "{commoncf64}\VST3\SMPL VOX.vst3"

[Files]
Source: "{#SourceDir}\SMPL VOX.vst3\*"; DestDir: "{commoncf64}\VST3\SMPL VOX.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\SMPL VOX.vst3"
