#!/bin/bash
# sym.sh <nv|in> offsets... : names the places in a crash log
E=SuperSkidders.exe; [ $1 = in ] && E=SuperSkidders-Intel.exe; shift
for a in "$@"; do printf "0x%x\n" $((0x140000000 + 0x$a)); done | "/c/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/llvm-symbolizer.exe" --obj="$(dirname $0)/../build/$E" | grep -v '^$'
