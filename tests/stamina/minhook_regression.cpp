// Private MinHook dependency/Win64 floating-parameter regression only.
// This fixture is not the Game binding and is not a gameplay acceptance test.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../third_party/minhook-1.3.4/include/MinHook.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifdef NDEBUG
#error Private MinHook regressions require active assertions
#endif
struct Args {float baseline;void* p;void* proxy;std::uint8_t heavy,empty;};
static unsigned originalCalls=0,detourCalls=0;
static Args last{};
using Cost=float(__fastcall*)(void*,void*,std::uint8_t,std::uint8_t);
static Cost saved=nullptr;
__declspec(noinline) static float __fastcall ownCost(void* p,void* proxy,std::uint8_t heavy,std::uint8_t empty){
  ++originalCalls;last={*static_cast<float*>(p),p,proxy,heavy,empty};return last.baseline+static_cast<float>(heavy)*0.125f+static_cast<float>(empty)*0.25f;
}
static float __fastcall ownDetour(void* p,void* proxy,std::uint8_t heavy,std::uint8_t empty){++detourCalls;return saved(p,proxy,heavy,empty);}
int main(){
  unsigned checks=0;auto check=[&](bool v){assert(v);++checks;};
  std::array<std::uint8_t,64> before{};std::memcpy(before.data(),reinterpret_cast<const void*>(&ownCost),before.size());
  check(MH_Initialize()==MH_OK);void* trampoline=nullptr;
  check(MH_CreateHook(reinterpret_cast<void*>(&ownCost),reinterpret_cast<void*>(&ownDetour),&trampoline)==MH_OK);saved=reinterpret_cast<Cost>(trampoline);
  check(MH_EnableHook(reinterpret_cast<void*>(&ownCost))==MH_OK);
  float baseline=7.125f;int proxy=42;
  for(std::uint8_t heavy=0;heavy<2;++heavy)for(std::uint8_t empty=0;empty<2;++empty){
    const auto o=originalCalls,d=detourCalls;const auto actual=ownCost(&baseline,&proxy,heavy,empty);
    check(actual==baseline+static_cast<float>(heavy)*0.125f+static_cast<float>(empty)*0.25f);
    check(originalCalls==o+1&&detourCalls==d+1);check(last.p==&baseline&&last.proxy==&proxy&&last.heavy==heavy&&last.empty==empty);
  }
  check(MH_DisableHook(reinterpret_cast<void*>(&ownCost))==MH_OK);
  check(std::memcmp(before.data(),reinterpret_cast<const void*>(&ownCost),before.size())==0);
  const auto d=detourCalls,o=originalCalls;check(ownCost(&baseline,&proxy,0,0)==baseline);check(originalCalls==o+1&&detourCalls==d);
  check(MH_RemoveHook(reinterpret_cast<void*>(&ownCost))==MH_OK);saved=nullptr;
  check(std::memcmp(before.data(),reinterpret_cast<const void*>(&ownCost),before.size())==0);check(MH_Uninitialize()==MH_OK);
  std::printf("private MinHook Win64 cost ABI/exact-once/64-byte restore: %u assertions passed; self-owned fixture, game_calls=0\n",checks);
}
