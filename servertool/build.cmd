@echo off
rem Builds AC1ModServerTool.exe into the folder above this one (the AC1Mod folder). Run from anywhere.
setlocal
pushd "%~dp0.." || exit /b 1
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "AC1MOD_VS=%%I"
    if not defined AC1MOD_VS (
        echo Install Visual Studio Build Tools with the Desktop development with C++ workload.
        popd
        exit /b 1
    )
)
if defined AC1MOD_VS (
    set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
    call "%AC1MOD_VS%\VC\Auxiliary\Build\vcvars64.bat" || (popd & exit /b 1)
)
if not exist servertool\build mkdir servertool\build
rc /nologo /fo servertool\build\tool.res servertool\tool.rc || (popd & exit /b 1)
cl /nologo /std:c17 /utf-8 /W4 /WX /wd4100 /wd4201 /wd4204 /wd4221 /O2 /MT /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 /D_CRT_SECURE_NO_WARNINGS /Fo:servertool\build\ servertool\ui.c servertool\engine.c servertool\guide.c launch.c servertool\build\tool.res /Fe:AC1ModServerTool.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:NO user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib advapi32.lib dwmapi.lib uxtheme.lib msimg32.lib iphlpapi.lib ws2_32.lib winhttp.lib bcrypt.lib
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
