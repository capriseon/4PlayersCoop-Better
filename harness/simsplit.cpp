#include <functional>
#include "story_probe.cpp"
extern "C" __declspec(dllimport) void __stdcall ExitProcess(unsigned);
static std::uint64_t H,R[4]; static std::vector<std::uint64_t> P; static unsigned long long T=100000;
static const Ref player{1,1}, p2{2,2}, foe{3,3};
static Vec3 pos{0,0,1}; static float hdg=0; static int down[256];
static std::string task="none"; static Vec3 dest{}; static float pace=0; static unsigned long long airUntil=0, coverUntil=0; static std::string air; static int issued=0;
static std::vector<std::string> evt; static float wallY=1e9f, wallH=3; static bool climbOK=true; static int relOK=1,packOK=1,crouchOK=1,coverOK=1,refuse=0; static bool low=false; static int foeHp=200; static std::optional<std::pair<float,float>> cur; static bool confined=false;
static std::uint32_t weapon=0x298D4E30u; static const Ref car{9,9}; static Vec3 carPos{500,500,1}; static bool inCar=false, p1InCar=false; static unsigned long long enterAt=0; static bool engineEnters=true; static int equipCalls=0; static int shots=0; static Vec3 shotAt{}; static int spr=0; static Vec3 foeAt{6,6,0};
bool sim_spawn(std::size_t, unsigned long long){ return false; } shvi_entity_ref sim_spawned(shvi_entity_ref r){ return r; }
bool sim_key(int k){return down[k];} unsigned long long sim_now(){return T;}
#ifndef OLD
namespace { std::optional<coop_input::Cursor> sim_cursor(){ if(!cur) return {}; return coop_input::Cursor{cur->first,cur->second,16.f/9}; } void sim_confine(bool b){confined=b;} 
#else
namespace {
#endif
static coop_split::Mode simMode=coop_split::Mode::Always; static coop_input::MouseLook lookNow{}; coop_input::MouseLook sim_look(){ auto l=lookNow; l.aspect=16.f/9; lookNow={}; return l; } void sim_mode(coop_split::Mode& m){ m=simMode; }
void sim_seed(std::vector<CloneSlot>& c){ CloneSlot s{}; s.actor=p2; s.device=InputDevice::Keyboard; s.armed=true; s.weaponIdx=0; s.lastEquippedWeapon=weapon; for(auto w:{0x298D4E30u,0x5875B5DCu,0xA4C51AAEu}) remember_arsenal_weapon(s,w,loadout_for_weapon_group(w,false)); c.push_back(s);} }
static float F(std::size_t i){return shvi_u2f(P.at(i));} static Vec3 V(std::size_t i){return Vec3{shvi_u2f(P.at(i)),shvi_u2f(P.at(i)>>32),shvi_u2f(P.at(i+1)),0};}
static void ev(std::string s){ evt.push_back(s);} 
static void proj(Vec3 p,float&x,float&y){ float P0=.6f,D=14; float cy=-D*cosf(P0),cz=D*sinf(P0)+1; float ry=p.y-cy,rz=p.z-cz; float d=ry*cosf(P0)-rz*sinf(P0),u=ry*sinf(P0)+rz*cosf(P0); x=.5f+p.x/d/1.7777f; y=.5f-u/d; }
static Vec3 p1At{-3,0,1}; static bool hit; static Vec3 hp;
static std::uint64_t* call(){ R[0]=R[1]=0; auto is=[](const char*n){return H==shvi_engine_hash(n);}; auto rv=[](Vec3 v){std::memcpy(R,&v,16);}; Ref a=P.size()>1?Ref{P[0],P[1]}:Ref{};
 if(is("PLAYER_PED_ID")){R[0]=player.lo;R[1]=player.hi;}
 else if(is("IS_PLAYER_PLAYING")||is("IS_GAMEPLAY_CAM_RENDERING")||is("IS_SCREEN_FADED_IN")||is("DOES_ENTITY_EXIST")||is("DOES_ENTITY_HAVE_DRAWABLE")||is("IS_PED_HUMAN")||is("IS_WEAPON_A_GUN")) R[0]=1;
 else if(is("GET_FRAME_TIME")) R[0]=shvi_f2u(.016f);
 else if(is("GET_ENTITY_COORDS")) rv(same(a,car)?carPos:same(a,p2)?pos:same(a,foe)?Vec3{pos.x+foeAt.x,pos.y+foeAt.y,1}:p1At);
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
 else if(is("IS_PED_IN_ANY_VEHICLE")) R[0]=(same(a,p2)&&inCar)||(!same(a,p2)&&!same(a,foe)&&p1InCar);
 else if(is("GET_VEHICLE_PED_IS_USING")){ if((same(a,p2)&&inCar)||(!same(a,p2)&&!same(a,foe)&&p1InCar)){R[0]=9;R[1]=9;} }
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

static void menu_key(){ g_reqToggleMenu.store(true); }
static bool warpStop=false;
// Fake graphics side.
static coop_split::Status st=coop_split::Status::Idle; static coop_split::FrameInput last; static int starts=0,stops=0,pubs=0,released=0,dynViews=0; static unsigned long long liveAt=0; static std::string failWhy;
static coop_scene::Mode worldNow=coop_scene::Mode::Off; static unsigned long long worldAt=0;
namespace { bool sim_host(coop_input::Snapshot&){ return false; } void sim_route(coop_input::Route){} }
static bool ownLight=false; static coop_screens::Screen screenNow{};
namespace coop_split { void FarDetail(coop_far::Way){} void FsrHalves(bool){} bool HasFsrHalves(){ return false; } bool Start(const void*,Log,std::string&){ ++starts; st=Status::Starting; liveAt=T+300; return true;} void Publish(FrameInput f){ ++pubs; last=std::move(f); if(st==Status::Starting&&T>=liveAt) st=Status::Live; } void SwapPictures(){} void SteadyLight(bool){} void OwnStore(bool){} bool ShotBesideP2(coop_feel::Gun,float,float,bool){return true;} SoundNews SteadySound(bool,bool,const std::string&){return {};} void FsrThree(bool){} bool HasFsrThree(){ return false; } int WatchCalls(){return 0;} bool NextCall(const std::uint32_t*,const std::uint32_t*,std::string&){return false;} bool GunPunch(coop_feel::Gun,float,float){return true;} void NotePeople(const void*,const void*){} bool LearnObjects(const std::vector<SeenObject>&,Log){return false;} int ObjectsNear(Point3,float,float,std::uint64_t*,int){return -1;} void Stop(){ if(st!=Status::Failed){ if(st!=Status::Idle)++stops; st=Status::Idle; } } Status Current(){return st;} std::string Failure(){return failWhy;} void Release(){++released; st=Status::Idle;} void Shutdown(){} void Sharpen(bool){} bool DlssLoaded(){return true;} bool StopFrameWarp(Log,bool on){ warpStop=on; return true; } void SeeEveryone(bool){} bool NextIsP2(){return false;} void OwnLighting(bool on){ownLight=on;} void OwnPast(bool){} void SmoothHalves(bool,bool){} void MoreDetail(bool){} bool HasMoreDetail(){return true;} coop_screens::Screen GameScreen(){return screenNow;} std::uintptr_t GameImage(){return 0;} bool NoteCode(Log){return false;} const shvi_api* KeepNotes(const shvi_api* a){return a;} void DropNotes(){} bool WatchReaders(){return true;} void PlaceWorld(coop_scene::Mode m){ if(m!=worldNow){ worldNow=m; worldAt=T; } } }
static int bad=0; static void ck(bool c,const char*w){ if(!c)++bad; std::printf("%s %s\n",c?"ok  ":"FAIL",w); }
static std::vector<std::pair<int,std::function<void()>>> steps; static std::size_t si=0; static unsigned long long nextAt=0; static Vec3 mark; static int seen;
static void wait2(std::uint32_t){ step(); if(T<nextAt) return; if(si>=steps.size()){ std::printf(bad?"FAILED %d\n":"ALL OK\n",bad); std::fflush(stdout); ExitProcess(bad); } auto& s=steps[si++]; s.second(); nextAt=T+s.first; }
static bool say(const char* w,int side){ for(auto&i:last.overlay) if(i.text&&i.words.find(w)!=std::string::npos&&(side<0||(i.x>=.5f)==(side==1))) return true; return false; }
static float yawOf(){ return std::atan2(-last.p2.forward.x,last.p2.forward.y); }
int main(int ac,char**av){ if(ac>1&&av[1][1]=='p') simMode=coop_split::Mode::Apart; shvi_api a{}; a.size=sizeof a; a.log=[](const char*s){ if(std::getenv("V")) std::printf("  log %s\n",s);} ; a.native_init=[](std::uint64_t x){H=x;P.clear();}; a.native_push64=[](std::uint64_t v){P.push_back(v);};
 a.native_call=[]{ if(H==kPublishCoopView&&P.size()&&P[0]) {++dynViews; static std::uint64_t r[4]; r[0]=1; return r;} if(H==shvi_engine_hash("VI_COOP_OVERLAY_READY")){static std::uint64_t r[4]; r[0]=1; return r;} if(H==shvi_engine_hash("GET_GAMEPLAY_CAM_ROT")){ static std::uint64_t r[4]; Vec3 v{-.1f,0,0}; std::memcpy(r,&v,16); return r;} return call(); };
 a.native_exists=[](std::uint64_t){return 1;}; a.native_call_succeeded=[]{return 1;}; a.world_get_all=[](std::uint32_t k,shvi_entity_ref*o,int m){ if(k==SHVI_ENTITY_VEHICLE){ if(o&&m>0)o[0]=car; return 1;} if(k!=SHVI_ENTITY_PED) return 0; if(o&&m>0)o[0]=foe; return 1;}; a.entity_ptr=[](const shvi_entity_ref*)->void*{return nullptr;}; a.script_wait=wait2; shvi::api()=&a;
 auto key=[](std::vector<int> k){ std::memset(down,0,sizeof down); for(int x:k) down[x]=1; }; foeAt={0,400,0};
 if(simMode==coop_split::Mode::Always) steps={ {700,[=]{}},
  {100,[=]{ ck(st==coop_split::Status::Live&&starts==1,"starts and goes live"); dynViews=0; ck(last.p2.position.y<pos.y-2&&std::fabs(yawOf())<.05f,"camera sits behind P2"); ck(std::fabs(std::remainder(std::atan2(-last.decoy.forward.x,last.decoy.forward.y),6.2832f))>3,"decoy looks away"); }},
  {1000,[=]{ mark=pos; key({'W'}); }}, {60,[=]{ ck(pos.y-mark.y>1&&std::fabs(pos.x-mark.x)<.3f,"W walks away from the camera"); lookNow.x=714; key({}); }},
  {60,[=]{ ck(std::fabs(yawOf()+1.571f)<.03f,"mouse turns the camera 90 degrees right"); }}, {1000,[=]{ mark=pos; key({'W'}); }}, {200,[=]{ ck(pos.x-mark.x>1&&std::fabs(pos.y-mark.y)<.4f,"W follows the camera"); key({}); lookNow.x=-714; }},
  {600,[=]{ seen=shots; key({1,2}); }}, {60,[=]{ float d=std::atan2(shotAt.x-last.p2.position.x,shotAt.y-last.p2.position.y), e=std::atan2(last.p2.forward.x,last.p2.forward.y); ck(shots>seen,"fires"); ck(std::fabs(d-e)<.01f,"free shots meet the crosshair"); float x,y; ck(last.p2.project({shotAt.x,shotAt.y,shotAt.z},x,y)&&std::fabs(x-.5f)<.01f&&std::fabs(y-.5f)<.01f,"in height too"); }},
  {500,[=]{ foeAt={last.p2.along(12).x-pos.x,last.p2.along(12).y-pos.y,0}; }}, {60,[=]{ bool tag=false; for(auto&i:last.overlay) tag|=i.color.r==255&&i.color.g==88&&!i.text; ck(tag,"crosshair turns red on a target"); if(const char*d=std::getenv("DUMP")){ FILE*o=fopen(d,"wb"); for(auto&i:last.overlay) fprintf(o,"%d|%f|%f|%f|%f|%d|%d|%d|%d|%d|%d|%s\n",i.text,i.x,i.y,i.w,i.h,i.color.r,i.color.g,i.color.b,i.color.a,i.bold,i.align,i.words.c_str()); fclose(o);}  ck(std::fabs(shotAt.x-pos.x-foeAt.x)<.4f&&std::fabs(shotAt.y-pos.y-foeAt.y)<.4f,"free shots pass through the one under it"); key({4}); }}, {100,[=]{ key({}); }}, {60,[=]{ ck(say("1 marked",0)&&say("1 marked",1),"a mark shows in both halves"); foeAt={4,8,0}; }},
  {500,[=]{ }}, {60,[=]{ float x,y; bool in=last.p2.project({shotAt.x,shotAt.y,shotAt.z},x,y); ck(in&&std::fabs(x-.5f)<.02f,"someone well off the crosshair is not taken"); key({}); foeAt={0,400,0}; }},
  {300,[=]{ key({}); }}, {60,[=]{ bool other[2]{},life[2]{}; for(auto&i:last.overlay){ const int h=i.x>=.5f; if(i.text&&i.words.rfind(h?"P1":"P2",0)==0) other[h]=true; if(!i.text&&i.w>.08f&&i.h<.008f&&i.color.r>200) life[h]=true; if(i.text&&i.words.rfind(h?"P2":"P1",0)==0) other[h]=false; } if(!(other[0]&&other[1])) for(auto&i:last.overlay) if(i.text) std::printf("     text %.3f %.3f %s\n",i.x,i.y,i.words.c_str()); ck(other[0]&&other[1],"each half points to the other player only"); ck(life[1],"P2 has his own health bar"); ck(warpStop,"Frame Warp is kept off from the start"); int bar=0; for(auto&i:last.overlay) bar+=i.x<-.001f||i.x+i.w>1.001f; ck(!bar,"nothing leaves the window"); ck(dynViews==0,"the shared camera stays out of the way"); seen=stops; menu_key(); }},
  {400,[=]{ }}, {100,[=]{ ck(stops==seen+1&&st==coop_split::Status::Idle,"the menu gives the whole screen back"); menu_key(); }}, {800,[=]{ }}, {60,[=]{ ck(st==coop_split::Status::Live,"and it returns afterwards"); mark=pos; carPos={pos.x+1.5f,pos.y,1}; key({'F'}); }}, {2500,[=]{ key({}); }}, {60,[=]{ ck(inCar&&st==coop_split::Status::Live,"P2 can take his own car"); float d=std::hypot(last.p2.position.x-carPos.x,last.p2.position.y-carPos.y); ck(d>5.5f&&d<8,"the camera backs off behind it"); }},
  {60,[=]{ mark=last.p2.position.z==0?pos:Vec3{last.p2.position.x,last.p2.position.y,last.p2.position.z}; seen=shots; key({1,2}); }}, {900,[=]{ }}, {60,[=]{ ck(shots>seen,"P2 shoots from the car"); float x,y; bool in=last.p2.project({shotAt.x,shotAt.y,shotAt.z},x,y); ck(in&&std::fabs(x-.5f)<.02f&&std::fabs(y-.5f)<.03f,"at his crosshair, as on foot"); float d=std::hypot(last.p2.position.x-carPos.x,last.p2.position.y-carPos.y); ck(d<5.2f,"the camera moves in to aim"); key({}); }},
  {60,[=]{ p1InCar=true; p1At=carPos; seen=stops; dynViews=0; }}, {1500,[=]{ }}, {60,[=]{ ck(st==coop_split::Status::Live&&stops==seen,"riding together keeps both pictures"); ck(dynViews==0,"and no shared camera takes over"); seen=shots; key({1,2}); }}, {900,[=]{ }}, {60,[=]{ float x,y; bool in=last.p2.project({shotAt.x,shotAt.y,shotAt.z},x,y); ck(shots>seen&&in&&std::fabs(x-.5f)<.02f&&std::fabs(y-.5f)<.03f,"P2 still shoots at his crosshair"); key({}); p1InCar=false; }}, {300,[=]{ }},
  {200,[=]{ failWhy="extra frames"; st=coop_split::Status::Failed; }}, {60,[=]{ }}, {600,[=]{ seen=starts; }}, {60,[=]{ ck(starts==seen,"a failure is not retried on its own"); }} };
 else steps={ {900,[=]{ }}, {100,[=]{ ck(starts==0,"together: no split"); p1At={-30,0,1}; }}, {900,[=]{ }}, {60,[=]{ ck(starts==1&&st==coop_split::Status::Live,"30 m apart: split"); p1At={-18,0,1}; }}, {300,[=]{ }}, {60,[=]{ ck(st==coop_split::Status::Live,"18 m: still split"); p1At={-8,0,1}; }}, {300,[=]{ }}, {60,[=]{ ck(st==coop_split::Status::Idle&&stops==1,"8 m: joined again"); }} };
 run(nullptr); }
