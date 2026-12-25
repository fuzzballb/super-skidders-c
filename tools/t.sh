#!/bin/bash
# t.sh <nv|in> "<test commands>" : runs a hidden test and prints its log
S="$(cygpath -m "${TMPDIR:-/tmp}")/skidders-test"; mkdir -p "$S"   # "@" in a command stands for this folder
D=$S/save-$1; mkdir -p $D
E=SuperSkidders.exe; [ $1 = in ] && E=SuperSkidders-Intel.exe
SKID_SAVE="$(cygpath -w "$D")" SKID_SIZE=${SIZE:-1920x1080} SKID_TEST="${2//@/$S}" timeout ${T:-110} "$(dirname $0)/../build/$E"
echo "exit $?"; cut -c1-600 $D/log.txt | head -${N:-40}
