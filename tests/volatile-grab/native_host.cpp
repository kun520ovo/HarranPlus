// Reuse the established original gate/reader fixture, not its old test main.
#define wmain PriorGrabTestMain
#include "../grab/native_host.cpp"
#undef wmain
#include "../../src/runtime/volatile_grab_hooks.cpp"
#include <array>
#include <limits>
#include <thread>

namespace vgtest {
Fixture* fixture=nullptr;
LONG CALLBACK crash(EXCEPTION_POINTERS* e){
  std::fprintf(stderr,"EXCEPTION code=%lx rip=%llx image_rva=%llx read=%llx\n",e->ExceptionRecord->ExceptionCode,
      static_cast<unsigned long long>(e->ContextRecord->Rip),
      static_cast<unsigned long long>(e->ContextRecord->Rip-(fixture?fixture->image.address():0)),
      static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
  return EXCEPTION_CONTINUE_SEARCH;
}
Memory attacker{0x2000}, attacker2{0x2000}, avtable{0x1100}, subtable{0x800}, module{0x1200}, module2{0x1200};
Memory root{0x600}, context{0x100}, cvtable{0x800}, handle{0x80};
Memory stateOther{0x200}, timer{0x100}, timerVtable{0x80}, foreign{0x3000};
Memory localEntries{1200*8},globalEntries{1200*8},extraRows{1200*0x20};
unsigned actorWrites=0,playerWrites=0,releases=0,originalChecks=0;
bool denyNative=false;
std::uint64_t fakeClockMs=100000;
std::uint64_t readFakeClock() noexcept {return fakeClockMs;}
std::uint32_t sampleValue=12582912; // 0.75: old 0.5 must reject, restored 1 passes.
void seed(){fixture->image.put(kRandom,(((std::uint64_t(sampleValue)<<24)-11)*kInverse)&kMask);}
bool __fastcall no(void*){return false;}
bool __fastcall yes(void*){return true;}
void* __fastcall nil(void*){return nullptr;}
float __fastcall zeroFloat(void*){return 0;}
void* __fastcall position(void*,float* out){out[0]=out[1]=out[2]=0;return out;}
void* __fastcall transform(void*,const float* in,float* out){std::memcpy(out,in,12);return out;}
float __fastcall angle(float){return 0;}
int __fastcall kind(void*,int,void*){return 5;}
int __fastcall variant(void*,int,int,void*){return 0;}
void __fastcall setKind(void* p,int value){std::memcpy(static_cast<char*>(p)+0x664,&value,4);++actorWrites;}
void __fastcall setVariant(void*,int){++actorWrites;}
void __fastcall markActor(void*,bool begin,void*){if(begin)++actorWrites;else ++releases;}
void __fastcall markPlayer(void* p,bool begin,void*){assert(p==fixture->actor.p);fixture->state.put(0x10,std::uint8_t(begin));if(begin)++playerWrites;else ++releases;}
void __fastcall finalCommit(void*,int){++actorWrites;}
bool __fastcall twoChecks(void* p,void* a,int type){
  if(denyNative)return false;
  const auto native=reinterpret_cast<bool(__fastcall*)(void*,void*,int)>(fixture->image.address()+0xb9e180);
  for(unsigned n=0;n<2;++n){seed();++originalChecks;if(!native(p,a,type))return false;}
  return true;
}
void setup(Fixture& f,HMODULE original){
  fixture=&f;const auto* source=reinterpret_cast<const unsigned char*>(original);
  f.image.copy(0xecca60,source+0xecca60,0x2f7);
  f.image.copy(0xb9e180,source+0xb9e180,0x362);
  f.image.copy(0x365310,source+0x365310,64);
  f.image.copy(0x191c60,source+0x191c60,0x20);
  f.image.copy(0x1926800,source+0x1926800,0x2200); // original numeric constants only
  for(unsigned i=0;i<1200;++i){
    localEntries.put(i*8,(i<896?f.localRows.address():extraRows.address())+i*0x20);
    globalEntries.put(i*8,(i<896?f.globalRows.address():extraRows.address())+i*0x20);
  }
  f.localTable.put(0,localEntries.address());f.globalTable.put(0,globalEntries.address());
  f.image.copy(0x1702c80,f.actorVtable.p,f.actorVtable.size);
  f.actor.put(0,f.image.address()+0x1702c80);f.actor.put(0xbb8,f.state.address());
  f.image.put(0x1702c80+0x2e8,f.image.address()+0xecca60);
  f.image.put(0x1702c80+0x308,f.image.address()+0xb9e180);
  f.image.put(0x1469da8+0x900,f.image.address()+0x2f7d40);
  f.image.put(0x1c16348,root.address());root.put(0x540,context.address());
  context.put(0,cvtable.address());context.put(0xb8,handle.address());cvtable.put(0x7a0,reinterpret_cast<std::uintptr_t>(&nil));
  handle.put(0x50,std::uintptr_t{1});handle.put(0x58,f.actor.address());
  attacker.put(0,avtable.address());attacker.put(0x28,subtable.address());attacker.put(0x50,std::uint8_t{1});
  attacker.put(0xd80,module.address());module.put(0,f.image.address()+0x1469da8);module.put(0x40,attacker.address());module.put(0x4c,0.0f);
  attacker2.put(0,avtable.address());attacker2.put(0x28,subtable.address());attacker2.put(0x50,std::uint8_t{1});
  attacker2.put(0xd80,module2.address());module2.put(0,f.image.address()+0x1469da8);module2.put(0x40,attacker2.address());module2.put(0x4c,0.0f);
  subtable.put(0x698,reinterpret_cast<std::uintptr_t>(&no));subtable.put(0x690,reinterpret_cast<std::uintptr_t>(&no));
  avtable.put(0x270,f.image.address()+0x191c60);f.image.put(0x1702c80+0x270,f.image.address()+0x191c60);
  avtable.put(0xb8,reinterpret_cast<std::uintptr_t>(&position));f.image.put(0x1702c80+0xb8,reinterpret_cast<std::uintptr_t>(&position));
  avtable.put(0x7c0,reinterpret_cast<std::uintptr_t>(&yes));avtable.put(0x7a8,reinterpret_cast<std::uintptr_t>(&no));
  avtable.put(0x360,reinterpret_cast<std::uintptr_t>(&variant));avtable.put(0x378,reinterpret_cast<std::uintptr_t>(&setKind));
  avtable.put(0x380,reinterpret_cast<std::uintptr_t>(&setVariant));avtable.put(0x388,reinterpret_cast<std::uintptr_t>(&markActor));
  f.actor.put(0x28,subtable.address());
  f.image.put(0x1702c80+0x310,reinterpret_cast<std::uintptr_t>(&twoChecks));
  f.image.put(0x1702c80+0x348,reinterpret_cast<std::uintptr_t>(&no));
  f.image.put(0x1702c80+0x358,reinterpret_cast<std::uintptr_t>(&kind));
  f.image.put(0x1702c80+0x360,reinterpret_cast<std::uintptr_t>(&variant));
  f.image.put(0x1702c80+0x378,reinterpret_cast<std::uintptr_t>(&setKind));
  f.image.put(0x1702c80+0x380,reinterpret_cast<std::uintptr_t>(&setVariant));
  f.image.put(0x1702c80+0x390,reinterpret_cast<std::uintptr_t>(&markPlayer));
  f.image.put(0x1702c80+0x6b8,reinterpret_cast<std::uintptr_t>(&no));
  f.image.put(0x1702c80+0x120,reinterpret_cast<std::uintptr_t>(&no));
  f.actor.put(0xba0,stateOther.address());f.actor.put(0xcd8,stateOther.address());
  f.actor.put(0xc58,stateOther.address());f.actor.put(0xc40,stateOther.address());
  timer.put(0,timerVtable.address());timerVtable.put(0x30,reinterpret_cast<std::uintptr_t>(&now));f.actor.put(0xbf8,timer.address());
  // now() in the existing fixture asserts its state receiver: share that state.
  f.actor.put(0xbf8,f.state.address());
  f.image.jump(0xd52200,&no);f.image.jump(0x112d720,&zeroFloat);
  f.image.put(0x137b938,reinterpret_cast<std::uintptr_t>(&transform));
  f.image.jump(0x134eca2,&angle);f.image.jump(0xece6f0,&finalCommit);
  foreign.put(0,f.image.address()+0x1702c80);
  assert(FlushInstructionCache(GetCurrentProcess(),f.image.p,f.image.size));
}
void setPos(Memory& obj,float x,float z){obj.put(0x808,x);obj.put(0x80c,0.0f);obj.put(0x810,z);}
void reset(){fixture->reset();fixture->chance(0.5f);setPos(fixture->actor,0.0f,0.0f);setPos(attacker,0.0f,0.0f);setPos(attacker2,0.0f,0.0f);actorWrites=playerWrites=releases=originalChecks=0;denyNative=false;sampleValue=12582912;dying_light::runtime::clearThrottleState();fakeClockMs+=12000;}
bool pair(bool begin=true,int type=0,void* who=nullptr){return reinterpret_cast<bool(__fastcall*)(void*,bool,void*,int)>(fixture->image.address()+0xecca60)(who?who:attacker.p,begin,fixture->actor.p,type);}
}

int wmain(int argc,wchar_t** argv){
  using namespace dying_light::runtime;
  assert(argc==2);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  setvbuf(stdout,nullptr,_IONBF,0);AddVectoredExceptionHandler(1,&vgtest::crash);
  HMODULE original=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(original&&validateGameIdentity(original));Fixture f(original);vgtest::setup(f,original);
  FreeLibrary(original);assert(!GetModuleHandleW(L"gamedll_x64_rwdi.dll"));
  std::array<std::array<unsigned char,32>,3> before{};
  constexpr std::uintptr_t sites[]={0xecca60,0xb9e180,0xd23212};
  for(unsigned i=0;i<3;++i)std::memcpy(before[i].data(),f.image.p+sites[i],32);
  assert(startVolatileGrabHooks(reinterpret_cast<HMODULE>(f.image.p),GetModuleHandleW(nullptr)));
  g_grabClock.store(&vgtest::readFakeClock);
  std::puts("STAGE hooks installed");
  assert(volatileGrabHookDiagnostics().ownedTargets==3);
  vgtest::reset();
  // Standalone original gate, with no outer context, retains its old threshold.
  const auto sharedBefore=volatileGrabHookDiagnostics();
  check(!f.sample(12582912));check(f.sample(8388608));check(!f.sample(8388609));
  const auto sharedAfter=volatileGrabHookDiagnostics();
  check(sharedAfter.sharedComparisons==sharedBefore.sharedComparisons+3);
  check(sharedAfter.sharedPassed==sharedBefore.sharedPassed+1 && sharedAfter.sharedDenied==sharedBefore.sharedDenied+2);
  check(sharedAfter.lastSharedChance==0.5f && sharedAfter.lastSharedSample>0.5f);
  // A gate invocation for an object that is no longer the local player does
  // not enter the user-visible local diagnostics, while preserving its result.
  vgtest::handle.put(0x58,vgtest::foreign.address());check(!f.sample(12582912));
  check(volatileGrabHookDiagnostics().sharedComparisons==sharedAfter.sharedComparisons);
  vgtest::handle.put(0x58,f.actor.address());
  std::puts("STAGE standalone gate passed");
  // Actual native eligibility + gate + reader now restores only the Volatile
  // base delta. No independent sample is charged at this preliminary stage.
  auto eligibility=reinterpret_cast<bool(__fastcall*)(void*,void*,int)>(f.image.address()+0xb9e180);
  vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker.p,0));check(volatileGrabHookDiagnostics().decisions==0);
  std::puts("STAGE eligibility passed");
  unsigned passed=0;g_sequence.store(0);
  for(unsigned n=0;n<4096;++n){vgtest::reset();const auto prior=volatileGrabHookDiagnostics();const bool result=vgtest::pair();passed+=result;
    const auto d=volatileGrabHookDiagnostics();check(d.decisions==prior.decisions+1);
    check(vgtest::playerWrites==unsigned(result));check(vgtest::originalChecks==(result?2u:0u));
    if(!result)check(vgtest::actorWrites==0&&f.state.get<std::uint8_t>(0x10)==0);
  }
  check(passed>500&&passed<730);
  check(volatileGrabHookDiagnostics().nativeAccepted==passed && volatileGrabHookDiagnostics().nativeDenied==0);
  std::printf("PASS pair_original_bytes samples=4096 admitted=%u two_native_eligibility_checks_per_admit=1 blocked_state_writes=0\n",passed);
  // Exact separate Prime module (factory index33, cached +D40), plus negative
  // controls for accidentally reading the Volatile slot or another owner.
  vgtest::attacker.put(0xd80,std::uintptr_t{0});vgtest::attacker.put(0xd40,vgtest::module.address());
  vgtest::module.put(0,f.image.address()+0x145feb0);g_sequence.store(0);unsigned primePass=0;
  for(unsigned n=0;n<256;++n){vgtest::reset();const auto old=volatileGrabHookDiagnostics().decisions;
    primePass+=vgtest::pair();check(volatileGrabHookDiagnostics().decisions==old+1);}
  check(primePass>15&&primePass<65);
  for(unsigned negative=0;negative<3;++negative){vgtest::reset();
    if(negative==0)vgtest::module.put(0,f.image.address()+0x1469da8);
    if(negative==1){vgtest::module.put(0,f.image.address()+0x145feb0);vgtest::module.put(0x40,vgtest::foreign.address());}
    if(negative==2){vgtest::module.put(0x40,vgtest::attacker.address());vgtest::module.put(0x4c,1.0f);}
    const auto old=volatileGrabHookDiagnostics().decisions;vgtest::pair();check(volatileGrabHookDiagnostics().decisions==old);
  }
  vgtest::attacker.put(0xd40,std::uintptr_t{0});vgtest::attacker.put(0xd80,vgtest::module.address());
  vgtest::module.put(0,f.image.address()+0x1469da8);vgtest::module.put(0x40,vgtest::attacker.address());vgtest::module.put(0x4c,0.0f);
  for(int type:{-1,5,17,18,19,20,21,22}){
    g_sequence.store(0);unsigned typedPass=0;
    for(unsigned n=0;n<128;++n){vgtest::reset();const auto old=volatileGrabHookDiagnostics().decisions;
      const bool result=vgtest::pair(true,type);typedPass+=result;
      check(volatileGrabHookDiagnostics().decisions==old+1);check(vgtest::playerWrites==unsigned(result));
      check(vgtest::originalChecks==(result?2u:0u));if(!result)check(vgtest::actorWrites==0);
    }
    check(typedPass>5&&typedPass<40);
    std::printf("PASS actual_pair_type=%d samples=128 admitted=%u single_decision=1\n",type,typedPass);
  }
  // Native denial remains denial after a passed lottery, with no state writes.
  vgtest::reset();vgtest::denyNative=true;
  { const auto old=volatileGrabHookDiagnostics();g_sequence.store(0);
    for(unsigned n=0;n<32;++n){vgtest::fakeClockMs+=9000;check(!vgtest::pair());}
    const auto d=volatileGrabHookDiagnostics();check(d.nativeDenied>old.nativeDenied);
    check(d.nativeDenied-old.nativeDenied==d.allowed-old.allowed);check(d.nativeAccepted==old.nativeAccepted); }
  check(vgtest::playerWrites==0);
  // Anti-retry cooldown for Volatile (unified 8000ms deny latch across pair + eligibility).
  // Cooldown retries must increment only cooldownBlocked, never decisions or blocked.
  {
    vgtest::reset();bool denied=false;
    for(unsigned tries=0;tries<64&&!denied;++tries){vgtest::reset();denied=!vgtest::pair();}
    check(denied);
    const auto dBeforeCd=volatileGrabHookDiagnostics();
    vgtest::originalChecks=0;vgtest::actorWrites=0;vgtest::playerWrites=0;
    vgtest::fakeClockMs+=7999;
    check(!vgtest::pair());check(vgtest::originalChecks==0&&vgtest::playerWrites==0);
    vgtest::seed();check(!eligibility(f.actor.p,vgtest::attacker.p,0));
    const auto dAfterCd=volatileGrabHookDiagnostics();
    check(dAfterCd.cooldownBlocked==dBeforeCd.cooldownBlocked+2);
    check(dAfterCd.decisions==dBeforeCd.decisions&&dAfterCd.blocked==dBeforeCd.blocked);
    vgtest::fakeClockMs+=1; // Exactly +8000ms: deny cooldown expires cleanly.
    vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker.p,0));
  }
  // Global post-grab grace period (unified 10000ms chain-grab immunity across attackers).
  {
    vgtest::reset();bool accepted=false;
    for(unsigned tries=0;tries<64&&!accepted;++tries){vgtest::reset();accepted=vgtest::pair();}
    check(accepted);
    f.state.put(0x10,std::uint8_t{0}); // Simulate player breaking free immediately.
    const auto cdBefore=volatileGrabHookDiagnostics().cooldownBlocked;
    vgtest::originalChecks=0;vgtest::playerWrites=0;
    vgtest::fakeClockMs+=9999;
    check(!vgtest::pair(true,0,vgtest::attacker2.p));
    vgtest::seed();check(!eligibility(f.actor.p,vgtest::attacker2.p,0));
    // Ordinary zombie is also blocked during post-grab grace.
    vgtest::attacker2.put(0xd80,std::uintptr_t{0});
    check(!vgtest::pair(true,0,vgtest::attacker2.p));
    vgtest::seed();check(!eligibility(f.actor.p,vgtest::attacker2.p,0));
    check(vgtest::originalChecks==0&&vgtest::playerWrites==0);
    check(volatileGrabHookDiagnostics().cooldownBlocked==cdBefore+4);
    // Player finisher (kind=7) and release (begin=false) bypass grace completely.
    const auto cdBeforeFinisher=volatileGrabHookDiagnostics().cooldownBlocked;
    vgtest::pair(true,7,vgtest::attacker2.p);
    check(volatileGrabHookDiagnostics().cooldownBlocked==cdBeforeFinisher);
    vgtest::releases=0;check(vgtest::pair(false,0,vgtest::attacker2.p));check(vgtest::releases==2);
    vgtest::attacker2.put(0xd80,vgtest::module2.address());
    vgtest::fakeClockMs+=1; // +10000ms: grace expires for distinct attacker2.
    vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker2.p,0));
  }
  // Ordinary zombie uses the exact same pipeline: eligibility never rolls on miss,
  // pair rolls unified 15% + 8000ms deny cooldown.
  {
    vgtest::attacker.put(0xd80,std::uintptr_t{0});
    vgtest::reset();
    const auto eligBefore=volatileGrabHookDiagnostics();
    vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker.p,0));
    check(volatileGrabHookDiagnostics().otherDecisions==eligBefore.otherDecisions);
    const auto before=volatileGrabHookDiagnostics();
    g_sequence.store(0);unsigned zombiePass=0;
    for(unsigned n=0;n<256;++n){
      vgtest::reset();
      const bool ok=vgtest::pair();
      zombiePass+=ok;
      // Within 8s deny latch, immediate pair() & eligibility() reuse denial without double-rolling.
      if(!ok){vgtest::originalChecks=0;check(!vgtest::pair());vgtest::seed();check(!eligibility(f.actor.p,vgtest::attacker.p,0));check(vgtest::originalChecks==0);}
    }
    const auto after=volatileGrabHookDiagnostics();
    check(zombiePass>15&&zombiePass<65);
    check(after.otherAllowed-before.otherAllowed==zombiePass);
    check(after.otherBlocked-before.otherBlocked==256-zombiePass);
    check(after.otherDecisions==after.otherAllowed+after.otherBlocked);
    check(after.otherLocalNativeAccepted-before.otherLocalNativeAccepted==zombiePass);
    // Verify unified 8000ms ordinary zombie deny cooldown expiry boundary.
    bool zombieDenied=false;
    for(unsigned tries=0;tries<64&&!zombieDenied;++tries){vgtest::reset();zombieDenied=!vgtest::pair();}
    check(zombieDenied);
    const auto cdBefore=volatileGrabHookDiagnostics();
    vgtest::fakeClockMs+=7999;vgtest::originalChecks=0;
    check(!vgtest::pair());vgtest::seed();check(!eligibility(f.actor.p,vgtest::attacker.p,0));
    const auto cdAfter=volatileGrabHookDiagnostics();
    check(vgtest::originalChecks==0&&cdAfter.cooldownBlocked==cdBefore.cooldownBlocked+2);
    check(cdAfter.otherDecisions==cdBefore.otherDecisions&&cdAfter.otherBlocked==cdBefore.otherBlocked);
    vgtest::fakeClockMs+=1; // +8000ms: ordinary zombie can pass eligibility and roll a fresh encounter again.
    vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker.p,0));
    const auto decBefore=volatileGrabHookDiagnostics().otherDecisions;
    vgtest::pair();
    check(volatileGrabHookDiagnostics().otherDecisions==decBefore+1);
    vgtest::attacker.put(0xd80,vgtest::module.address());
  }
  // Native contact range is preserved for both Volatiles (e.g., 2.5m pounce) and ordinary zombies
  // (e.g., 1.6m lunge): no artificial distance cutoff suppresses eligibility or pair admission.
  {
    for(unsigned isZombie=0;isZombie<2;++isZombie){
      vgtest::attacker.put(0xd80,isZombie?std::uintptr_t{0}:vgtest::module.address());
      vgtest::reset();
      vgtest::setPos(vgtest::attacker,isZombie?1.60f:2.50f,0.0f);
      const auto before=volatileGrabHookDiagnostics();
      vgtest::seed();check(eligibility(f.actor.p,vgtest::attacker.p,0));
      vgtest::pair();
      const auto after=volatileGrabHookDiagnostics();
      check(isZombie?(after.otherDecisions==before.otherDecisions+1):(after.decisions==before.decisions+1));
      check(after.cooldownBlocked==before.cooldownBlocked);
    }
    vgtest::attacker.put(0xd80,vgtest::module.address());
  }
  std::puts("STAGE unified anti-retry cooldown, native range preservation, and post-grab grace passed");
  // Other AI, foreign player, stale module, invalid kind: no added sample.
  for(unsigned scenario=0;scenario<5;++scenario){vgtest::reset();const auto prior=volatileGrabHookDiagnostics().decisions;
    if(scenario==0)vgtest::attacker.put(0xd80,std::uintptr_t{0});
    if(scenario==1)vgtest::handle.put(0x58,vgtest::foreign.address());
    if(scenario==2)vgtest::module.put(0x40,vgtest::foreign.address());
    if(scenario==3)vgtest::module.put(0x4c,1.0f);
    const int type=scenario==4?7:0;
    vgtest::pair(true,type);check(volatileGrabHookDiagnostics().decisions==prior);
    vgtest::attacker.put(0xd80,vgtest::module.address());vgtest::handle.put(0x58,f.actor.address());
    vgtest::module.put(0x40,vgtest::attacker.address());vgtest::module.put(0x4c,0.0f);
  }
  for(int type=7;type<=16;++type){vgtest::reset();const auto prior=volatileGrabHookDiagnostics().decisions;vgtest::pair(true,type);check(volatileGrabHookDiagnostics().decisions==prior);}
  // Active grabs and release must never charge a new decision.
  vgtest::reset();f.state.put(0x10,std::uint8_t{1});f.continuation=true;
  auto prior=volatileGrabHookDiagnostics().decisions;vgtest::pair();check(volatileGrabHookDiagnostics().decisions==prior);
  vgtest::reset();check(vgtest::pair(false));check(vgtest::releases==2);check(volatileGrabHookDiagnostics().decisions==prior);
  // Additive outfit delta preserved when undoing only the .13 base change.
  vgtest::reset();f.chance(0.4f);{ContextScope scope(f.actor.p);check(f.sample(15099494));check(!f.sample(15099495));}
  {ContextScope scope(f.actor.p);check(resetVolatileGrabHookGeneration(123));check(!f.sample(12582912));}
  vgtest::reset();setVolatileGrabHooksActive(false);prior=volatileGrabHookDiagnostics().decisions;
  check(!vgtest::pair());check(volatileGrabHookDiagnostics().decisions==prior);check(!f.sample(12582912));
  setVolatileGrabHooksActive(true);g_grabClock.store(&defaultGrabClockMs);check(stopVolatileGrabHooks());check(stopVolatileGrabHooks());
  for(unsigned i=0;i<3;++i)check(std::memcmp(before[i].data(),f.image.p+sites[i],32)==0);
  const auto d=volatileGrabHookDiagnostics();check(d.selfPinned&&d.ownedTargets==0&&d.enabledTargets==0&&d.activeDetours==0);
  check(d.decisions==d.allowed+d.blocked && d.allowed==d.nativeAccepted+d.nativeDenied);
  check(!f.sample(12582912));
  std::printf("PASS volatile_grab_native checks=%u original_pair_eligibility_gate_reader=1 actual_production_minhook=1 game_started=0\n",checks);
}
