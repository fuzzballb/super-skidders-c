#!/bin/bash
# quick development build of both programs, side by side
cd "$(dirname $0)/.."
cat > build/dev.cmd <<'E2'
@echo off
cd /d "%~dp0.."
if not defined VCINSTALLDIR call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set L=/link /subsystem:windows /incremental:no /debug /opt:ref opengl32.lib user32.lib gdi32.lib ole32.lib avrt.lib advapi32.lib shell32.lib
set F=/nologo /O2 /fp:fast /W3 /wd4244 /wd4305 /wd4267 /wd4996 /wd4018 /wd4005 /MT /Zi src\main.c
if %1==nv (cl %F% /Fd:build\nv.pdb /Fo:build\nv.obj /Fe:build\SuperSkidders.exe %L%) else (cl %F% /DUSE_INTEL /Fd:build\in.pdb /Fo:build\in.obj /Fe:build\SuperSkidders-Intel.exe %L%)
E2
sed -i 's/$/\r/' build/dev.cmd
P="$(cygpath -w $PWD)\\build\\dev.cmd"
cmd //c "$P" nv 2>&1 | grep -E "error|warning" > build/err.txt & cmd //c "$P" in > /dev/null 2>&1 & wait
cat build/err.txt; grep -q error build/err.txt || { mkdir -p build/backup; cp src/* build/backup/; }; ! grep -q error build/err.txt
