@echo off
rem Builds the 32-bit DroneCam version.dll proxy into ..\build
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
cl /nologo /O2 /MT /W3 /EHsc /arch:SSE2 /D_CRT_SECURE_NO_WARNINGS /LD dronecam.cpp heading.cpp probe.cpp proxy.cpp ^
   /Fo..\build\ /Fe..\build\version.dll /link /DEF:version.def user32.lib kernel32.lib || exit /b 1
del ..\build\version.exp ..\build\version.lib 2>nul
echo OK
