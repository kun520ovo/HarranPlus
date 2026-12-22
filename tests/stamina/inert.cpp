#include "../../src/runtime/stamina_hooks.hpp"
#include "../../src/runtime/version_guard.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#ifdef NDEBUG
#error Inert original-PE tests require active assertions
#endif
using namespace dying_light::runtime;
struct Snapshot {std::uintptr_t address=0;std::array<std::uint8_t,64> bytes{};};
static void save(Snapshot& s,std::uintptr_t p){s.address=p;std::memcpy(s.bytes.data(),reinterpret_cast<const void*>(p),64);}
static bool unchanged(const Snapshot& s){return std::memcmp(s.bytes.data(),reinterpret_cast<const void*>(s.address),64)==0;}
int wmain(int argc,wchar_t** argv){
  assert(argc==4);
  HMODULE game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  HMODULE engine=LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(game&&engine&&validateGameIdentity(game)&&validateOriginalInstructions(game));
  std::string engineHash;assert(hashLoadedModuleFile(engine,engineHash));assert(engineHash=="4e4fb486758ffeffa8970d8b1cce9216bcb9b0a7026f6ef844ebd4fa753c2633");
  const auto base=reinterpret_cast<std::uintptr_t>(game),engineBase=reinterpret_cast<std::uintptr_t>(engine);
  constexpr std::uintptr_t rvas[]={0xdb1d10,0xdb3720,0xbbc2e0,0xbd88f0,0xcefed0,0xdbb392};
  // Existing groups: 6 core +12 equipment +1 craft +4 pickup +4 UV +4
  // inventory (3 Game, 1 Engine). None are installed by this test.
  constexpr std::uintptr_t previousGame[]={0xc58e40,0xd7b380,0xd751c0,0xcd3c20,0xcd4a70,0xd7b56b,
    0xd1cbc0,0xd1f980,0x733910,0x733920,0x10fde0,0x10fdf0,0x733940,0x733950,0x733960,0x733970,0x733980,0x114eb0,
    0x84fbb0,0xbd9390,0xd47f20,0xb9b930,0xbb9ec0,0x788270,0xac5a50,0x2f6da0,0x2d1e51,0x2d35b0,0x8d41c0,0xa784f0,0xa78e60};
  constexpr std::uintptr_t cancelledKick[]={0xcfb0d0,0xd03b70,0xc4d920,0xba96c0,0x2abe70,0x2cf4f0};
  std::array<Snapshot,6> saved{};std::array<Snapshot,32> previous{};std::array<Snapshot,6> kick{};
  for(unsigned i=0;i<6;++i)save(saved[i],base+rvas[i]);
  for(unsigned i=0;i<31;++i)save(previous[i],base+previousGame[i]);save(previous[31],engineBase+0xd8940);
  for(unsigned i=0;i<6;++i)save(kick[i],base+cancelledKick[i]);
  for(const auto r:rvas)for(const auto old:previousGame)assert(r+64<=old||old+64<=r);
  auto untouched=[&]{for(const auto& p:previous)assert(unchanged(p));for(const auto& p:kick)assert(unchanged(p));};
  unsigned assertions=0;auto check=[&](bool ok){assert(ok);++assertions;};
  HMODULE self=GetModuleHandleW(nullptr);
  setStaminaHooksActive(false);
  if(std::wcscmp(argv[3],L"positive")!=0){
    const std::uintptr_t p=std::wcscmp(argv[3],L"wrong-caller")==0?base+0xdbfb6b:base+0xbbc2e0;
    const auto originalByte=*reinterpret_cast<std::uint8_t*>(p);DWORD old=0,discard=0;
    check(VirtualProtect(reinterpret_cast<void*>(p),1,PAGE_EXECUTE_READWRITE,&old)!=0);*reinterpret_cast<std::uint8_t*>(p)=originalByte^1;
    check(!startStaminaHooks(game,self));const auto d=staminaHookDiagnostics();check(d.state==StaminaHookState::Failed&&d.ownedTargets==0&&d.enabledTargets==0&&d.originalCalls==0);
    *reinterpret_cast<std::uint8_t*>(p)=originalByte;check(VirtualProtect(reinterpret_cast<void*>(p),1,old,&discard)!=0);check(stopStaminaHooks());
    for(const auto& s:saved)check(unchanged(s));untouched();check(validateGameIdentity(game));
    std::printf("stamina inert original-byte negative guard: %u assertions passed; mapped-image-only byte restored; Game/Engine files unchanged; game_calls=0\n",assertions);return 0;
  }
  check(startStaminaHooks(game,self));auto d=staminaHookDiagnostics();check(d.state==StaminaHookState::Running&&d.hookWired&&d.costPathBound&&d.debitPathBound&&d.availabilityPathBound&&d.rawDrainedGateBound);
  check(d.ownedTargets==6&&d.enabledTargets==6&&!d.active&&d.selfPinned);check(d.originalCalls==0&&d.rawGateComparisons==0);
  for(const auto& s:saved)check(std::memcmp(s.bytes.data(),reinterpret_cast<const void*>(s.address),5)!=0);
  untouched();check(resetStaminaHookGeneration(101));const auto epoch=staminaHookDiagnostics().epoch;
  setStaminaHooksActive(true);check(staminaHookDiagnostics().active);untouched();setStaminaHooksActive(false);check(!staminaHookDiagnostics().active&&staminaHookDiagnostics().epoch>epoch);
  check(stopStaminaHooks());check(stopStaminaHooks());d=staminaHookDiagnostics();
  check(d.state==StaminaHookState::Stopped&&!d.active&&d.ownedTargets==0&&d.enabledTargets==0&&d.activeDetours==0);
  check(d.originalCalls==0&&d.costOverrides==0&&d.debitOverrides==0&&d.availabilityOverrides==0&&d.rawGateComparisons==0&&d.rawGateOverrides==0);
  for(const auto& s:saved)check(unchanged(s));untouched();check(validateGameIdentity(game)&&validateOriginalInstructions(game));
  std::string gameHashAfter,engineHashAfter;check(hashLoadedModuleFile(game,gameHashAfter)&&gameHashAfter==supportedGameSha256);check(hashLoadedModuleFile(engine,engineHashAfter)&&engineHashAfter==engineHash);
  std::printf("stamina inert six exact targets: %u assertions passed; 64 bytes restored at every target; previous 31 targets + six cancelled kick sites unchanged throughout; game_calls=0\n",assertions);
}
