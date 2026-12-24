; KsirK Native Windows Edition — NSIS Modern UI 2 Installer
; Builds a lightweight, zero-dependency per-user Windows installer.

!include "MUI2.nsh"
!include "FileFunc.nsh"

!ifndef APP_VERSION
  !define APP_VERSION "1.0.0"
!endif
!ifndef STAGE_DIR
  !error "STAGE_DIR must be defined (e.g. -DSTAGE_DIR=...)"
!endif
!ifndef LICENSE_FILE
  !error "LICENSE_FILE must be defined (e.g. -DLICENSE_FILE=...)"
!endif
!ifndef ICON_FILE
  !error "ICON_FILE must be defined (e.g. -DICON_FILE=...)"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "KsirK-Win32-Setup.exe"
!endif

!define APP_NAME "KsirK"
!define APP_FULL_NAME "KsirK — Native Windows Edition"
!define APP_EXE "ksirk-win32.exe"
!define APP_PUBLISHER "KsirK Windows Contributors (based on KDE KsirK)"
!define APP_URL "https://github.com/wclarknewton/ksirk-windows"
!define UNINSTALL_REG_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\KsirK-Win32"

Name "${APP_FULL_NAME} ${APP_VERSION}"
OutFile "${OUT_FILE}"
Unicode True
SetCompressor /SOLID lzma
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\KsirK"
InstallDirRegKey HKCU "${UNINSTALL_REG_KEY}" "InstallLocation"

; Modern UI appearance
!define MUI_ICON "${ICON_FILE}"
!define MUI_UNICON "${ICON_FILE}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Launch ${APP_NAME}"

; Installer pages
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LICENSE_FILE}"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

; Uninstaller pages
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "${APP_NAME} Core Game (required)" SecCore
  SectionIn RO

  SetOutPath "$INSTDIR"
  File "${STAGE_DIR}\${APP_EXE}"
  File "${STAGE_DIR}\COPYING"

  SetOutPath "$INSTDIR\skins\default\Data"
  File "${STAGE_DIR}\skins\default\Data\world.desktop"

  SetOutPath "$INSTDIR\skins\default\Images"
  File "${STAGE_DIR}\skins\default\Images\pool.svg"
  File "${STAGE_DIR}\skins\default\Images\map.png"
  File "${STAGE_DIR}\skins\default\Images\map-mask.png"

  ; Write uninstaller
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; Compute installed size (KB) for Add/Remove Programs
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0

  ; Register in Windows Add/Remove Programs (per-user, no admin required)
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayName" "${APP_FULL_NAME}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "URLInfoAbout" "${APP_URL}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "EstimatedSize" "$0"
SectionEnd

Section "Start Menu Shortcuts" SecStartMenu
  CreateDirectory "$SMPROGRAMS\${APP_NAME}"
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortCut "$SMPROGRAMS\${APP_NAME}\Uninstall ${APP_NAME}.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\Uninstall.exe" 0
SectionEnd

Section /o "Desktop Shortcut" SecDesktop
  CreateShortCut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "Installs ${APP_FULL_NAME} and its vector Earth-like skin (zero external DLLs required)."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "Creates shortcuts in the Windows Start Menu."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Creates a shortcut on your Desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  Delete "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk"
  Delete "$SMPROGRAMS\${APP_NAME}\Uninstall ${APP_NAME}.lnk"
  RMDir "$SMPROGRAMS\${APP_NAME}"

  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\COPYING"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$INSTDIR\skins\default\Data\world.desktop"
  Delete "$INSTDIR\skins\default\Images\pool.svg"
  Delete "$INSTDIR\skins\default\Images\map.png"
  Delete "$INSTDIR\skins\default\Images\map-mask.png"

  RMDir "$INSTDIR\skins\default\Data"
  RMDir "$INSTDIR\skins\default\Images"
  RMDir "$INSTDIR\skins\default"
  RMDir "$INSTDIR\skins"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "${UNINSTALL_REG_KEY}"
SectionEnd
