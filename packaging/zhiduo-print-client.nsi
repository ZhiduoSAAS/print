Unicode true
SetCompressor /SOLID lzma

!include "MUI2.nsh"

!define APP_NAME "智朵软联打印客户端"
!define APP_VERSION "1.0.0"
!define APP_PUBLISHER "智朵"
!define APP_EXE "ZhiDuoPrintClient.exe"
!define APP_REG "Software\zhiduo\print"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ZhiDuoPrintClient"

Name "${APP_NAME}"
OutFile "..\dist\${APP_NAME}-${APP_VERSION}-安装包.exe"
InstallDir "$PROGRAMFILES32\zhiduo\print"
RequestExecutionLevel admin
BrandingText "${APP_NAME} ${APP_VERSION}"

VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "FileDescription" "${APP_NAME} 安装程序"
VIAddVersionKey "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey "FileVersion" "${APP_VERSION}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright (C) ${APP_PUBLISHER}"

!define MUI_ICON "..\resources\app.ico"
!define MUI_UNICON "..\resources\app.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "立即启动 ${APP_NAME}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"

; 已有安装则沿用原目录；否则 D 盘存在时装到 D:\Program Files (x86)\zhiduo\print，
; 没有 D 盘时装到 C:\Program Files (x86)\zhiduo\print。
Function .onInit
    SetRegView 64
    ReadRegStr $0 HKLM "${UNINST_KEY}" "InstallLocation"
    StrCmp $0 "" 0 useSaved
    IfFileExists "D:\*.*" 0 useC
        StrCpy $INSTDIR "D:\Program Files (x86)\zhiduo\print"
        Goto done
    useC:
        StrCpy $INSTDIR "$PROGRAMFILES32\zhiduo\print"
        Goto done
    useSaved:
        StrCpy $INSTDIR $0
    done:
FunctionEnd

Section "主程序" SecMain
    SetRegView 64
    SetShellVarContext all
    SetOutPath "$INSTDIR"
    File /r "..\dist\staging\*.*"

    ; 配置/日志/证书/字体缓存统一放在安装目录的 data 下；
    ; 程序装在 Program Files 时需要给普通用户写权限
    CreateDirectory "$INSTDIR\data"
    nsExec::ExecToLog 'icacls "$INSTDIR\data" /grant *S-1-5-32-545:(OI)(CI)M /T'
    Pop $0

    WriteUninstaller "$INSTDIR\Uninstall.exe"

    CreateDirectory "$SMPROGRAMS\${APP_NAME}"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\卸载 ${APP_NAME}.lnk" "$INSTDIR\Uninstall.exe"
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0

    WriteRegStr HKLM "${APP_REG}" "InstallDir" "$INSTDIR"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
    WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext all
    Delete "$DESKTOP\${APP_NAME}.lnk"
    RMDir /r "$SMPROGRAMS\${APP_NAME}"
    ; 移除当前用户的开机自启，避免残留失效路径；登录配置与证书缓存保留
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "ZhiDuoPrintClient"
    DeleteRegKey HKLM "${UNINST_KEY}"
    DeleteRegKey HKLM "${APP_REG}"
    RMDir /r "$INSTDIR"
SectionEnd
