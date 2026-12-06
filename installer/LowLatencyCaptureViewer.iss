; LLCV v2.5.2
; Build this script with Inno Setup 7 from the installer directory.

#define MyAppName "LLCV"
#define MyAppVersion "2.5.2"
#define MyAppPublisher "seria-aa"
#define MyAppURL "https://github.com/seria-aa/LowLatencyCaptureViewer"
#define MyAppExeName "LowLatencyCaptureViewer.exe"
#ifndef BuildDir
#define BuildDir "..\build-v2520-release-final"
#endif
#if FileExists(BuildDir + "\llcv-audio-recovery-diagnostic.txt")
  #error Audio-input recovery diagnostic builds cannot be packaged as a regular release.
#endif
#if FileExists(BuildDir + "\llcv-vfg-pacing-diagnostic.txt")
  #error VFG timing diagnostic builds cannot be packaged as a regular release.
#endif
#define ReleaseVfgStamp BuildDir + "\llcv-release-vfg-sm86.sha256"
#if !FileExists(ReleaseVfgStamp)
  #error Build the VFG + SM86 release executable before packaging.
#endif
#define ReleaseVfgStampHandle FileOpen(ReleaseVfgStamp)
#define ReleaseVfgExeHash FileRead(ReleaseVfgStampHandle)
#expr FileClose(ReleaseVfgStampHandle)
#if LowerCase(ReleaseVfgExeHash) != LowerCase(GetSHA256OfFile(BuildDir + "\" + MyAppExeName))
  #error VFG release stamp does not match the executable; rebuild before packaging.
#endif
#define ReleaseRifeStamp BuildDir + "\llcv-release-rife-vulkan.sha256"
#if !FileExists(ReleaseRifeStamp)
  #error Build the bundled RIFE Vulkan executable before packaging.
#endif
#define ReleaseRifeStampHandle FileOpen(ReleaseRifeStamp)
#define ReleaseRifeExeHash FileRead(ReleaseRifeStampHandle)
#expr FileClose(ReleaseRifeStampHandle)
#if LowerCase(ReleaseRifeExeHash) != LowerCase(ReleaseVfgExeHash)
  #error RIFE Vulkan release stamp does not match the executable; rebuild before packaging.
#endif
#if FileExists(BuildDir + "\ffmpeg-licenses\dolby-ffmpeg-NOTICE.txt") || FileExists(BuildDir + "\swresample-6.dll")
  #error Dolby preview FFmpeg cannot be packaged as a regular release.
#endif

[Setup]
AppId={{A5B2F8BB-6F68-4A2F-BD8A-9AF2A3AA1000}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\LowLatencyCaptureViewer
DefaultGroupName={#MyAppName}
UsePreviousGroup=no
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\outputs\v2.5.2
OutputBaseFilename=LowLatencyCaptureViewer_v2.5.2_Setup
OutputManifestFile=LowLatencyCaptureViewer_v2.5.2_Setup-manifest.txt
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
SetupIconFile=..\assets\LowLatencyCaptureViewer.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Uninstallable=yes
VersionInfoVersion=2.5.2.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName}
VersionInfoCopyright=Copyright (C) 2026 seria-aa

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "korean"; MessagesFile: "compiler:Languages\Korean.isl"

[CustomMessages]
english.ShortcutTasksGroup=Shortcuts:
korean.ShortcutTasksGroup=바로가기:
english.DesktopShortcut=Create a desktop shortcut
korean.DesktopShortcut=바탕화면 바로가기 만들기
english.DeleteUserDataPrompt=Do you also want to delete your settings and diagnostic logs?%n%nChoose No to keep them for a future reinstall, or Yes to remove them permanently.
korean.DeleteUserDataPrompt=사용자 설정과 진단 로그도 삭제하시겠습니까?%n%n아니오를 선택하면 다음 설치를 위해 보존하고, 예를 선택하면 영구적으로 삭제합니다.

[Tasks]
Name: "desktopicon"; Description: "{cm:DesktopShortcut}"; GroupDescription: "{cm:ShortcutTasksGroup}"; Flags: unchecked

[InstallDelete]
; Migrate only the app's legacy shortcut filenames; preserve folders and other files.
Type: files; Name: "{autoprograms}\Low Latency Capture Viewer\Low Latency Capture Viewer.lnk"
Type: files; Name: "{autodesktop}\Low Latency Capture Viewer.lnk"
Type: files; Name: "{group}\Low Latency Capture Viewer.lnk"

[Files]
Source: "{#BuildDir}\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\fast-fold-cache.ncnn.param"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\fast-fold-cache.ncnn.bin"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\fast-encoder.ncnn.param"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\fast-encoder.ncnn.bin"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\RIFE-MODEL-LICENSE.txt"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\NCNN-LICENSE.txt"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\rife-vulkan\GLSLANG-LICENSE.txt"; DestDir: "{app}\rife-vulkan"; Flags: ignoreversion
Source: "{#BuildDir}\avformat-62.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\avcodec-62.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\avutil-60.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\ffmpeg-licenses\*"; DestDir: "{app}\ffmpeg-licenses"; Flags: ignoreversion recursesubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.ko.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.en.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\third_party\asio\LICENSE.txt"; DestDir: "{app}"; DestName: "ASIO-SDK-LICENSE.txt"; Flags: ignoreversion
Source: "..\third_party\asio\HOST-LICENSE.txt"; DestDir: "{app}"; DestName: "ASIO-HOST-LICENSE.txt"; Flags: ignoreversion
Source: "..\third_party\pretendard\LICENSE.txt"; DestDir: "{app}"; DestName: "PRETENDARD-LICENSE.txt"; Flags: ignoreversion
Source: "..\third_party\upscaling\nis\licence.txt"; DestDir: "{app}"; DestName: "NIS-LICENSE.txt"; Flags: ignoreversion
Source: "..\third_party\upscaling\cmaa2\license.txt"; DestDir: "{app}"; DestName: "CMAA2-LICENSE.txt"; Flags: ignoreversion
Source: "..\third_party\upscaling\NOTICE.txt"; DestDir: "{app}"; DestName: "UPSCALING-NOTICE.txt"; Flags: ignoreversion
Source: "..\third_party\frame-generation\VFG-RTX30-NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\실행안내.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\DEPENDENCIES.txt"; DestDir: "{app}"; Flags: ignoreversion
; Keep exclusions in sync with Copy-PackageDocs.ps1 and CMake install rules.
Source: "..\docs\*"; DestDir: "{app}\docs"; Excludes: "rounded-corners-validation.md,TEST-BLT.ko.md,vsr-all-formats-validation.md,vsr-experiment.md,vsr-hdr-validation.md,SPATIAL_UPSCALING_EXPERIMENT.md,SPATIAL_UPSCALING_EXTENDED_COMPARISON.md,SPATIAL_UPSCALING_FHD_RECOMPARISON.md,UPSCALING_BOUNDARY_SAFETY.md,UPSCALING_OVERFLOW_DIAGNOSTIC.md,UYVY_HDYC_SUPPORT.md,RGB_CAPTURE_SUPPORT.md,images\viewer.png"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; Always create the Start Menu shortcut, including upgrades from an opt-out.
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent

[Code]
var
  DeleteUserData: Boolean;
  UserDataDirectory: String;

#include "WizardLayout.iss"
#include "UserDataCleanup.iss"

function InitializeUninstall(): Boolean;
begin
  Result := True;
  DeleteUserData := False;
  if UninstallSilent then
    Exit;

  UserDataDirectory := ExpandConstant('{localappdata}\LowLatencyCaptureViewer');
  if not CanRemoveUserData(UserDataDirectory) then
  begin
    Log('User data retained: owner/path could not be safely verified, or no data exists.');
    Exit;
  end;

  DeleteUserData := MsgBox(
    ExpandConstant('{cm:DeleteUserDataPrompt}'), mbConfirmation,
    MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;

procedure CurUninstallStepChanged(UninstallStep: TUninstallStep);
begin
  if (UninstallStep = usPostUninstall) and DeleteUserData then
  begin
    // Recheck ownership and the exact target immediately before deletion.
    if CanRemoveUserData(UserDataDirectory) then
    begin
      if not DelTree(UserDataDirectory, True, True, True) then
        Log('Some user data could not be removed; remaining files were retained.');
    end
    else
      Log('User data retained: ownership or target changed during uninstall.');
  end;
end;
