@echo off
echo ============================================
echo   Compilando littlekievv.vst3 para Windows
echo ============================================
cmake -B build -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 (
  echo Error: instala CMake (https://cmake.org) y Visual Studio Build Tools (C++).
  pause
  exit /b 1
)
cmake --build build --config Release --target littlekievv_VST3
if errorlevel 1 (
  pause
  exit /b 1
)
if exist "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" (
  echo Generando instalador littlekievv_Setup.exe...
  "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer_windows.iss
)
echo.
echo LISTO! Plugin VST3 en:
echo   build\littlekievv_artefacts\Release\VST3\littlekievv.vst3
echo Instalador (si Inno Setup esta instalado) en:
echo   dist\littlekievv_Setup.exe
pause
