@echo off
setlocal
where cl >nul 2>nul
if not errorlevel 1 goto build

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto novs

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto novs
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto novs

:build
cl /nologo /std:c++20 /utf-8 /EHsc /O2 /W3 /DUNICODE /D_UNICODE ^
   src\main.cpp ^
   src\recorder.cpp ^
   src\capture\screen_capture.cpp ^
   src\capture\audio_capture.cpp ^
   src\capture\display_info.cpp ^
   src\capture\window_capture.cpp ^
   src\capture\camera_capture.cpp ^
   src\encode\ffmpeg_writer.cpp ^
   src\encode\recovery.cpp ^
   src\encode\mux.cpp ^
   src\encode\compositor.cpp ^
   src\ui\settings.cpp ^
   src\ui\tray.cpp ^
   src\ui\indicator.cpp ^
   src\ui\region_selector.cpp ^
   src\ui\gfx.cpp ^
   src\ui\bar.cpp ^
   src\ui\settings_panel.cpp ^
   src\ui\source_picker.cpp ^
   src\ui\scene_editor.cpp ^
   src\ui\thumbnails.cpp ^
   /link /SUBSYSTEM:WINDOWS d3d11.lib dxgi.lib dxguid.lib ole32.lib user32.lib shell32.lib gdi32.lib gdiplus.lib windowsapp.lib mfplat.lib mf.lib mfreadwrite.lib mfuuid.lib ^
   /OUT:ryu.exe
if errorlevel 1 goto fail
del /q *.obj 2>nul
echo Compilado: ryu.exe
exit /b 0

:novs
echo No encontre Visual Studio con el compilador de C++.
exit /b 1

:fail
echo Fallo la compilacion.
exit /b 1
