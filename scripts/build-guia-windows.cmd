@echo off
rem Clipatron by DarthPoti - ventana de la guia para Windows (clipatron-guia.dll)
rem Copyright (C) 2026 DarthPoti
rem SPDX-License-Identifier: GPL-3.0-or-later
rem
rem Se compila con MSVC porque el Qt que trae OBS para Windows esta hecho con
rem MSVC. El resto del plugin se sigue compilando con MinGW (build-windows.sh).
rem Uso (en Windows con Visual Studio 2022): set QT_DIR=ruta\qt6 & scripts\build-guia-windows.cmd
setlocal
if "%QT_DIR%"=="" (echo Indica QT_DIR ^(Qt6 de obs-deps^) & exit /b 1)
set ROOT=%~dp0..
set OUT=%ROOT%\build\guia-windows
if not exist "%OUT%" mkdir "%OUT%"

where cl >nul 2>nul
if errorlevel 1 (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSDIR=%%i
)
if not "%VSDIR%"=="" call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul

cl /nologo /std:c++17 /O2 /MD /EHsc /W3 /utf-8 /permissive- /Zc:__cplusplus /DNDEBUG ^
  /DCT_GUIDE_DLL /DQT_NO_DEBUG /DUNICODE /D_UNICODE ^
  /I"%QT_DIR%\include" /I"%QT_DIR%\include\QtCore" /I"%QT_DIR%\include\QtGui" /I"%QT_DIR%\include\QtWidgets" ^
  "%ROOT%\src\guide-qt.cpp" /LD /Fo"%OUT%\\" /Fe"%OUT%\clipatron-guia.dll" ^
  /link /NOLOGO "%QT_DIR%\lib\Qt6Widgets.lib" "%QT_DIR%\lib\Qt6Gui.lib" "%QT_DIR%\lib\Qt6Core.lib"
if errorlevel 1 exit /b 1
dumpbin /exports "%OUT%\clipatron-guia.dll" | findstr ct_guide_qt_show || exit /b 1
dumpbin /dependents "%OUT%\clipatron-guia.dll"
echo Listo: %OUT%\clipatron-guia.dll
