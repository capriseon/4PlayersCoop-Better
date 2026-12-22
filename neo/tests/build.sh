set -e
cd /home/claude/neo-build; mkdir -p t/game t/run/shvi; G="x86_64-w64-mingw32-g++-posix -std=c++17 -O1 -w"
$G -O2 -static -shared -s /home/claude/neo/neo/coop_neo.cpp -o t/coop_neo.asi -lpsapi
x86_64-w64-mingw32-dlltool -d gameinput.def -l libgi.a
$G title.cpp -nostartfiles -Wl,--entry=entry -Wl,--dynamicbase -Wl,--export-all-symbols -o t/title0.exe libgi.a -lkernel32
python3 - <<'P'
import struct
b=bytearray(open('t/title0.exe','rb').read()); pe=struct.unpack_from('<I',b,0x3c)[0]
struct.pack_into('<I',b,pe+8,1794606036)
n=struct.unpack_from('<H',b,pe+6)[0]; opt=struct.unpack_from('<H',b,pe+20)[0]; sec=pe+24+opt; sa,fa=struct.unpack_from('<II',b,pe+24+32)
va=0xC60000; raw=(len(b)+fa-1)//fa*fa; b+=bytes(raw-len(b)); code=bytearray(b'\xcc'*0x10000); struct.pack_into('<Bi',code,0xCB20,0xE8,0xF51CB0-0xC6CB20-5); b+=code
struct.pack_into('<8sIIIIIIHHI',b,sec+n*40,b'.far',0x10000,va,0x10000,raw,0,0,0,0,0x60000020)
struct.pack_into('<H',b,pe+6,n+1); struct.pack_into('<I',b,pe+24+56,va+0x10000)
open('t/game/game_scarlett_master.exe','wb').write(b)
P
$G -static -shared core.cpp -o t/run/shvi/shvi_core.dll
$G -static host.cpp -o t/host.exe
