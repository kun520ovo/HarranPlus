// Fixed user-requested deferral: production owns only four UV hooks.
// Private byte fixture; no game DLL, game function, process or save is used.
#include "../../src/runtime/combat_hooks.cpp"
#include <array>
#include <cassert>
#include <cstdio>
#ifdef NDEBUG
#error Deferral verification requires active assertions
#endif
using namespace dying_light::runtime;
int main() {
  unsigned checks=0;
  auto check=[&](bool v){assert(v);++checks;};
  static_assert(combat::nightKickKnockbackCancelled);
  static_assert(kTargetCount==4);
  constexpr std::uintptr_t deferred[]={0xcfb0d0,0xd03b70,0xc4d920,0xba96c0,0x2abe70,0x2cf4f0};
  for(const auto rva:deferred) {
    bool found=false;
    for(const auto& spec:kSpecs) if(spec.rva==rva) found=true;
    check(!found);
  }
  auto* image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x1c20000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  check(image!=nullptr);
  const auto base=reinterpret_cast<std::uintptr_t>(image);
  for(const auto& spec:kSpecs) std::memcpy(image+spec.rva,spec.bytes,spec.size);
  std::size_t count=0;const auto* native=nativeInstructionGuards(count);
  for(std::size_t i=0;i<count;++i)
    if(native[i].site==NativeGuardSite::LocalPlayerAnchor||native[i].site==NativeGuardSite::RopeOwnerGetter)
      std::memcpy(image+native[i].rva,native[i].bytes,native[i].length);
  auto seed=[&](std::uintptr_t rva,const auto& data){std::memcpy(image+rva,data,sizeof(data));};
  seed(0xac585e,kUvIngressCall);seed(kUvAcceptedContinue,kAcceptedFlagStore);
  seed(0x2f6fa5,kVolatileBaseCall);seed(0x1926e04,kUvHalfSecond);
  seed(0xd208d0,kLightParamsBytes);seed(0xbdd950,kCurrentItemBytes);
  seed(0x6f9e40,kPackedIdBytes);seed(0x2f4d80,kVolatileIndexBytes);seed(0x2e65a0,kPrimeIndexBytes);
  check(guards(base));
  for(const auto rva:deferred){image[rva]=0xcc;check(guards(base));}
  // The remaining active UV entry guards still reject each changed original byte.
  for(const auto& spec:kSpecs){image[spec.rva]^=1;check(!guards(base));image[spec.rva]^=1;check(guards(base));}
  for(const auto state:{CombatHookState::NeverStarted,CombatHookState::Running,CombatHookState::Stopping,CombatHookState::Stopped}) {
    g_state.store(state);g_requested.store(true);g_active.store(true);g_stopping.store(false);
    const auto d=combatHookDiagnostics();
    check(!d.uvSuppressionBound);
    check(d.uvHookWired==(state==CombatHookState::Running));
    check(!d.uvReceiptObserved&&!d.uvSuppressionBound);
  }
  check(g_originalCalls.load()==0);check(g_ownedCount.load()==0);check(g_enabledCount.load()==0);
  VirtualFree(image,0,MEM_RELEASE);
  std::printf("cancelled kick: %u production target/guard/diagnostic assertions passed; four UV targets; game_calls0\n",checks);
}
