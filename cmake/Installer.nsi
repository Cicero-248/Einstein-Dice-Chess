Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!define APP "爱恩斯坦棋"
!define REG "Software\Microsoft\Windows\CurrentVersion\Uninstall\Cicero248.EinsteinDiceChess"
Name "${APP}"
OutFile "Einstein-Dice-Chess-1.0.0-Windows-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\EinsteinDiceChess"
BrandingText "Einstein Dice Chess  1.0.0"
VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "Einstein Dice Chess"
VIAddVersionKey "ProductVersion" "1.0.0"
VIAddVersionKey "FileDescription" "爱恩斯坦棋 Windows 安装程序"
VIAddVersionKey "FileVersion" "1.0.0"
VIAddVersionKey "LegalCopyright" "Einstein Dice Chess contributors"
!define MUI_ICON "EinStein.ico"
!define MUI_UNICON "EinStein.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "安装爱恩斯坦棋"
!define MUI_WELCOMEPAGE_TEXT "安装图形版、终端版和运行所需的组件，仅供当前 Windows 用户使用。$\r$\n$\r$\n安装位置：$\r$\n$INSTDIR$\r$\n$\r$\n快捷方式默认将棋局保存在“文档”下的 Einstein Dice Chess 文件夹。卸载时会保留存档。$\r$\n$\r$\n如果游戏正在运行，请先关闭游戏。"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\einstein_gui.exe"
!define MUI_FINISHPAGE_RUN_TEXT "启动爱恩斯坦棋"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "SimpChinese"

Section
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "payload\*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\${APP}"
  SetOutPath "$DOCUMENTS\Einstein Dice Chess"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}.lnk" "$INSTDIR\einstein_gui.exe"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}（终端版）.lnk" "$INSTDIR\einstein_cli.exe" "" "$INSTDIR\einstein_gui.exe"
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\einstein_gui.exe"
  WriteRegStr HKCU "${REG}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${REG}" "DisplayVersion" "1.0.0"
  WriteRegStr HKCU "${REG}" "DisplayIcon" "$INSTDIR\einstein_gui.exe"
  WriteRegStr HKCU "${REG}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${REG}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${REG}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${REG}" "EstimatedSize" ${SIZE_KB}
  WriteRegDWORD HKCU "${REG}" "NoModify" 1
  WriteRegDWORD HKCU "${REG}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  !include "RemovePayload.nsh"
  Delete "$DESKTOP\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}\${APP}（终端版）.lnk"
  RMDir "$SMPROGRAMS\${APP}"
  DeleteRegKey HKCU "${REG}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
