@echo off
setlocal

set "VS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VS%" (
  echo [error] vcvars64.bat not found: %VS%
  exit /b 1
)

call "%VS%" >nul
if errorlevel 1 (
  echo [error] failed to initialize the MSVC environment
  exit /b 1
)

cd /d "%~dp0src"
if not exist "..\dist" mkdir "..\dist"
if not exist "..\obj\exe" mkdir "..\obj\exe"
del /q "..\obj\exe\*.obj" 2>nul

echo [1/4] compiling resources
rc /nologo /fo "..\obj\exe\app.res" app.rc
if errorlevel 1 exit /b 1

echo [2/4] compiling core (C)
cl /nologo /O2 /std:c11 /W3 /D_CRT_SECURE_NO_WARNINGS /c ^
   /Fo..\obj\exe\ main.c install.c settings.c engine.c update.c
if errorlevel 1 exit /b 1

echo [3/4] compiling ui (C++)
cl /nologo /O2 /EHsc /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /c ^
   /Fo..\obj\exe\ui.obj ui.cpp
if errorlevel 1 exit /b 1

echo [4/4] linking phoenix-stereo.exe
link /nologo /OUT:..\dist\phoenix-stereo.exe /SUBSYSTEM:WINDOWS ^
   ..\obj\exe\main.obj ..\obj\exe\ui.obj ..\obj\exe\install.obj ^
   ..\obj\exe\settings.obj ..\obj\exe\engine.obj ..\obj\exe\update.obj ^
   ..\obj\exe\app.res ^
   user32.lib gdi32.lib advapi32.lib shell32.lib gdiplus.lib winhttp.lib bcrypt.lib
if errorlevel 1 exit /b 1

del /q "..\dist\*.pdb" "..\dist\*.lib" "..\dist\*.exp" 2>nul

echo.
echo [done] output:
dir /b "..\dist"
for /f "skip=1 delims=" %%H in ('certutil -hashfile "..\dist\phoenix-stereo.exe" SHA256') do (
  echo SHA256^(phoenix-stereo.exe^) = %%H
  goto :hashdone
)
:hashdone
endlocal
