#include <windows.h>
typedef unsigned U; static int made, live, lastf;
__declspec(dllexport) U NVSDK_NGX_D3D12_CreateFeature(void*l,int f,void*p,void**h){ (void)l;(void)p; if(f!=1&&f!=13) return 0xBAD00001; lastf=f; static int ids[64]; ids[made]=made+100; *h=&ids[made++]; live++; return 1; }
void (*g_eval)(void*,const void*,const void*);
__declspec(dllexport) void SetEval(void*f){ g_eval=(void(*)(void*,const void*,const void*))f; }
__declspec(dllexport) U NVSDK_NGX_D3D12_EvaluateFeature(void*l,const void*h,const void*p,const void*c){ (void)c; if(g_eval) g_eval(l,h,p); return 1; }
__declspec(dllexport) U NVSDK_NGX_D3D12_ReleaseFeature(void*h){ (void)h; live--; return 1; }
__declspec(dllexport) int Made(void){return made;} __declspec(dllexport) int Live(void){return live;}
__declspec(dllexport) int LastKind(void){return lastf;}
