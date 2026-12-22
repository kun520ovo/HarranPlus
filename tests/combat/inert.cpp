#include "../../src/runtime/combat_hooks.hpp"
#include "../../src/runtime/version_guard.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <array>
#ifdef NDEBUG
#error Combat tests require active assertions
#endif
int wmain(int argc,wchar_t** argv) {
  using namespace dying_light::runtime;
  assert(argc==2);
  HMODULE game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(game&&validateGameIdentity(game));
  const auto base=reinterpret_cast<std::uintptr_t>(game);
  constexpr std::uintptr_t targets[]={0xac5a50,0x2f6da0,0x2d1e51,0x2d35b0};
  constexpr std::uintptr_t deferred[]={0xcfb0d0,0xd03b70,0xc4d920,0xba96c0,0x2abe70,0x2cf4f0};
  std::array<std::array<unsigned char,64>,4> saved{};
  std::array<std::array<unsigned char,64>,6> untouched{};
  for(unsigned i=0;i<4;++i)std::memcpy(saved[i].data(),reinterpret_cast<void*>(base+targets[i]),64);
  for(unsigned i=0;i<6;++i)std::memcpy(untouched[i].data(),reinterpret_cast<void*>(base+deferred[i]),64);
  auto noKickChanges=[&]{for(unsigned i=0;i<6;++i)assert(std::memcmp(untouched[i].data(),reinterpret_cast<void*>(base+deferred[i]),64)==0);};
  HMODULE self=GetModuleHandleW(nullptr);
  setCombatHooksActive(false);assert(startCombatHooks(game,self));
  auto d=combatHookDiagnostics();
  assert(d.state==CombatHookState::Running&&d.uvHookWired&&!d.uvSuppressionBound&&!d.uvReceiptObserved);
  assert(d.ownedTargets==4&&d.enabledTargets==4&&!d.active&&d.originalCalls==0);
  for(unsigned i=0;i<4;++i)assert(*reinterpret_cast<unsigned char*>(base+targets[i])==0xe9);
  noKickChanges();assert(resetCombatHookGeneration(100));
  setCombatHooksActive(true);assert(combatHookDiagnostics().active);noKickChanges();
  setCombatHooksActive(false);assert(!combatHookDiagnostics().active);noKickChanges();
  assert(stopCombatHooks());assert(stopCombatHooks());d=combatHookDiagnostics();
  assert(d.ownedTargets==0&&d.enabledTargets==0&&d.activeDetours==0&&d.originalCalls==0);
  for(unsigned i=0;i<4;++i)assert(std::memcmp(saved[i].data(),reinterpret_cast<void*>(base+targets[i]),64)==0);
  noKickChanges();
  std::puts("Combat four UV targets inert install/disable/stop restored 64 bytes; six deferred kick sites unchanged throughout; no game function called.");
}
