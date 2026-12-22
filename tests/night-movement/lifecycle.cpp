#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include <set>
namespace fixture {
HMODULE game=nullptr;
int failEnable=-1, failDisable=-1, failRemove=-1;
unsigned enableCount=0;
std::set<void*> owned,enabled;
std::vector<unsigned> disabled;
BOOL WINAPI pin(DWORD flags,LPCWSTR address,HMODULE* result) {
  const auto p=reinterpret_cast<std::uintptr_t>(address),base=reinterpret_cast<std::uintptr_t>(game);
  if(p>=base && p<base+0x1e20000){*result=game;return TRUE;}
  return GetModuleHandleExW(flags,address,result);
}
}
#define GetModuleHandleExW fixture::pin
#include "../../src/runtime/game_hooks.cpp"
#undef GetModuleHandleExW
using namespace dying_light::runtime;
namespace fixture {
unsigned index(void* target){for(unsigned i=0;i<kTargetCount;++i)if(target==reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(game)+kSpecs[i].rva))return i;assert(false);return 99;}
}
extern "C" {
MH_STATUS WINAPI MH_Initialize(){return MH_OK;}
MH_STATUS WINAPI MH_CreateHook(void* target,void*,void** original){assert(fixture::owned.insert(target).second);*original=target;return MH_OK;}
MH_STATUS WINAPI MH_EnableHook(void* target){if(static_cast<int>(fixture::enableCount++)==fixture::failEnable)return MH_ERROR_MEMORY_PROTECT;assert(fixture::enabled.insert(target).second);return MH_OK;}
MH_STATUS WINAPI MH_DisableHook(void* target){const auto i=fixture::index(target);fixture::disabled.push_back(i);if(static_cast<int>(i)==fixture::failDisable)return MH_ERROR_MEMORY_PROTECT;fixture::enabled.erase(target);return MH_OK;}
MH_STATUS WINAPI MH_RemoveHook(void* target){assert(!fixture::enabled.count(target));if(static_cast<int>(fixture::index(target))==fixture::failRemove)return MH_ERROR_MEMORY_ALLOC;fixture::owned.erase(target);return MH_OK;}
}
int main(int argc,char** argv){
  assert(argc==2);using namespace fixture;
  auto* image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x1e20000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));assert(image);game=reinterpret_cast<HMODULE>(image);
  std::size_t count=0;const auto guards=nativeInstructionGuards(count);for(std::size_t i=0;i<count;++i)std::memcpy(image+guards[i].rva,guards[i].bytes,guards[i].length);
  const bool startup=std::strcmp(argv[1],"startup-failure")==0;
  if(startup){failEnable=7;failDisable=5;}
  assert(startHooks(game,GetModuleHandleW(nullptr))==!startup);
  if(startup){
    assert(!hookDiagnostics().active && hookDiagnostics().state==HookState::Failed);
    assert(g_owned[1].enabled && g_owned[5].enabled && !owned.empty());
    failDisable=-1;assert(stopHooks());
  }else if(!std::strcmp(argv[1],"disable-order")){
    failDisable=7;assert(!stopHooks());assert((disabled==std::vector<unsigned>{11,10,9,8,7}));assert(enabled.size()==8 && owned.size()==12);
    failDisable=5;disabled.clear();assert(!stopHooks());assert((disabled==std::vector<unsigned>{7,6,5}));assert(g_owned[1].enabled && g_owned[5].enabled);
    failDisable=-1;assert(stopHooks());
  }else if(!std::strcmp(argv[1],"inflight")){
    {CallScope outer;assert(!stopHooks());assert(enabled.empty() && owned.size()==12);}
    assert(stopHooks());
  }else if(!std::strcmp(argv[1],"remove-retry")){
    failRemove=7;const auto continuation=DyingLightMovementSprintContinue;
    assert(!stopHooks());assert(enabled.empty() && owned.size()==1 && g_owned[7].created);
    assert(DyingLightMovementSprintContinue==continuation);
    failRemove=-1;assert(stopHooks());assert(DyingLightMovementSprintContinue==continuation);
  }else assert(false);
  assert(owned.empty() && enabled.empty() && !hookDiagnostics().active && hookDiagnostics().ownedTargets==0);
  VirtualFree(image,0,MEM_RELEASE);std::printf("PASS core movement lifecycle: %s; injected MinHook failures, no game code executed\n",argv[1]);
}
