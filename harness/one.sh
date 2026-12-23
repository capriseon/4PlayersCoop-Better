#!/bin/bash
# one.sh <job>: one of the tests, with its verdict in result.txt. Everything runs from /home/claude, as in the workspace.
H=/home/claude/split-build; S=/home/claude/split; cd $H; mkdir -p obj
Xvfb :7 -screen 0 1280x800x24 >/dev/null 2>&1 &
env -i HOME=$HOME DISPLAY=:7 PATH=/usr/bin:/bin WINEDEBUG=-all WINEPREFIX=/tmp/wpsplit timeout 200 wineboot -i >/dev/null 2>&1
x86_64-w64-mingw32-gcc-posix -O1 -w -shared fakengx.c -o _nvngx.dll 2>&1 | grep error
for f in buffer hook trampoline hde/hde64; do x86_64-w64-mingw32-gcc-posix -O2 -w -c $S/probe/minhook/src/$f.c -o obj/$(basename $f).o; done
sims() { for v in "$@"; do rm -rf /tmp/par/q; mkdir -p /tmp/par/q; cd /tmp/par/q; echo -n "$v: "; V=$v timeout 120 bash $H/runs.sh /tmp/sf.exe | grep -E "FAIL|ALL OK|exit [^0]" | tr '\n' ' '; echo; done; }
{
case $1 in
  unit) bash mk.sh $S test /tmp/reg.exe 2>&1 | grep " error"; bash runs.sh /tmp/reg.exe | grep -vE "every 75 ms" | tail -4;;
  mod) bash mk.sh $S asi /tmp/x.asi 2>&1 | grep " error"; x86_64-w64-mingw32-g++-posix -std=c++17 -O1 -w -static -Isdk/sdk/include -Isdk/samples/trainer load.cpp -o load.exe 2>&1 | grep error; bash runs.sh load.exe 'Z:\tmp\x.asi' | tail -3;;
  sims1) SIM=simact-feat.cpp bash mksplit.sh $S /tmp/sf.exe; sims 3 4 5 6 7 8 9 a b c d;;
  sims2) SIM=simact-feat.cpp bash mksplit.sh $S /tmp/sf.exe; sims g h k n t w y f z u;;
  walk) SIM=simact.cpp bash mksplit.sh $S /tmp/sa.exe; mkdir -p /tmp/par/q; cd /tmp/par/q; V=p timeout 120 bash $H/runs.sh /tmp/sa.exe | grep -E "FAIL|ALL OK|exit [^0]";;
  *) bash $1.sh 2>&1 | grep -E "FAIL|ALL OK|NO DEVICE|error:|exit [^0]|told anything";;
esac
} > /tmp/result.txt 2>&1
cat /tmp/result.txt
