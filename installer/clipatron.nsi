; Clipatron by DarthPoti - instalador para Windows (NSIS)
; Copyright (C) 2026 DarthPoti
; SPDX-License-Identifier: GPL-3.0-or-later
;
; makensis -DVERSION=1.0.0 -DPKG=<carpeta del paquete> -DOUTFILE=<exe> clipatron.nsi

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "StrFunc.nsh"
${StrLoc}
${UnStrLoc}

!ifndef VERSION
  !define VERSION "1.0.0-beta.1"
!endif

Name "Clipatron by DarthPoti ${VERSION}"
OutFile "${OUTFILE}"
RequestExecutionLevel admin
InstallDir "$PROGRAMFILES64\obs-studio"
InstallDirRegKey HKLM "SOFTWARE\OBS Studio" ""
BrandingText "Clipatron by DarthPoti"
SetCompressor /SOLID lzma

!ifndef VIVERSION
  !define VIVERSION "${VERSION}"
!endif
VIProductVersion "${VIVERSION}.0"
VIAddVersionKey "ProductName" "Clipatron"
VIAddVersionKey "CompanyName" "DarthPoti"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 DarthPoti - GPL-3.0-or-later"
VIAddVersionKey "FileDescription" "Instalador de Clipatron by DarthPoti"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ABORTWARNING
!define MUI_ICON "${__FILEDIR__}\clipatron.ico"
!define MUI_UNICON "${__FILEDIR__}\clipatron.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\instalador-bienvenida.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}\instalador-bienvenida.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${__FILEDIR__}\instalador-cabecera.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "${__FILEDIR__}\instalador-cabecera.bmp"
!define MUI_WELCOMEPAGE_TITLE "Clipatron by DarthPoti ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "Este asistente instalará Clipatron, el plugin de OBS que detecta los mejores momentos de tu directo y guarda los clips solo.$\r$\n$\r$\nSi OBS está abierto, te pedirá que lo cierres antes de copiar los archivos."
!define MUI_DIRECTORYPAGE_TEXT_TOP "Elige la carpeta donde está instalado OBS Studio (la que contiene bin, data y obs-plugins)."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Abrir OBS Studio"
!define MUI_FINISHPAGE_RUN_FUNCTION AbrirOBS

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${PKG}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Spanish"

; Espera a que OBS este cerrado (necesario para sustituir la DLL)
!macro EsperarOBS
  esperar_obs:
    nsExec::ExecToStack 'tasklist /FI "IMAGENAME eq obs64.exe" /NH'
    Pop $0
    Pop $1
    ${StrLoc} $2 $1 "obs64.exe" ">"
    ${If} $2 != ""
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "OBS Studio está abierto.$\r$\n$\r$\nCiérralo y pulsa Reintentar para continuar." /SD IDCANCEL IDRETRY esperar_obs
      Abort
    ${EndIf}
!macroend
!macro UnEsperarOBS
  un_esperar_obs:
    nsExec::ExecToStack 'tasklist /FI "IMAGENAME eq obs64.exe" /NH'
    Pop $0
    Pop $1
    ${UnStrLoc} $2 $1 "obs64.exe" ">"
    ${If} $2 != ""
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "OBS Studio está abierto.$\r$\n$\r$\nCiérralo y pulsa Reintentar para continuar." /SD IDCANCEL IDRETRY un_esperar_obs
      Abort
    ${EndIf}
!macroend


Function .onVerifyInstDir
  IfFileExists "$INSTDIR\bin\64bit\obs64.exe" +2
    Abort
FunctionEnd

Function AbrirOBS
  SetOutPath "$INSTDIR\bin\64bit"
  Exec '"$INSTDIR\bin\64bit\obs64.exe"'
FunctionEnd

Section "Clipatron" SecMain
  !insertmacro EsperarOBS
  SetOutPath "$INSTDIR\obs-plugins\64bit"
  File "${PKG}\obs-plugins\64bit\*.dll"
  SetOutPath "$INSTDIR\data\obs-plugins\clipatron"
  File /r "${PKG}\data\obs-plugins\clipatron\*.*"
  SetOutPath "$INSTDIR\data\obs-plugins\clipatron"
  File "${PKG}\LICENSE"
  File "${PKG}\TERCEROS.md"

  WriteUninstaller "$INSTDIR\data\obs-plugins\clipatron\desinstalar-clipatron.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "DisplayName" "Clipatron by DarthPoti (plugin de OBS)"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "Publisher" "DarthPoti"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "UninstallString" '"$INSTDIR\data\obs-plugins\clipatron\desinstalar-clipatron.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron" "NoRepair" 1
SectionEnd

Section "Uninstall"
  !insertmacro UnEsperarOBS
  ; $INSTDIR aqui es la carpeta del desinstalador
  StrCpy $3 "$INSTDIR\..\..\.."
  Delete "$3\obs-plugins\64bit\clipatron.dll"
  ; libvosk.dll se comparte con Censortron: solo se borra si no esta instalado
  IfFileExists "$3\obs-plugins\64bit\censortron.dll" +2
    Delete "$3\obs-plugins\64bit\libvosk.dll"
  ; las DLL de MinGW se dejan por si otro plugin las usa
  RMDir /r "$3\data\obs-plugins\clipatron"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Clipatron"
  ; tus ajustes (en %APPDATA%\obs-studio\plugin_config\clipatron) no se borran
SectionEnd
