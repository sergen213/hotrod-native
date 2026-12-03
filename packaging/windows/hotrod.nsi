; Hot Rod native port: Windows setup (per user, no administrator rights). Built by scripts/windows/build-installer.sh:
;   makensis -DVERSION=x.y.z -DSTAGE=<unpacked Windows zip> -DOUTFILE=<setup.exe> packaging/windows/hotrod.nsi
; The original game is not included: setup asks for the player's CD image (.iso / .zip) or installed game folder and
; runs `hotrod.exe --import-game` on it after installing, or leaves that to the first start.
; Saves and settings (%APPDATA%\hotrod, %LOCALAPPDATA%\hotrod) are never touched by setup or the uninstaller.
Unicode true
!include MUI2.nsh
!include nsDialogs.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include FileFunc.nsh
!include x64.nsh

!ifndef VERSION
  !error "Define VERSION, STAGE, OUTFILE and SIZE_KB (scripts/windows/build-installer.sh)"
!endif

!define APP "Hot Rod"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HotRodNative"

Name "${APP}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\Hot Rod"
InstallDirRegKey HKCU "${UNINST_KEY}" "InstallLocation"
RequestExecutionLevel user
BrandingText "Hot Rod native ${VERSION}"
SetCompressor /SOLID lzma
ManifestDPIAware true

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "Hot Rod native"
VIAddVersionKey "FileDescription" "Hot Rod: American Street Drag (native port) setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0-or-later"

!define MUI_ICON "${__FILEDIR__}\hotrod.ico"
!define MUI_UNICON "${__FILEDIR__}\hotrod.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\setup-side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\setup-side.bmp"
!define MUI_WELCOMEPAGE_TEXT "This installs the native port of Hot Rod: American Street Drag ${VERSION}.$\r$\n$\r$\nThe original game is not included: Setup takes the game files from your own CD image (.iso, or the .zip holding it) or installed game.$\r$\n$\r$\nNo administrator rights are needed."
!define MUI_FINISHPAGE_RUN "$INSTDIR\hotrod.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start Hot Rod"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE"
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckInstallDir
!insertmacro MUI_PAGE_DIRECTORY
Page custom GamePage GamePageLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; ---- Game files page ------------------------------------------------------------------------------------------
Var GameMode ; 0 = CD image, 1 = folder (installed game or the CD), 2 = later / keep
Var GamePath
Var RadImage
Var RadFolder
Var RadLater
Var PathBox

; /GAME=<iso|zip|folder> sets the game source for unattended installs (/S /GAME=D:\HotRod.iso).
Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_ICONSTOP "Hot Rod needs 64-bit Windows 10 or newer." /SD IDOK
    Abort
  ${EndIf}
  StrCpy $GameMode 0
  ${If} ${FileExists} "$APPDATA\hotrod\settings.json"
    StrCpy $GameMode 2 ; already set up: keep it unless the player picks a source
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/GAME=" $GamePath
  ${IfNot} ${Errors}
    StrCpy $GameMode 0
    ${If} ${FileExists} "$GamePath\*.*"
      StrCpy $GameMode 1
    ${EndIf}
  ${EndIf}
FunctionEnd

; The data folder holds saves and an imported CD; installing there would mix them with program files.
Function CheckInstallDir
  StrLen $1 "$LOCALAPPDATA\hotrod"
  StrCpy $0 "$INSTDIR\" $1
  ${If} $0 == "$LOCALAPPDATA\hotrod"
    MessageBox MB_ICONEXCLAMATION "$LOCALAPPDATA\hotrod holds your saves. Choose another folder."
    Abort
  ${EndIf}
FunctionEnd

Function GamePage
  !insertmacro MUI_HEADER_TEXT "Game files" "Where should Setup take the Hot Rod game files from?"
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateLabel} 0 0 100% 26u "Hot Rod is not included. Setup sets the game up from your own copy: files are copied out of a CD image, an installed game is used where it is. Nothing from it is run."
  ${NSD_CreateRadioButton} 0 32u 100% 12u "From the CD image (.iso, or the .zip holding it)"
  Pop $RadImage
  ${NSD_CreateRadioButton} 0 46u 100% 12u "From an installed Hot Rod folder or the inserted CD"
  Pop $RadFolder
  ${NSD_CreateRadioButton} 0 60u 100% 12u "Later: Hot Rod asks for it on first start"
  Pop $RadLater
  ${If} ${FileExists} "$APPDATA\hotrod\settings.json"
    ${NSD_SetText} $RadLater "Keep the game files Hot Rod already uses"
  ${EndIf}
  ${NSD_CreateText} 0 82u 76% 13u "$GamePath"
  Pop $PathBox
  ${NSD_CreateBrowseButton} 78% 81u 22% 15u "Browse..."
  Pop $0
  ${NSD_OnClick} $0 GameBrowse
  ${NSD_OnClick} $RadImage GameModeChanged
  ${NSD_OnClick} $RadFolder GameModeChanged
  ${NSD_OnClick} $RadLater GameModeChanged
  ${Select} $GameMode
  ${Case} 1
    ${NSD_Check} $RadFolder
  ${Case} 2
    ${NSD_Check} $RadLater
  ${CaseElse}
    ${NSD_Check} $RadImage
  ${EndSelect}
  Push $RadImage ; GameModeChanged pops the clicked control
  Call GameModeChanged
  nsDialogs::Show
FunctionEnd

Function GameModeChanged
  Pop $0 ; clicked control
  ${NSD_GetState} $RadLater $0
  ${If} $0 == ${BST_CHECKED}
    EnableWindow $PathBox 0
  ${Else}
    EnableWindow $PathBox 1
  ${EndIf}
FunctionEnd

Function GameBrowse
  Pop $0
  ${NSD_GetText} $PathBox $1
  ${NSD_GetState} $RadImage $0
  ${If} $0 == ${BST_CHECKED}
    nsDialogs::SelectFileDialog open "$1" "Hot Rod CD image (*.iso;*.zip)|*.iso;*.zip|All files|*.*"
  ${Else}
    nsDialogs::SelectFolderDialog "Select the installed Hot Rod folder (it holds resource.rod) or the Hot Rod CD." "$1"
  ${EndIf}
  Pop $0
  ${If} $0 != ""
  ${AndIf} $0 != "error"
    ${NSD_SetText} $PathBox $0
  ${EndIf}
FunctionEnd

Function GamePageLeave
  ${NSD_GetText} $PathBox $GamePath
  StrCpy $GameMode 2
  ${NSD_GetState} $RadImage $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $GameMode 0
    ${IfNot} ${FileExists} "$GamePath"
    ${OrIf} ${FileExists} "$GamePath\*.*"
      MessageBox MB_ICONEXCLAMATION "Select your Hot Rod CD image (.iso, or the .zip holding it)."
      Abort
    ${EndIf}
  ${EndIf}
  ${NSD_GetState} $RadFolder $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $GameMode 1
    ${IfNot} ${FileExists} "$GamePath\resource.rod"
    ${AndIfNot} ${FileExists} "$GamePath\data1.hdr"
      MessageBox MB_ICONEXCLAMATION "$GamePath is neither an installed Hot Rod folder (with resource.rod) nor the Hot Rod CD (with data1.hdr)."
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

Section "Hot Rod" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  !include "${STAGE}\install-files.nsh"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  ; No source (Later / Keep, or /S without /GAME=): the game finds or asks for its files on first start.
  ${If} $GameMode != 2
  ${AndIf} $GamePath != ""
    DetailPrint "Setting up the game files from $GamePath ..."
    nsExec::ExecToLog '"$INSTDIR\hotrod.exe" --import-game "$GamePath"'
    Pop $0
    ${If} $0 != 0
      MessageBox MB_ICONEXCLAMATION "The game files could not be set up from $GamePath (see the details).$\r$\nHot Rod asks for them on first start." /SD IDOK
    ${EndIf}
  ${EndIf}
  CreateShortcut "$SMPROGRAMS\Hot Rod.lnk" "$INSTDIR\hotrod.exe"
  CreateShortcut "$SMPROGRAMS\Hot Rod Launcher.lnk" "$INSTDIR\hotrod.exe" "--launcher" "$INSTDIR\hotrod.exe" 0

  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "Hot Rod: American Street Drag (native port)"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "Hot Rod native port contributors"
  WriteRegStr HKCU "${UNINST_KEY}" "URLInfoAbout" "https://github.com/sergen213/hotrod-native"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\hotrod.exe"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "EstimatedSize" ${SIZE_KB}
SectionEnd

Section /o "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\Hot Rod.lnk" "$INSTDIR\hotrod.exe"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "The game, its launcher and Start menu entries."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "A Hot Rod icon on the desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

; Removes only the installed files: the folder may be shared (for example the original game's folder).
Section "Uninstall"
  !include "${STAGE}\uninstall-files.nsh"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Hot Rod.lnk"
  Delete "$SMPROGRAMS\Hot Rod Launcher.lnk"
  Delete "$DESKTOP\Hot Rod.lnk"
  DeleteRegKey HKCU "${UNINST_KEY}"
SectionEnd
