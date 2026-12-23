#include <windows.h>
#include <shvi/shvi.h>
#include <cstdio>
#include <cstdint>
static std::uint64_t h, r[4], n; static int waits; static void (*fn)(void*);
static LONG WINAPI crash(EXCEPTION_POINTERS* e){ std::printf("CRASH %lx\n", e->ExceptionRecord->ExceptionCode); std::fflush(stdout); ExitProcess(3); }
int main(int, char** v){ SetUnhandledExceptionFilter(crash);
 HMODULE m=LoadLibraryA(v[1]); if(!m){std::printf("load failed %lu\n",GetLastError());return 1;}
 auto load=(int(*)(const shvi_api*))GetProcAddress(m,"shvi_plugin_load");
 static shvi_api a{}; a.size=sizeof a; a.abi_major=SHVI_ABI_MAJOR; a.abi_minor=SHVI_ABI_MINOR;
 a.log=[](const char*s){std::printf("log: %s\n",s);}; a.native_init=[](std::uint64_t x){h=x;++n;}; a.native_push64=[](std::uint64_t){};
 a.native_call=[]{ r[0]=r[1]=0; return r;}; a.native_exists=[](std::uint64_t){return 1;}; a.native_call_succeeded=[]{return 1;};
 a.world_get_all=[](std::uint32_t,shvi_entity_ref*,int){return 0;};
 a.script_wait=[](std::uint32_t){ if(++waits==50){std::printf("script loop alive after %d waits, %llu native calls\n",waits,(unsigned long long)n); std::fflush(stdout); ExitProcess(0);} };
 a.script_register=[](void*,void(*f)(void*),void*){fn=f;return (int)SHVI_OK;};
 int rc=load(&a); std::printf("shvi_plugin_load=%d\n",rc); std::fflush(stdout); if(fn) fn(nullptr); }
