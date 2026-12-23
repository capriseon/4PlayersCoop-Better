#include <functional>
#include "story_probe.cpp"
extern "C" __declspec(dllimport) void __stdcall ExitProcess(unsigned);
static std::uint64_t H,R[4]; static std::vector<std::uint64_t> P; static unsigned long long T=100000;
static const Ref player{1,1}, p2{2,2}, foe{3,3};
static Vec3 pos{0,0,1}; static float hdg=0; static int down[256];
static std::string task="none"; static Vec3 dest{}; static float pace=0; static unsigned long long airUntil=0, coverUntil=0; static std::string air; static int issued=0;
static std::vector<std::string> evt; static float wallY=1e9f, wallH=3; static bool climbOK=true; static int relOK=1,packOK=1,crouchOK=1,coverOK=1,refuse=0; static bool low=false; static int foeHp=200; static std::optional<std::pair<float,float>> cur; static bool confined=false;
static std::uint32_t weapon=0x298D4E30u; static const Ref car{9,9}; static Vec3 carPos{500,500,1}; static bool inCar=false; static unsigned long long enterAt=0; static bool engineEnters=true; static int equipCalls=0; static int shots=0; static Vec3 shotAt{}; static int spr=0; static Vec3 foeAt{6,6,0};
bool sim_key(int k){return down[k];} unsigned long long sim_now(){return T;}
#ifndef OLD
namespace { std::optional<coop_input::Cursor> sim_cursor(){ if(!cur) return {}; return coop_input::Cursor{cur->first,cur->second,16.f/9}; } void sim_confine(bool b){confined=b;} 
#else
namespace {
#endif
void sim_seed(std::vector<CloneSlot>& c){ CloneSlot s{}; s.actor=p2; s.device=InputDevice::Keyboard; s.armed=true; s.weaponIdx=0; s.lastEquippedWeapon=weapon; for(auto w:{0x298D4E30u,0x5875B5DCu,0xA4C51AAEu}) remember_arsenal_weapon(s,w,loadout_for_weapon_group(w,false)); c.push_back(s);} }
static float F(std::size_t i){return shvi_u2f(P.at(i));} static Vec3 V(std::size_t i){return Vec3{shvi_u2f(P.at(i)),shvi_u2f(P.at(i)>>32),shvi_u2f(P.at(i+1)),0};}
static void ev(std::string s){ evt.push_back(s);} 
static void proj(Vec3 p,float&x,float&y){ float P0=.6f,D=14; float cy=-D*cosf(P0),cz=D*sinf(P0)+1; float ry=p.y-cy,rz=p.z-cz; float d=ry*cosf(P0)-rz*sinf(P0),u=ry*sinf(P0)+rz*cosf(P0); x=.5f+p.x/d/1.7777f; y=.5f-u/d; }
static bool hit; static Vec3 hp;
static std::uint64_t* call(){ R[0]=R[1]=0; auto is=[](const char*n){return H==shvi_engine_hash(n);}; auto rv=[](Vec3 v){std::memcpy(R,&v,16);}; Ref a=P.size()>1?Ref{P[0],P[1]}:Ref{};
 if(is("PLAYER_PED_ID")){R[0]=player.lo;R[1]=player.hi;}
 else if(is("IS_PLAYER_PLAYING")||is("IS_GAMEPLAY_CAM_RENDERING")||is("IS_SCREEN_FADED_IN")||is("DOES_ENTITY_EXIST")||is("IS_PED_HUMAN")||is("IS_WEAPON_A_GUN")) R[0]=1;
 else if(is("GET_FRAME_TIME")) R[0]=shvi_f2u(.016f);
 else if(is("GET_ENTITY_COORDS")) rv(same(a,car)?carPos:same(a,p2)?pos:same(a,foe)?Vec3{pos.x+foeAt.x,pos.y+foeAt.y,1}:Vec3{-3,0,1});
 else if(is("GET_ENTITY_FORWARD_VECTOR")) rv({-sinf(hdg),cosf(hdg),0});
 else if(is("GET_GAMEPLAY_CAM_COORD")) rv({0,-11,9}); else if(is("GET_GAMEPLAY_CAM_FOV")) R[0]=shvi_f2u(50);
 else if(is("GET_ENTITY_HEALTH")) R[0]=same(a,foe)?foeHp:200; else if(is("GET_ENTITY_MAX_HEALTH")) R[0]=200;
 else if(is("APPLY_DAMAGE_TO_PED")){ foeHp-=(int)P[2]; ev("punch lands"); }
 else if(is("GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS")){ Vec3 w=V(2); rv({w.x+3,w.y,0}); }
 else if(is("GET_ENTITY_BONE_INDEX_BY_NAME")) R[0]=5; else if(is("GET_WORLD_POSITION_OF_ENTITY_BONE")) rv(same(a,p2)?Vec3{pos.x,pos.y,pos.z+(low?.4f:.7f)}:Vec3{pos.x+foeAt.x,pos.y+foeAt.y,1.7f});
 else if(is("_GET_BEST_PED_WEAPON_IN_GROUP")) R[0]=0; else if(is("_GIVE_WEAPON_COLLECTION_TO_PED")){ if(same(a,p2)){refuse=0; ev("loadout");} }
 else if(is("GET_ENTITY_MODEL")) R[0]=77;
 else if(is("GET_SCREEN_COORD_FROM_WORLD_COORD")){ proj(V(0),*(float*)P[2],*(float*)P[3]); R[0]=1; }
 else if(is("GET_CURRENT_PED_WEAPON")){ *(std::uint32_t*)P.at(2)=same(a,p2)?weapon:0; R[0]=1; }
 else if(is("_GET_PED_CURRENT_HELD_WEAPON")) R[0]=same(a,p2)?weapon:0;
 else if(is("SET_CURRENT_PED_WEAPON")){ if(same(a,p2)&&!refuse&&weapon!=(std::uint32_t)P[2]){weapon=P[2]; char b[40]; std::snprintf(b,40,"weapon:%s",weapon_display_name(weapon)); ev(b);} }
 else if(is("GET_PED_AMMO_TYPE_FROM_WEAPON")) R[0]=9; else if(is("GET_PED_AMMO_BY_TYPE")) R[0]=100;
 else if(is("_SHOOT_TRIGGER_AT_COORDS")){++shots; shotAt=V(2);} else if(is("MAKE_PED_RELOAD")) ev("reload");
 else if(is("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE")){ Vec3 f=V(0),t=V(2); hit=f.y<wallY&&t.y>=wallY&&f.z<wallH; float k=hit?(wallY-f.y)/(t.y-f.y):1; hp={f.x+(t.x-f.x)*k,f.y+(t.y-f.y)*k,f.z}; R[0]=1; }
 else if(is("GET_SHAPE_TEST_RESULT")){ *(int*)P[1]=hit; *(Vec3*)P[2]=hp; *(Vec3*)P[3]={0,-1,0}; R[0]=2; }
 else if(is("IS_PED_IN_ANY_VEHICLE")) R[0]=same(a,p2)&&inCar;
 else if(is("GET_VEHICLE_PED_IS_USING")){ if(same(a,p2)&&inCar){R[0]=9;R[1]=9;} }
 else if(is("GET_PED_IN_VEHICLE_SEAT")){ if(inCar&&(int)P[2]==-1){R[0]=2;R[1]=2;} }
 else if(is("IS_VEHICLE_SEAT_FREE")) R[0]=!(inCar&&(int)P[2]==-1); else if(is("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS")) R[0]=3;
 else if(is("GET_VEHICLE_PED_IS_ENTERING")){ if(same(a,p2)&&task=="enter"&&enterAt){R[0]=9;R[1]=9;} }
 else if(same(a,p2)){
  auto newtask=[&](std::string t){ if(T<airUntil) ev("INTERRUPTED "+air+" by "+t); airUntil=0; task=t; ++issued; };
  if(is("TASK_ENTER_VEHICLE")){ newtask("enter"); ev("enter-task"); enterAt=engineEnters?T+1500:0; } else if(is("SET_PED_INTO_VEHICLE")){ inCar=true; ev("seated"); } else if(is("TASK_LEAVE_VEHICLE")){inCar=false; newtask("leave"); ev("leave"); } else if(is("TASK_GO_STRAIGHT_TO_COORD")){ newtask(packOK?"packed":"stuck"); dest=V(2); pace=F(4);} 
  else if(is("TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY")){ newtask(relOK?"direct":"stuck"); Vec3 o=V(4); dest={o.x-3,o.y,1}; pace=F(6);} 
  else if(is("FORCE_PED_MOTION_STATE")){ if(crouchOK==1&&!low){low=true; ev("crouch-state");} } else if(is("TASK_DUCK")){ if(crouchOK==2){low=true;} newtask("duck"); ev("duck"); } else if(is("TASK_COMBAT_PED")){ newtask("fight"); ev("fight"); }
  else if(is("IS_PED_GOING_INTO_COVER")) R[0]=coverOK&&task=="cover"; 
  else if(is("TASK_GO_TO_COORD_ANY_MEANS")){ newtask("path"); dest=V(2); pace=F(4);} 
  else if(is("TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD")){ newtask("aim"); dest=V(2); pace=F(6);} else if(is("SET_ENTITY_COORDS")){ pos=V(2); ev("teleport"); }
  else if(is("TASK_JUMP")){ newtask("jump"); air="jump"; airUntil=T+900; char b[60]; std::snprintf(b,60,"jump heading=%.0f",hdg*57.2958f); ev(b);} 
  else if(is("TASK_CLIMB")){ newtask("climb"); ev("climb"); if(climbOK){air="climb"; airUntil=T+1800;} }
  else if(is("TASK_PUT_PED_DIRECTLY_INTO_COVER")){ newtask("cover"); if(coverOK){Vec3 v=V(2); pos.x=v.x; pos.y=v.y;} ev("cover"); }
  else if(is("TASK_STAND_STILL")) newtask("stand"); else if(is("CLEAR_PED_TASKS")||is("CLEAR_PED_TASKS_IMMEDIATELY")) newtask("clear");
  else if(is("SET_ENTITY_HEADING")) hdg=F(2);
  else if(is("IS_PED_JUMPING")) R[0]=T<airUntil&&air=="jump"; else if(is("IS_PED_CLIMBING")) R[0]=T<airUntil&&air=="climb"; else if(is("IS_PED_SPRINTING")) R[0]=spr;
 }
 return R; }
static void step(){ T+=16; if(task=="enter"&&enterAt&&T>=enterAt){inCar=true;pos=carPos;task="drive";ev("in car");} float dt=.016f; spr=0; if(T<airUntil){ if(air=="climb"&&T+16>=airUntil){pos.y=wallY+1; wallY=1e9f;} else if(air=="jump"){pos.x-=sinf(hdg)*4*dt; if(pos.y+cosf(hdg)*4*dt<wallY-.4f) pos.y+=cosf(hdg)*4*dt;} return; }
 if(task=="aim"&&pace>.5f){ float dx=dest.x-pos.x,dy=dest.y-pos.y,l=std::hypot(dx,dy); if(l>.5f){pos.x+=dx/l*pace*1.6f*dt;pos.y+=dy/l*pace*1.6f*dt;} }
 if((task=="walk"||task=="jump"||task=="stand")&&0){} if(task=="path"||task=="direct"||task=="packed"){ float dx=dest.x-pos.x,dy=dest.y-pos.y,l=std::hypot(dx,dy); if(l>.5f){ hdg=wrap_rad(std::atan2(-dx,dy)); /* model: the engine slows down to arrive, so a full sprint needs room */ spr=pace>2.5f&&l>8; float v=spr?7:pace>=1.9f?4:1.5f; pos.x+=dx/l*v*dt; float ny=pos.y+dy/l*v*dt; if(ny<wallY-.4f) pos.y=ny; } } }
struct Phase{ int ms; const char* name; std::vector<int> keys; std::function<void()> begin; };
#include <functional>
static std::vector<Phase> phases; static std::size_t ph=0; static unsigned long long phStart; static Vec3 phPos; static int phShots,phIssued;
static void begin(){ std::memset(down,0,sizeof down); for(int k:phases[ph].keys) down[k]=1; if(phases[ph].begin) phases[ph].begin(); phStart=T; phPos=pos; evt.clear(); phShots=shots; phIssued=issued; }
static void wait(std::uint32_t){ step(); if(ph>=phases.size()) return; if(T-phStart>=(unsigned)phases[ph].ms){ float s=(T-phStart)/1000.f; std::printf("%-46s moved(%5.1f,%5.1f) %4.1f m/s  tasks/s=%-3d task=%-6s",phases[ph].name,pos.x-phPos.x,pos.y-phPos.y,std::hypot(pos.x-phPos.x,pos.y-phPos.y)/s,(int)((issued-phIssued)/s),task.c_str()); if(shots>phShots) std::printf(" shots=%d dir=%.0f",shots-phShots,std::atan2(shotAt.y-pos.y,shotAt.x-pos.x)*57.2958f); for(auto&e:evt) std::printf(" [%s]",e.c_str()); std::puts(""); if(++ph==phases.size()){std::fflush(stdout);ExitProcess(0);} begin(); } }
static std::function<void()> cursor_at(float ox,float oy){ return [=]{ float x,y; proj({pos.x+ox,pos.y+oy,1},x,y); cur={x,y}; }; }
int main(int ac,char**av){ if(ac>4){relOK=av[1][0]-48;packOK=av[2][0]-48;crouchOK=av[3][0]-48;coverOK=av[4][0]-48;} shvi_api a{}; a.size=sizeof a; a.log=[](const char*s){ if(std::getenv("V")) std::printf("  log %s\n",s);} ; a.native_init=[](std::uint64_t x){H=x;P.clear();}; a.native_push64=[](std::uint64_t v){P.push_back(v);}; a.native_call=call;
 a.native_exists=[](std::uint64_t h){return h==shvi_engine_hash("UI_DRAW_RECT")?0:1;}; a.native_call_succeeded=[]{return 1;}; a.world_get_all=[](std::uint32_t k,shvi_entity_ref*o,int m){ if(k==SHVI_ENTITY_VEHICLE){ if(o&&m>0)o[0]=car; return 1;} if(k!=SHVI_ENTITY_PED) return 0; if(o&&m>0)o[0]=foe; return 1;}; a.script_wait=wait; shvi::api()=&a;
 int S=0x10,L=0xA0; phases={ {200,"settle",{}}, {1500,"hold W",{'W'}}, {1500,"W + D diagonal",{'W','D'}}, {2000,"W + Shift sprint",{'W',S,L}}, {600,"W, then S (reverse)",{'S'}}, {600,"then D (90 degrees)",{'D'}}, {1000,"W + Alt walk",{'W',0xA4,0x12}}, {500,"release",{}},
  {60,"D held, tap Space",{'D',0x20}}, {1400,"  D still held after the jump",{'D'}}, {400,"release",{}},
  {1200,"push W into a wall",{'W'},[]{pos={0,0,1};wallY=2;}}, {60,"  tap Space at the wall",{'W',0x20}}, {2600,"  W still held after the climb",{'W'}}, {400,"release",{}},
  {60,"unclimbable wall, tap Space",{'W',0x20},[]{pos={0,0,1};wallY=1.2f;climbOK=false;}}, {1500,"  after",{}},
  {60,"near a wall, tap Q",{'Q'},[]{pos={0,0,1};hdg=0;wallY=1.3f;}}, {800,"  stay in cover",{}}, {800,"  aim out (RMB) up-right and fire",{1,2},cursor_at(6,6)}, {500,"  release aim, back in cover",{}}, {700,"  walk away with S",{'S'}}, {400,"release",{}},
  {60,"open ground, tap Q",{'Q'},[]{pos={0,0,1};wallY=1e9f;}}, {300,"  after",{}},
  {600,"LMB, cursor on nobody (left)",{1},cursor_at(-6,0)}, {600,"G (automatic lock)",{'G'}},
  {60,"tap 2 (pistol)",{'2'}}, {900,"  after",{}}, {60,"tap 4, first draw refused",{'4'},[]{refuse=1;}}, {2500,"  after",{}}, {60,"tap 1 (fists)",{'1'}}, {900,"  after",{}},
  {60,"LMB with fists, someone close",{1},[]{foeAt={0.3f,1.2f,0};cursor_at(0.3f,1.2f)();}}, {900,"  after",{}}, {500,"RMB with fists",{2}}, {60,"Tab",{9}}, {900,"  after",{}},
  {60,"tap Z (crouch)",{'Z'},[]{low=false;}}, {3000,"  after",{}}, {800,"  crouch-walk W",{'W'}}, {600,"  sprint stands up",{'W',S,L}}, {300,"",{}},
  {60,"next to a parked car, tap F",{'F'},[]{pos={0,0,1};carPos={2,0,1};}}, {2500,"  after",{}}, {60,"tap F in the car",{'F'}}, {2500,"  after",{}},
  {60,"tap 2 then F",{'2'},[]{pos={0,0,1};refuse=1;}}, {60,"  F",{'F'}}, {2500,"  after",{}}, {60,"out",{'F'}}, {2500,"",{}},
  {60,"F, engine ignores the enter task",{'F'},[]{engineEnters=false;pos={0,0,1};}}, {4000,"  after",{}}, {200,"",{}} };
 begin(); run(nullptr); }
