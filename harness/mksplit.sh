#!/bin/bash
# mksim.sh <repo> <out>: build the real run() loop against sim.cpp's fake engine
mkdir -p simsrc && cp $1/probe/*.h $1/probe/*.inl $1/probe/*.cpp simsrc/ && python3 - <<'P'
import re
p='simsrc/story_probe.cpp'; s=open(p).read()
def rep(a,b):
    global s
    assert s.count(a)>=1,a; s=s.replace(a,b)
NS='namespace A = floored;' if 'namespace A = floored;' in s else 'namespace A = shvi::nativedb::all;'
rep(NS,'bool sim_key(int); unsigned long long sim_now(); bool sim_spawn(std::size_t, unsigned long long); shvi_entity_ref sim_spawned(shvi_entity_ref);\n'+NS)
rep('    const auto* api = shvi::api();\n    if (!SHVI_API_HAS(api, script_object_unpin)','    sample = std::make_unique<trainer::Trainer>(); if (sim_spawn(slot, modelOverride)) return true;\n    const auto* api = shvi::api();\n    if (!SHVI_API_HAS(api, script_object_unpin)')
rep('const Ref confirmed = it->sample->ConfirmedSpawn();','const Ref confirmed = sim_spawned(it->sample->ConfirmedSpawn());')
rep('bool key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }','bool key_down(int vk) { return sim_key(vk); }')
rep('coop_input::GameHasFocus()','true')
rep('inputBridge.Read(hostInput)','(inputBridge.Read(hostInput), sim_host(hostInput))'); rep('inputBridge.SetRoute(','sim_route(')
s=s.replace('void run(void*) {','bool sim_host(coop_input::Snapshot&); void sim_route(coop_input::Route);\nvoid run(void*) {',1)
s=s.replace('coop_input::TakeMouseLook()','sim_look()').replace('A::GET_SCREEN_COORD_FROM_WORLD_COORD(at, x, y)','A::GET_SCREEN_COORD_FROM_WORLD_COORD(at, x, y)')
s=s.replace('void run(void*) {','coop_input::MouseLook sim_look(); void sim_mode(coop_split::Mode&);\nvoid run(void*) {',1) if 'split.mode' in s else s
s=s.replace('    split.minimap = !coop','    sim_mode(split.mode);\n    split.minimap = !coop')
s=s.replace('coop_input::ReadCursor()','sim_cursor()').replace('coop_input::ConfineCursor(','sim_confine(')
s,n=re.subn(r'std::uint64_t now_ms\(\) \{.*?\n\}','std::uint64_t now_ms() { return sim_now(); }',s,flags=re.S); assert n==1
rep('void run(void*) {','''std::optional<coop_input::Cursor> sim_cursor(); void sim_confine(bool); void sim_seed(std::vector<CloneSlot>&);
void run(void*) {''')
rep('    std::vector<CloneSlot> clones;\n    std::vector<CloneSlot> corpses;','    std::vector<CloneSlot> clones; sim_seed(clones);\n    std::vector<CloneSlot> corpses;')
if 'std::optional<coop_input::Cursor>' in s and 'struct Cursor' not in open('simsrc/coop_input_bridge.h').read():
    s=s.replace('std::optional<coop_input::Cursor> sim_cursor(); void sim_confine(bool); ','')
i=s.index('        std::uint64_t tNow = static_cast<std::uint64_t>('); j=s.index(';',i)+1
s=s[:i]+'        std::uint64_t tNow = sim_now();'+s[j:]
s,n=re.subn(r'(float dt = )std::chrono::duration<float>\(tickClock - lastTickClock\)\.count\(\);',r'\1 0.016f;',s); assert n==1
s=s.replace('turn_on(split.sameTried, Extra::SameDetail, 13)','split.sameTried = true') # Its eight seconds would fall into what the scenarios time.
open(p,'w').write(s)
P
x86_64-w64-mingw32-g++-posix -std=c++17 -O1 -static -w -Isdk/sdk/include -Isdk/samples/trainer -Isimsrc $3 ${SIM:-sim.cpp} simsrc/coop_input_bridge.cpp ${SPLITSRC} -o $2 -luser32 -lgdi32 2>&1 | grep -E 'error|undefined' | head
