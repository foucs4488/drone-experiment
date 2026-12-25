Unicode true
Name "雷达监测工作台"
OutFile "${OUTPUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\OUC Radar Workbench"
InstallDirRegKey HKCU "Software\OUC Radar Lab\Workbench" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAwareness true
VIProductVersion "${PRODUCT_VERSION}.0"
VIAddVersionKey "ProductName" "雷达监测工作台"
VIAddVersionKey "ProductVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "FileVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "FileDescription" "OUC Radar Workbench Setup"
VIAddVersionKey "LegalCopyright" "OUC Radar Lab"

!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"
!include "Sections.nsh"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OUC Radar Workbench"
!define DESKTOP_LINK "$DESKTOP\雷达监测工作台.lnk"
!define MUI_ICON "${__FILEDIR__}\radar-workbench.ico"
!define MUI_UNICON "${__FILEDIR__}\radar-workbench.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\CommandCenter.exe"

!insertmacro MUI_PAGE_WELCOME
!define MUI_COMPONENTSPAGE_NODESC
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

LangString RequiresX64 ${LANG_SIMPCHINESE} "此版本需要 Windows x64。"
LangString RequiresX64 ${LANG_ENGLISH} "This version requires 64-bit Windows."
LangString ApplicationFiles ${LANG_SIMPCHINESE} "雷达监测工作台和开始菜单快捷方式"
LangString ApplicationFiles ${LANG_ENGLISH} "Radar Workbench and Start menu shortcut"
LangString DesktopOption ${LANG_SIMPCHINESE} "创建桌面快捷方式（保留已有同名文件）"
LangString DesktopOption ${LANG_ENGLISH} "Create a desktop shortcut (keep existing files)"

Section "$(ApplicationFiles)"
    SectionIn RO
    SetOutPath "$INSTDIR"
    File /r "${PAYLOAD}\*.*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateDirectory "$SMPROGRAMS\雷达监测工作台"
    CreateShortcut "$SMPROGRAMS\雷达监测工作台\雷达监测工作台.lnk" "$INSTDIR\CommandCenter.exe"
    WriteRegStr HKCU "Software\OUC Radar Lab\Workbench" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "雷达监测工作台"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "OUC Radar Lab"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\CommandCenter.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section /o "$(DesktopOption)" DesktopSection
    ${IfNot} ${FileExists} "${DESKTOP_LINK}"
        SetOutPath "$INSTDIR"
        ClearErrors
        CreateShortcut "${DESKTOP_LINK}" "$INSTDIR\CommandCenter.exe"
        ${IfNot} ${Errors}
            GetFileTime "${DESKTOP_LINK}" $0 $1
            WriteRegStr HKCU "${UNINSTALL_KEY}" "CreatedDesktopShortcut" "$0-$1"
        ${EndIf}
    ${EndIf}
SectionEnd

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "$(RequiresX64)"
        Abort
    ${EndIf}
    SetRegView 64
    SetShellVarContext current
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/DESKTOP" $1
    ${IfNot} ${Errors}
        !insertmacro SelectSection ${DesktopSection}
    ${EndIf}
FunctionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext current
    !include "${UNINSTALL_FILES}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    ; Keep the current registration if an older copy was uninstalled.
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    StrCmp $0 "$INSTDIR" 0 done
    ; Never remove a pre-existing shortcut or a link changed after install.
    ReadRegStr $2 HKCU "${UNINSTALL_KEY}" "CreatedDesktopShortcut"
    ${If} $2 != ""
    ${AndIf} ${FileExists} "${DESKTOP_LINK}"
        GetFileTime "${DESKTOP_LINK}" $0 $1
        ${If} $2 == "$0-$1"
            Delete "${DESKTOP_LINK}"
        ${EndIf}
    ${EndIf}
    Delete "$SMPROGRAMS\雷达监测工作台\雷达监测工作台.lnk"
    RMDir "$SMPROGRAMS\雷达监测工作台"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    DeleteRegKey HKCU "Software\OUC Radar Lab\Workbench"
    done:
SectionEnd
