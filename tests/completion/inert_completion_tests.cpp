#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <array>
#include <cstring>
#include "../../src/runtime/version_guard.hpp"
#include "../../src/runtime/game_hooks.hpp"
#include "../../src/runtime/equipment_hooks.hpp"
#include "../../src/runtime/craft_hooks.hpp"
#include "../../src/runtime/pickup_hooks.hpp"
#include "../../src/runtime/inventory_hooks.hpp"
#include "../../src/runtime/combat_hooks.hpp"
#include "../../src/runtime/stamina_hooks.hpp"
#include "../../src/runtime/volatile_grab_hooks.hpp"
#ifdef NDEBUG
#error Completion verification requires active assertions
#endif
struct TargetSnapshot {std::uintptr_t address=0;std::array<std::uint8_t,64> bytes{};};
template<std::size_t N> void addTargets(std::array<TargetSnapshot,N>& targets,std::size_t& index,HMODULE module,const std::uintptr_t* rvas,std::size_t count){
  for(std::size_t i=0;i<count;++i){assert(index<N);targets[index].address=reinterpret_cast<std::uintptr_t>(module)+rvas[i];std::memcpy(targets[index].bytes.data(),reinterpret_cast<const void*>(targets[index].address),targets[index].bytes.size());++index;}
}
void* seedPointer(HMODULE module,std::uintptr_t rva,void* function){
  auto* value=reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(module)+rva);
  DWORD old=0,discarded=0;assert(VirtualProtect(value,sizeof(void*),PAGE_READWRITE,&old));
  void* previous=*value;*value=function;assert(VirtualProtect(value,sizeof(void*),old,&discarded));
  return previous;
}
int wmain(int argc,wchar_t** argv){
  using namespace dying_light::runtime;
  assert(argc==3);
  // 只映射字节，不执行目标入口、导入、TLS、GUI或任何游戏函数。
  HMODULE engine=LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  HMODULE game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(engine&&game&&validateGameIdentity(game)&&validateOriginalInstructions(game));
  HMODULE crt=LoadLibraryW(L"ucrtbase.dll");assert(crt);
  void* freeFunction=reinterpret_cast<void*>(GetProcAddress(crt,"free"));assert(freeFunction);
  void* originalGameFree=seedPointer(game,0x137a3d0,freeFunction);
  void* originalEngineFree=seedPointer(engine,0x7e4f38,freeFunction);
  void* getAnim=reinterpret_cast<void*>(GetProcAddress(engine,"?GetAnimBind@IModelObject@@QEAAPEAVIAnimBind@@XZ"));
  assert(reinterpret_cast<std::uintptr_t>(getAnim)==reinterpret_cast<std::uintptr_t>(engine)+0x1493f0);
  void* originalGetAnim=seedPointer(game,0x137ac38,getAnim);
  std::array<TargetSnapshot,45> targets{};std::size_t targetIndex=0;
  const std::uintptr_t core[]={0xc58e40,0xd7b380,0xd751c0,0xcd3c20,0xcd4a70,0xd7b56b,0xd49080,0xd49bdd,0xcd60f0,0xbb93a0,0xbc0bc0,0xbae690};
  const std::uintptr_t equipment[]={0xd1cbc0,0xd1f980,0x733910,0x733920,0x10fde0,0x10fdf0,0x733940,0x733950,0x733960,0x733970,0x733980,0x114eb0};
  const std::uintptr_t craft[]={0x84fbb0};
  const std::uintptr_t pickup[]={0xbd9390,0xbb9ec0};
  const std::uintptr_t combat[]={0xac5a50,0x2f6da0,0x2d1e51,0x2d35b0};
  const std::uintptr_t stamina[]={0xdb1d10,0xdb3720,0xbbc2e0,0xbd88f0,0xcefed0,0xdbb392};
  const std::uintptr_t volatileGrab[]={0xecca60,0xb9e180,0xd23212};
  const std::uintptr_t deferredKick[]={0xcfb0d0,0xd03b70,0xc4d920,0xba96c0,0x2abe70,0x2cf4f0,0x8d41c0,0xb9b930,0xd47f20};
  std::array<TargetSnapshot,9> unchangedKick{};std::size_t unchangedIndex=0;
  addTargets(unchangedKick,unchangedIndex,game,deferredKick,9);
  auto verifyUnchangedKick=[&]{for(const auto& target:unchangedKick)assert(std::memcmp(target.bytes.data(),reinterpret_cast<const void*>(target.address),target.bytes.size())==0);};
  const std::uintptr_t inventoryGame[]={0xa784f0,0xa78e60,0xa6d6f0,0xef4340};
  const std::uintptr_t inventoryEngine[]={0xd8940};
  addTargets(targets,targetIndex,game,core,12);addTargets(targets,targetIndex,game,equipment,12);
  addTargets(targets,targetIndex,game,craft,1);addTargets(targets,targetIndex,game,pickup,2);
  addTargets(targets,targetIndex,game,combat,4);addTargets(targets,targetIndex,game,inventoryGame,4);
  addTargets(targets,targetIndex,engine,inventoryEngine,1);addTargets(targets,targetIndex,game,stamina,6);
  addTargets(targets,targetIndex,game,volatileGrab,3);assert(targetIndex==targets.size());
  const auto originalIatGameFree=originalGameFree,originalIatEngineFree=originalEngineFree,originalIatGetAnim=originalGetAnim;
  HMODULE self=GetModuleHandleW(nullptr);
  setHooksActive(false);setEquipmentHooksActive(false);setCraftHooksActive(false);
  setPickupHooksActive(false);setCombatHooksActive(false);setInventoryHooksActive(false);setStaminaHooksActive(false);
  setVolatileGrabHooksActive(false);
  assert(startHooks(game,self));assert(startEquipmentHooks(game,self));
  assert(startCraftHooks(game,self));assert(startPickupHooks(game,self));
  assert(startCombatHooks(game,self));assert(startInventoryHooks(game,self));assert(startStaminaHooks(game,self));
  assert(startVolatileGrabHooks(game,self));
  assert(volatileGrabHookDiagnostics().enabledTargets==3&&volatileGrabHookDiagnostics().originalCalls==0);
  assert(hookDiagnostics().enabledTargets==12);
  assert(equipmentHookDiagnostics().enabledTargets==12);
  assert(craftHookDiagnostics().enabledTargets==1);
  assert(pickupHookDiagnostics().enabledTargets==2);
  assert(combatHookDiagnostics().enabledTargets==4);
  verifyUnchangedKick();
  assert(inventoryHookDiagnostics().enabledTargets==5);
  assert(staminaHookDiagnostics().enabledTargets==6&&staminaHookDiagnostics().ownedTargets==6);
  assert(staminaHookDiagnostics().hookWired&&staminaHookDiagnostics().costPathBound&&staminaHookDiagnostics().debitPathBound&&
         staminaHookDiagnostics().availabilityPathBound&&staminaHookDiagnostics().rawDrainedGateBound);
  assert(staminaHookDiagnostics().originalCalls==0&&staminaHookDiagnostics().rawGateComparisons==0);
  assert(inventoryHookDiagnostics().openingAnimationBound);
  assert(combatHookDiagnostics().uvHookWired);
  assert(hookDiagnostics().originalCalls==0&&equipmentHookDiagnostics().originalCalls==0&&craftHookDiagnostics().originalCalls==0);
  assert(pickupHookDiagnostics().originalCalls==0&&pickupHookDiagnostics().submitted==0);
  assert(combatHookDiagnostics().originalCalls==0&&combatHookDiagnostics().uvReceiptObserved==false);
  assert(inventoryHookDiagnostics().originalCalls==0);
  for(const auto& target:targets)assert(std::memcmp(target.bytes.data(),reinterpret_cast<const void*>(target.address),5)!=0);
  setCombatHooksActive(true);assert(combatHookDiagnostics().active);verifyUnchangedKick();
  setCombatHooksActive(false);assert(!combatHookDiagnostics().active);verifyUnchangedKick();
  assert(resetStaminaHookGeneration(100));setStaminaHooksActive(true);assert(staminaHookDiagnostics().active);verifyUnchangedKick();
  setStaminaHooksActive(false);assert(!staminaHookDiagnostics().active);verifyUnchangedKick();
  assert(resetVolatileGrabHookGeneration(100));setVolatileGrabHooksActive(true);assert(volatileGrabHookDiagnostics().active);
  setVolatileGrabHooksActive(false);assert(!volatileGrabHookDiagnostics().active);
  assert(stopVolatileGrabHooks());
  assert(stopStaminaHooks());assert(stopInventoryHooks());assert(stopCombatHooks());assert(stopPickupHooks());
  assert(stopCraftHooks());assert(stopEquipmentHooks());assert(stopHooks());
  const auto coreStopped=hookDiagnostics();const auto equipmentStopped=equipmentHookDiagnostics();
  const auto craftStopped=craftHookDiagnostics();const auto pickupStopped=pickupHookDiagnostics();
  const auto combatStopped=combatHookDiagnostics();const auto inventoryStopped=inventoryHookDiagnostics();
  const auto staminaStopped=staminaHookDiagnostics();
  const auto volatileStopped=volatileGrabHookDiagnostics();
  assert(volatileStopped.ownedTargets==0&&volatileStopped.enabledTargets==0&&!volatileStopped.active&&volatileStopped.originalCalls==0&&volatileStopped.activeDetours==0);
  assert(staminaStopped.ownedTargets==0&&staminaStopped.enabledTargets==0&&staminaStopped.activeDetours==0&&
         staminaStopped.originalCalls==0&&staminaStopped.rawGateComparisons==0&&!staminaStopped.active&&!staminaStopped.hookWired);
  assert(coreStopped.ownedTargets==0&&coreStopped.enabledTargets==0&&!coreStopped.active&&coreStopped.originalCalls==0);
  assert(equipmentStopped.ownedTargets==0&&equipmentStopped.enabledTargets==0&&!equipmentStopped.active&&equipmentStopped.originalCalls==0);
  assert(craftStopped.ownedTargets==0&&craftStopped.enabledTargets==0&&!craftStopped.active&&craftStopped.originalCalls==0);
  assert(pickupStopped.ownedTargets==0&&pickupStopped.enabledTargets==0&&!pickupStopped.active&&pickupStopped.originalCalls==0&&pickupStopped.submitted==0);
  assert(combatStopped.ownedTargets==0&&combatStopped.enabledTargets==0&&!combatStopped.active&&combatStopped.originalCalls==0);
  assert(inventoryStopped.ownedTargets==0&&inventoryStopped.enabledTargets==0&&!inventoryStopped.active&&inventoryStopped.originalCalls==0);
  assert(coreStopped.activeDetours==0&&equipmentStopped.activeDetours==0&&craftStopped.activeDetours==0);
  assert(pickupStopped.activeDetours==0&&combatStopped.activeDetours==0&&inventoryStopped.activeDetours==0);
  assert(validateOriginalInstructions(game));verifyUnchangedKick();
  for(const auto& target:targets){std::array<std::uint8_t,64> after{};std::memcpy(after.data(),reinterpret_cast<const void*>(target.address),after.size());assert(after==target.bytes);}
  seedPointer(game,0x137ac38,originalGetAnim);
  seedPointer(game,0x137a3d0,originalGameFree);
  seedPointer(engine,0x7e4f38,originalEngineFree);
  assert(*reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(game)+0x137a3d0)==originalIatGameFree);
  assert(*reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(engine)+0x7e4f38)==originalIatEngineFree);
  assert(*reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(game)+0x137ac38)==originalIatGetAnim);
  std::puts("All eight groups (45 exact target prefixes) installed/stopped/restored; six cancelled kick sites + MenuInventory (0x8d41c0) + NativeConsumer (0xb9b930) unchanged throughout; all calls zero; no gameplay executed.");
}
