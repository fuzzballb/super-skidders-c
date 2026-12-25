@echo off
rem Builds the game with Visual Studio's C compiler. Two programs come out of it:
rem   SuperSkidders.exe        asks for the fast (NVIDIA or AMD) graphics chip
rem   SuperSkidders-Intel.exe  uses the chip Windows normally picks
setlocal
cd /d "%~dp0"
if not defined VCINSTALLDIR call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
set F=/nologo /O2 /fp:fast /W3 /wd4244 /wd4305 /wd4267 /wd4100 /wd4996 /wd4018 /wd4005 /MT /GL /Zi /Fd:build\game.pdb src\main.c
set L=/link /subsystem:windows /incremental:no /debug /pdbaltpath:%%_PDB%% /opt:ref /opt:icf opengl32.lib user32.lib gdi32.lib ole32.lib avrt.lib advapi32.lib shell32.lib
cl %F% /Fo:build\nv.obj /Fe:build\SuperSkidders.exe %L% || exit /b 1
cl %F% /DUSE_INTEL /Fo:build\in.obj /Fe:build\SuperSkidders-Intel.exe %L% || exit /b 1
