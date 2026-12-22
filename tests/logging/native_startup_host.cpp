#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <cstdint>
#ifdef NDEBUG
#error Active assertions required
#endif
#include "../../src/runtime/diagnostics.hpp"
void seed(HMODULE module,std::uintptr_t rva,void* value){
  auto** slot=reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(module)+rva);
  DWORD old=0,discard=0;assert(VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old));*slot=value;
  assert(VirtualProtect(slot,sizeof(void*),old,&discard));
}
int wmain(int argc,wchar_t** argv){
  assert(argc==5);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  std::filesystem::create_directories(argv[4]);assert(SetEnvironmentVariableW(L"LOCALAPPDATA",argv[4]));
  HMODULE engine=LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  HMODULE game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);assert(engine&&game);
  HMODULE crt=LoadLibraryW(L"ucrtbase.dll");assert(crt);
  void* freeFunction=reinterpret_cast<void*>(GetProcAddress(crt,"free"));assert(freeFunction);
  seed(game,0x137a3d0,freeFunction);seed(engine,0x7e4f38,freeFunction);
  seed(game,0x137ac38,reinterpret_cast<void*>(GetProcAddress(engine,"?GetAnimBind@IModelObject@@QEAAPEAVIAnimBind@@XZ")));
  std::puts("PRIVATE_HOST load shipped ASI after inert mapping; game original code never executed");std::fflush(stdout);
  HMODULE plugin=LoadLibraryW(argv[3]);assert(plugin);
  using State=unsigned(*)();using Stop=BOOL(*)();
  auto state=reinterpret_cast<State>(GetProcAddress(plugin,"CustomGameplayModuleState"));
  auto stop=reinterpret_cast<Stop>(GetProcAddress(plugin,"CustomGameplayShutdown"));assert(state&&stop);
  const auto start=GetTickCount64();while(state()==1 && GetTickCount64()-start<30000)Sleep(10);
  std::printf("PRIVATE_STATE %u\n",state());std::fflush(stdout);
  assert(state()==2);
  using Diagnostics=BOOL(*)(CustomGameplayDiagnostics*,std::uint32_t);
  auto read=reinterpret_cast<Diagnostics>(GetProcAddress(plugin,"CustomGameplayReadDiagnostics"));assert(read);
  CustomGameplayDiagnostics d{};assert(read(&d,sizeof(d)) && d.originalCalls==0 && d.coreTargets==12);
  assert(d.equipmentTargets==12 && d.pickupTargets==2 && d.craftTargets==1 && d.combatTargets==4 && d.inventoryTargets==5 && d.staminaTargets==6);
  assert(stop());assert(read(&d,sizeof(d)) && d.moduleState==6 && d.originalCalls==0 && d.coreTargets==0);std::puts("PASS real shipped ASI initialization and stop; private 1MiB host, no game original calls.");
}
