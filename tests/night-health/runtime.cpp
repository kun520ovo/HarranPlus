// Production hooks + exact native max/regen/setter/death getter in private memory.
// The game's imports/entry/TLS and actual process are never executed.
#include "../../src/runtime/game_hooks.cpp"
#include "../../src/runtime/version_guard.hpp"
#include <cassert>
#include <cstdio>
#include <functional>
#include <limits>
#ifdef NDEBUG
#error Full-health tests require active assertions
#endif
using namespace dying_light::runtime;
namespace {
unsigned checks=0,deathCalls=0,levelCalls=0;
void check(bool ok,const char* why){if(!ok)std::fprintf(stderr,"health check %u %s\n",checks+1,why);assert(ok);++checks;}
struct Block {
  unsigned char* bytes;std::size_t size;
  Block(std::size_t n):bytes(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE))),size(n){assert(bytes);}
  ~Block(){VirtualFree(bytes,0,MEM_RELEASE);}
  std::uintptr_t at(std::size_t o=0)const{return reinterpret_cast<std::uintptr_t>(bytes)+o;}
  template<class T>void put(std::size_t o,T v){assert(o+sizeof(v)<=size);std::memcpy(bytes+o,&v,sizeof(v));}
  template<class T>T get(std::size_t o)const{T v{};assert(o+sizeof(v)<=size);std::memcpy(&v,bytes+o,sizeof(v));return v;}
  void copy(std::size_t o,const void* p,std::size_t n){assert(o+n<=size);std::memcpy(bytes+o,p,n);}
  void code(std::size_t o,std::initializer_list<unsigned char> data){copy(o,data.begin(),data.size());}
  template<class F>void jump(std::size_t o,F f){code(o,{0xff,0x25,0,0,0,0});put(o+6,reinterpret_cast<std::uintptr_t>(f));}
};
std::uint64_t syntheticClockUs = 1000000ULL;
std::uint64_t readSyntheticClockUs() noexcept { return syntheticClockUs; }
struct Fixture;Fixture* current=nullptr;
std::function<void()> maxMutation;
bool __fastcall specialMode(void*);
void* __fastcall mode(void*);
void* __fastcall noLevel(void*){++levelCalls;return nullptr;}
float __fastcall delta(void*){return 0.05f;}
void* __fastcall noItem(void*,int){return nullptr;}
void* __fastcall preset();
void __fastcall death(void*,bool,bool,bool);
struct Fixture {
  Block image{0x1e20000},root{0x600},context{0x900},handle{0x100},player{0x4000},foreign{0x4000};
  Block world{0x100},otherWorld{0x100},dying{0x100},dead{0x100},otherDying{0x100},otherDead{0x100};
  Block state{0x100},table{8},entries{896*8},nodes{896*0x20},difficulty{0x400},modeData{0xf00};
  Block special{0x80},wounded{0x80},inhibited{0x80},specialActor{0x80};
  bool btz=false;unsigned maxCalls=0;
  Fixture(const unsigned char* original){
    current=this;
    std::size_t guardCount=0;const auto guards=nativeInstructionGuards(guardCount);
    for(std::size_t n=0;n<guardCount;++n)image.copy(guards[n].rva,original+guards[n].rva,guards[n].length);
    // Original zero-write CALL windows with a private prologue/return only.
    image.code(0xba8fd0,{0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe9,0x06,0,0,0});
    image.code(0xba8ff6,{0x48,0x83,0xc4,0x20,0x5f,0xc3});
    image.code(0xbca0f0,{0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe9,0x0a,0,0,0});
    image.code(0xbca11a,{0x48,0x83,0xc4,0x20,0x5f,0xc3});
    for(auto pair:{std::pair<std::size_t,std::size_t>{0xbae690,0x218},{0xbc0bc0,0x37d},
        {0xba7170,0xb2},{0xbceb70,0x3d},{0x9fb340,9},{0xc58e40,0xe1}}){
      image.copy(pair.first,original+pair.first,pair.second);
      check(!std::memcmp(image.bytes+pair.first,original+pair.first,pair.second),"exact original native function copied");
    }
    for(auto off:{0x1927b24u,0x192731cu,0x192704cu,0x1926f38u,0x1927050u,0x1927058u})image.copy(off,original+off,4);
    image.put(GameLayout::localRootRva,root.at());root.put(0x540,context.at());context.put(0xb8,handle.at());
    image.put(NightBinding{}.globalPointerRva,world.at());world.put(0,image.at(NightBinding{}.expectedVtableRva));
    otherWorld.put(0,image.at(NightBinding{}.expectedVtableRva));otherWorld.put(0x90,std::uint32_t{6});
    image.put(GameLayout::playerVtableRva+0x148,image.at(0xba7170));
    image.put(GameLayout::playerVtableRva+0x638,image.at(0x9fb340));
    image.put(GameLayout::playerVtableRva+0x128,image.at(0xbceb70));
    image.put(GameLayout::playerVtableRva+0x878,reinterpret_cast<std::uintptr_t>(&specialMode));
    image.put(GameLayout::playerVtableRva+0x9c8,image.at(0x84840));
    image.put(GameLayout::playerVtableRva+0x798,reinterpret_cast<std::uintptr_t>(&noItem));
    image.put(GameLayout::healthVariableVtableRva+0x18,image.at(0x84830));image.code(0x84830,{0x32,0xc0,0xc3});
    image.put(GameLayout::healthVariableVtableRva+0x20,image.at(0xbae690));
    image.put(0x137b220,reinterpret_cast<std::uintptr_t>(&noLevel));
    image.put(0x137ac70,reinterpret_cast<std::uintptr_t>(&delta));
    image.jump(0x429480,&preset);image.jump(0xba3fd0,&death);
    context.put(0,image.at(0x1800000));image.put(0x1800000+0x7a0,reinterpret_cast<std::uintptr_t>(&mode));
    state.put(0,image.at(0x1720000));state.put(0xd0,table.at());table.put(0,entries.at());image.put(0x1c122c8,state.at());
    for(unsigned id=0;id<896;++id)entries.put(id*8,nodes.at(id*0x20));
    setSkill(711,0);setSkill(712,-2);setSkill(713,-1);setSkill(714,-1);setSkill(715,5.0f);setSkill(716,1);difficulty.put(0xc,1.0f);
    for(auto* actor:{&player,&foreign}){
      actor->put(0,image.at(GameLayout::playerVtableRva));actor->put(0x50,std::uint8_t{1});
      actor->put(0x8f8,image.at(GameLayout::healthVariableVtableRva));actor->put(0x1390,special.at());
      actor->put(0xbf8,wounded.at());actor->put(0xbb8,inhibited.at());actor->put(0xcb8,specialActor.at());
    }
    player.put(0xba8,dying.at());player.put(0xbc8,dead.at());foreign.put(0xba8,otherDying.at());foreign.put(0xbc8,otherDead.at());
    check(MH_Initialize()==MH_OK,"MinHook initialized");void* trampoline=nullptr;
    check(MH_CreateHook(image.bytes+0xc58e40,reinterpret_cast<void*>(&hookSkillFloat),&trampoline)==MH_OK,"existing skill bridge relocates");
    g_original[0].store(trampoline);check(MH_EnableHook(image.bytes+0xc58e40)==MH_OK,"existing skill bridge enabled alongside health");
    check(MH_CreateHook(image.bytes+0xbae690,reinterpret_cast<void*>(&hookHealthSet),&trampoline)==MH_OK,"real setter prologue relocates");
    g_original[kHealthSetIndex].store(trampoline);check(MH_EnableHook(image.bytes+0xbae690)==MH_OK,"setter enabled");
    check(MH_CreateHook(image.bytes+0xbc0bc0,reinterpret_cast<void*>(&hookHealthUpdate),&trampoline)==MH_OK,"real update prologue relocates");
    g_original[kHealthUpdateIndex].store(trampoline);check(MH_EnableHook(image.bytes+0xbc0bc0)==MH_OK,"update enabled");
    reset();FlushInstructionCache(GetCurrentProcess(),image.bytes,image.size);
  }
  ~Fixture(){MH_DisableHook(image.bytes+0xbae690);MH_DisableHook(image.bytes+0xbc0bc0);MH_DisableHook(image.bytes+0xc58e40);MH_RemoveHook(image.bytes+0xbae690);MH_RemoveHook(image.bytes+0xbc0bc0);MH_RemoveHook(image.bytes+0xc58e40);check(MH_Uninitialize()==MH_OK,"hooks removed");}
  void setSkill(unsigned id,float value){nodes.put(id*0x20+8,value);}
  void reset(){
    g_moduleBase.store(image.at());g_state.store(HookState::Running);g_active.store(true);g_requestedActive.store(true);g_stopRequested.store(false);
    g_dayRegenClock.store(&readSyntheticClockUs,std::memory_order_release);syntheticClockUs=1000000ULL;resetDayRegenState();g_dayRegenSuppressCap=false;
    g_healthBusy=false;g_callDepth=0;g_inFlight.store(0);deathCalls=levelCalls=maxCalls=0;maxMutation={};btz=false;
    handle.put(0x50,std::uintptr_t{1});handle.put(0x58,player.at());image.put(NightBinding{}.globalPointerRva,world.at());world.put(0x90,std::uint32_t{6});
    for(auto* actor:{&player,&foreign}){actor->put(0x50,std::uint8_t{1});actor->put(0xe58,std::uintptr_t{0});actor->put(0x125c,100.0f);actor->put(0x286c,0.0f);actor->put(0x2f30,std::uintptr_t{0});actor->put(0x2f38,std::uintptr_t{0});}
    image.code(0x84840,{0x32,0xc0,0xc3});
    for(auto* block:{&dying,&dead,&otherDying,&otherDead}){block->put(0x10,std::uint8_t{0});block->put(0xd0,std::uint8_t{0});}
    player.put(0xb68,1.0f);foreign.put(0xb68,1.0f);setSkill(702,200);setSkill(703,300);setSkill(704,400);setSkill(705,500);
    modeData.put(0xe20,std::uint32_t{2});
  }
  float hp(bool other=false){return (other?foreign:player).get<float>(0x125c);}
  void set(float value,bool die=true,bool other=false){reinterpret_cast<HealthSet>(image.at(0xbae690))(reinterpret_cast<void*>((other?foreign:player).at(0x8f8)),value,die);}
  void tick(bool other=false){reinterpret_cast<HealthUpdate>(image.at(0xbc0bc0))((other?foreign:player).bytes);}
};
bool __fastcall specialMode(void*){++current->maxCalls;if(maxMutation)maxMutation();return current->btz;}
void* __fastcall mode(void*){return current->modeData.bytes;}
void* __fastcall preset(){return current->difficulty.bytes;}
void __fastcall death(void* actor,bool,bool,bool){++deathCalls;const auto p=reinterpret_cast<std::uintptr_t>(actor);check(p==current->player.at()||p==current->foreign.at(),"death owner");(p==current->player.at()?current->dying:current->otherDying).put(0x10,std::uint8_t{1});}
}
int wmain(int argc,wchar_t** argv){
  check(argc==2,"game file argument");SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  const auto game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);check(game&&validateGameIdentity(game),"original file identity");
  {
    Fixture f(reinterpret_cast<const unsigned char*>(game));FreeLibrary(game);
    check(!GetModuleHandleW(L"gamedll_x64_rwdi.dll"),"original module unloaded; copied code/private data only");
    for(unsigned phase=0;phase<=8;++phase)for(bool local:{false,true})for(bool trigger:{false,true}){
      f.reset();f.world.put(0x90,phase);
      if(local){f.player.put(0xe58,f.state.at());f.image.code(0x84840,{0xb0,0x01,0xc3});}
      f.set(-100.0f,trigger);const bool night=(phase==0)||(phase>=2&&phase<=7);
      if(f.hp()!=(night?200.0f:0.0f)){
        HealthFrame debug;std::fprintf(stderr,"phase=%u local=%d trigger=%d hp=%g maxCalls=%u rejects=%llu living=%d maxGuard=%d currentGuard=%d deadGuard=%d\n",phase,local,trigger,f.hp(),f.maxCalls,
          static_cast<unsigned long long>(g_healthRejects.load()),livingLocalHealth(f.image.at(),f.player.at(),debug),
          matchesNativeGuard(f.image.at(),NativeGuardSite::HealthMaximum),matchesNativeGuard(f.image.at(),NativeGuardSite::HealthCurrent),matchesNativeGuard(f.image.at(),NativeGuardSite::HealthDead));
      }
      check(f.hp()==(night?200.0f:0.0f),"native lethal setter writes full only on extended night 20:00-07:00");
      check(deathCalls==(!night&&trigger?1u:0u),"native death branch sees actual final stored HP");
      check(!g_healthBusy&&!g_callDepth&&!g_inFlight.load(),"no retained TLS/call scope");
    }
    for(unsigned phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u}){
      f.reset();f.world.put(0x90,phase);f.tick();
      const bool night=(phase==0)||(phase>=2&&phase<=7);
      // 白天首次受伤进入 2.0s 非重置等待窗口（首帧不回血）；Unknown 不施加门控走原 20%/s（+2.0）；夜间锁满血 200。
      const float expectedHp = night ? 200.0f : (phase == 1 ? 100.0f : 102.0f);
      check(f.hp()==expectedHp,"exact original regeneration runs; day 2s non-resetting delay and night refill");
    }
    // 验证白天 2.0s 不重置延迟 + 20%/秒持续回血（含连续受击、暂停跳变、回满重置）。
    {
      f.reset();f.world.put(0x90,std::uint32_t{1});f.world.put(0x8c,12.0f/24.0f);
      f.player.put(0x125c,200.0f);f.tick();check(f.hp()==200.0f,"full day HP stays in Full state");
      // 首次掉血 200->150，进入 2.0s 等待，不回血。
      f.player.put(0x125c,150.0f);f.player.put(0xb68,0.0f);f.tick();check(f.hp()==150.0f,"first hit enters 2.0s wait without healing");
      // 0.8s 再次掉血 150->110，不重置等待且不回血。
      for(int i=0;i<16;++i){syntheticClockUs+=50000ULL;if(i==15){f.player.put(0x125c,110.0f);f.player.put(0xb68,0.0f);}f.tick();}
      check(f.hp()==110.0f,"repeated hit at 0.8s does not heal or reset wait");
      // 模拟 Esc 暂停 5.0 秒（单步 >250ms），暂停时间不得计入 2.0s 等待。
      syntheticClockUs+=5000000ULL;f.tick();check(f.hp()==110.0f,"pause gap (>250ms) does not expire 2.0s delay");
      // 再推进 1.15s（累计 1.95s）并再次受击 110->80，仍处于等待态。
      for(int i=0;i<23;++i){syntheticClockUs+=50000ULL;if(i==22){f.player.put(0x125c,80.0f);f.player.put(0xb68,0.0f);}f.tick();}
      check(f.hp()==80.0f,"1.95s after first hit still waits even after multiple hits");
      // 再推进 0.05s（累计满 2.00s），立即按 20%/s（200*0.20*0.05 = +2.0）开始回血！
      syntheticClockUs+=50000ULL;f.tick();check(std::abs(f.hp()-82.0f)<0.001f,"at 2.00s transitions to Regenerating (+2.0 HP/tick)");
      // 回血期间连续每帧挨打（-0.5 HP 且重置引擎 timeSinceDamage=0），不中断也不重置 2.0s 延迟！
      for(int i=0;i<20;++i){
        syntheticClockUs+=50000ULL;
        f.player.put(0x125c,f.hp()-0.5f);f.player.put(0xb68,0.0f);
        f.tick();
      }
      check(std::abs(f.hp()-(82.0f+30.0f))<0.01f,"continuous hits during regen never reset or interrupt (40 heal - 10 dmg = +30)");
      // 一路回满到 200.0 后自动回到 Full 态。
      for(int i=0;i<60;++i){syntheticClockUs+=50000ULL;f.tick();}
      check(f.hp()==200.0f,"regenerates cleanly to 100% effective max HP");
      // 回满后再次受伤，应重新计 2.0s 延迟。
      syntheticClockUs+=50000ULL;f.player.put(0x125c,160.0f);f.player.put(0xb68,0.0f);f.tick();
      check(f.hp()==160.0f,"new damage after reaching 100% starts a fresh 2.0s wait");
      for(int i=0;i<39;++i){syntheticClockUs+=50000ULL;f.tick();}
      check(f.hp()==160.0f,"fresh wait holds through 1.95s");
      syntheticClockUs+=50000ULL;f.tick();
      check(std::abs(f.hp()-162.0f)<0.001f,"fresh wait begins healing at 2.00s");
    }
    f.reset();f.tick();f.set(20);check(f.hp()==200,"damage cannot briefly reduce HP at setter");
    for(unsigned n=0;n<16;++n){f.set(n%2?-500.0f:199.0f,true);check(f.hp()==200&&deathCalls==0,"repeated nonlethal/lethal writes preserve full HP without death callbacks");}
    f.world.put(0x90,std::uint32_t{1});f.world.put(0x8c,6.75f/24.0f);f.set(20);check(f.hp()==200,"06:45 stays inside extended 20:00-07:00 night lock");
    f.world.put(0x8c,7.0f/24.0f);f.set(20);check(f.hp()==20,"07:00 day stops locking immediately");
    f.world.put(0x8c,0.0f);
    f.reset();f.tick();f.setSkill(702,350);f.player.put(0x286c,25.0f);f.tick();check(f.hp()==375,"maximum increase and bonus use effective native max");
    f.setSkill(702,80);f.player.put(0x286c,0.0f);f.tick();check(f.hp()==80,"maximum decrease clamps without stale max");
    for(unsigned type:{2u,3u,4u}){f.reset();f.btz=true;f.modeData.put(0xe20,type);f.tick();check(f.hp()==(type+1)*100.0f,"native special-mode maximum selected");}
    f.reset();f.set(-100,true,true);check(f.hp(true)==0&&f.hp()==100&&deathCalls==1,"foreign player unaffected even with shared skill state");
    f.reset();f.player.put(0x125c,0.0f);f.dying.put(0x10,std::uint8_t{1});f.tick();check(f.hp()==0,"native dead actor not resurrected");
    f.reset();f.player.put(0x125c,0.0f);const auto syncBefore=g_healthSynchronizations.load();f.tick();
    check(std::abs(f.hp()-2.0f)<0.0001f&&g_healthSynchronizations.load()==syncBefore,"zero HP without native death state keeps only native regeneration, no same-frame full refill");
    f.reset();f.dying.put(0x10,std::uint8_t{1});f.set(25);check(f.hp()==25,"already dying actor forwards original");
    f.reset();f.dead.put(0x10,std::uint8_t{1});f.dead.put(0xd0,std::uint8_t{1});f.set(25);check(f.hp()==25,"native completed death state forwards original");
    f.reset();f.player.put(0x2f30,std::uintptr_t{1});f.player.put(0x2f38,std::uintptr_t{1});f.set(25);check(f.hp()==25,"native dead observer pair forwards original");
    f.reset();setHooksActive(false);f.set(25);check(f.hp()==25,"disabled forwards original");
    for(unsigned mutation=0;mutation<5;++mutation){
      f.reset();bool once=false;maxMutation=[&]{if(once)return;once=true;switch(mutation){
        case 0:f.world.put(0x90,std::uint32_t{1});break;
        case 1:resetHookGeneration(g_generation.load()+1);break;
        case 2:f.player.put(0x286c,25.0f);break;
        case 3:f.image.put(NightBinding{}.globalPointerRva,f.otherWorld.at());break;
        default:f.setSkill(702,250);break;}};
      f.set(25);check(f.hp()==25,"world/generation/max mutation inside native getter cannot apply stale lock");
    }
    f.reset();f.setSkill(702,std::numeric_limits<float>::infinity());HealthFrame frame;check(!fullHealthFrame(f.image.at(),f.player.at(),frame),"nonfinite maximum rejected before native call");
    for(float invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){
      f.reset();const auto count=g_healthLockedWrites.load();f.set(invalid,false);check(g_healthLockedWrites.load()==count,"invalid caller float forwarded without lock attribution");
    }
    f.reset();bool once=false;maxMutation=[&]{if(!once){once=true;f.set(25,false,true);}};f.set(-10,true);
    check(f.hp()==200&&f.hp(true)==25&&!g_healthBusy,"native getter reentry cannot lend local health scope to foreign actor");
    f.reset();once=false;maxMutation=[&]{if(!once){once=true;f.world.put(0x90,std::uint32_t{5});}};f.set(25);
    check(f.hp()==25,"night6-to5 transition also rejects the old raw-phase snapshot");
    // A separate explicit death/state command is outside HP locking. This
    // counterexample prevents claiming protection from all scripted death paths.
    for(auto forced:{0xba8fd0u,0xbca0f0u}){
      f.reset();reinterpret_cast<void(__fastcall*)(void*)>(f.image.at(forced))(f.player.bytes);
      check(f.hp()==0,"exact forced-state CALL keeps native zero request");
      death(f.player.bytes,false,false,false);f.tick();
      check(f.hp()==0&&deathCalls==1&&f.dying.get<std::uint8_t>(0x10)==1,"independent forced death remains original and is never undone");
    }
    f.reset();f.player.put(0xe58,f.state.at());f.player.put(0x50,std::uint8_t{0});f.set(25);check(f.hp()==25,"inactive/native remote flag remains original");
    check(!g_healthBusy&&!g_callDepth&&!g_inFlight.load(),"all paths release state");
  }
  std::printf("PASS night full-health: %u assertions; original setter/death ordering, max/regen code, MinHook in private host only.\n",checks);
  return 0;
}
