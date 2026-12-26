Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!define APP "爱恩斯坦棋"
!define REG "Software\Microsoft\Windows\CurrentVersion\Uninstall\Cicero248.EinsteinDiceChess"
Name "${APP}"
OutFile "Einstein-Dice-Chess-1.1.0-Windows-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\EinsteinDiceChess"
InstallDirRegKey HKCU "${REG}" "InstallLocation"
BrandingText "Einstein Dice Chess  1.1.0"
VIProductVersion "1.1.0.0"
VIAddVersionKey "ProductName" "Einstein Dice Chess"
VIAddVersionKey "ProductVersion" "1.1.0"
VIAddVersionKey "FileDescription" "爱恩斯坦棋 Windows 安装程序"
VIAddVersionKey "FileVersion" "1.1.0"
VIAddVersionKey "LegalCopyright" "Einstein Dice Chess contributors"
!define MUI_ICON "EinStein.ico"
!define MUI_UNICON "EinStein.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "安装爱恩斯坦棋"
!define MUI_WELCOMEPAGE_TEXT "安装图形版、终端版和运行所需的组件，仅供当前 Windows 用户使用。$\r$\n$\r$\n下一步可选择安装位置，也可直接使用默认目录。$\r$\n$\r$\n快捷方式默认将棋局保存在“文档”下的 Einstein Dice Chess 文件夹。卸载时会保留存档。$\r$\n$\r$\n如果游戏正在运行，请先关闭游戏。"
!insertmacro MUI_PAGE_WELCOME
!define MUI_DIRECTORYPAGE_TEXT_TOP "请为游戏选择一个可写的专用文件夹。点击“浏览”选择其他位置，也可以直接输入路径。存档目录不受安装位置影响。"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckDestination
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\einstein_gui.exe"
!define MUI_FINISHPAGE_RUN_TEXT "启动爱恩斯坦棋"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "SimpChinese"

Function CheckDestination
  ReadRegStr $0 HKCU "${REG}" "InstallLocation"
  StrCmp $0 "" checkNew
  StrCmp $0 "$INSTDIR" done
  IfFileExists "$0\Uninstall.exe" 0 checkNew
  MessageBox MB_ICONEXCLAMATION|MB_OK "游戏已经安装在 $0。要更换位置，请先卸载原版本。存档会保留。" /SD IDOK
  Goto invalid
checkNew:
  FindFirst $1 $2 "$INSTDIR\*.*"
  StrCmp $1 "" done
next:
  StrCmp $2 "" close
  StrCmp $2 "." skip
  StrCmp $2 ".." skip
  FindClose $1
  MessageBox MB_ICONEXCLAMATION|MB_OK "这个文件夹已有其他文件。请为游戏选择一个空文件夹，或输入新文件夹的路径。" /SD IDOK
  Goto invalid
skip:
  FindNext $1 $2
  Goto next
close:
  FindClose $1
done:
  ClearErrors
  Return
invalid:
  IfSilent 0 +2
  SetErrorLevel 2
  Abort
FunctionEnd

Section
  IfSilent 0 +2
  Call CheckDestination
  SetShellVarContext current
  ClearErrors
  SetOutPath "$INSTDIR"
  IfErrors unwritable
  GetTempFileName $0 "$INSTDIR"
  IfErrors unwritable
  Delete "$0"
  Goto ready
unwritable:
  MessageBox MB_ICONSTOP|MB_OK "无法写入所选位置。请重新运行安装程序，选择当前用户有写入权限的文件夹。" /SD IDOK
  SetErrorLevel 2
  Abort
ready:
  File /r "payload\*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\${APP}"
  SetOutPath "$DOCUMENTS\Einstein Dice Chess"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}.lnk" "$INSTDIR\einstein_gui.exe"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}（终端版）.lnk" "$INSTDIR\einstein_cli.exe" "" "$INSTDIR\einstein_gui.exe"
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\einstein_gui.exe"
  WriteRegStr HKCU "${REG}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${REG}" "DisplayVersion" "1.1.0"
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
