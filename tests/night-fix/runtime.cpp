#include "../../src/runtime/game_hooks.cpp"
#include "native_code.hpp"
#include <cassert>
#include <cstdio>
#include <functional>
#include <limits>
#ifdef NDEBUG
#error Assertions must remain enabled
#endif
using namespace dying_light::runtime;
namespace {
unsigned checks=0;
void check(bool v,const char* message){if(!v)std::fprintf(stderr,"night-fix check %u: %s\n",checks+1,message);assert(v);++checks;}
struct Block {
  unsigned char* data;std::size_t size;
  explicit Block(std::size_t n):data(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE))),size(n){assert(data);}
  ~Block(){VirtualFree(data,0,MEM_RELEASE);}
  std::uintptr_t at(std::size_t offset=0)const{return reinterpret_cast<std::uintptr_t>(data)+offset;}
  template<class T>void put(std::size_t offset,T v){assert(offset+sizeof(T)<=size);std::memcpy(data+offset,&v,sizeof(v));}
  void bytes(std::size_t offset,const void* p,std::size_t n){assert(offset+n<=size);std::memcpy(data+offset,p,n);FlushInstructionCache(GetCurrentProcess(),data+offset,n);}
  void code(std::size_t offset,std::initializer_list<unsigned char> p){bytes(offset,p.begin(),p.size());}
  template<class F>void jump(std::size_t offset,F f){code(offset,{0xff,0x25,0,0,0,0});put(offset+6,reinterpret_cast<std::uintptr_t>(f));FlushInstructionCache(GetCurrentProcess(),data+offset,14);}
};
extern "C" void NightThrowCall(void*,void*,void*);
extern "C" void NightThrowReturn();
extern "C" void NightRopeRecharge(void*,void*,void*,float*);
extern "C" void NightRopeReturn();
unsigned childCalls=0;std::uintptr_t childReturn=0;void* childWallet=nullptr;void* childRecord=nullptr;int childContext=0;
std::function<void()> childMutation,skillMutation;
__declspec(noinline) bool __fastcall nativeChild(void* wallet,void* record,int context){
  childReturn=DLE_RETURN_ADDRESS();childWallet=wallet;childRecord=record;childContext=context;++childCalls;
  if(childMutation)childMutation();
  auto* count=reinterpret_cast<int*>(static_cast<unsigned char*>(record)+0x40);
  if(*count>0){--*count;return true;}return false;
}
unsigned precedingCalls=0;
__declspec(noinline) bool __fastcall precedingChild(void*,void*,int){++precedingCalls;if(childMutation)childMutation();return false;}
float __fastcall nativeSkill(void*,int){if(skillMutation)skillMutation();return 8.0f;}
int __fastcall category(void*){return 1;} // ID324 branch
int __fastcall itemType(void*){return 13;}
bool __fastcall noBonus(void*){return false;}
void* __fastcall noSpecialMode(void*){return nullptr;}
unsigned ropeUpdates=0;float rechargeResult=0;
std::function<void()> maximumMutation;
bool __fastcall noEditor(void*){if(maximumMutation)maximumMutation();return false;}
struct Fixture;
Fixture* fixture=nullptr;
void* __fastcall preset(void*);
void __fastcall ropeUpdate(void*,float);
void __fastcall ropeTransition(void*,int){}
struct Fixture {
  Block image{0x1e20000},root{0x600},context{0x100},handle{0x80},player{0x3000},foreign{0x3000};
  Block skills{0x100},localSkills{0x100},table{8},entries{896*8},entry{0x20};
  Block world{0x100},otherWorld{0x100},aggregate{0xa0},otherAggregate{0xa0};
  Block main{0x80},otherMain{0x80},rows{16},otherRows{16},record{0xc0},otherRecord{0xc0},raw{0x100};
  Block prior{0x80},priorVtable{0x60},durabilityItem{0x40},durabilityVtable{0xa00},presetData{0x400},rope{0x100};
  Block names{0x80},levels{0x80},skillName{32},ropeEntry{0x20},rechargeEntry{0x20},contextVtable{0x800};
  bool hooked=false;
  const std::uintptr_t callers[4]={0xdd1d78,0xdd2865,0xdd28fa,0xdd336c};
  static constexpr std::uintptr_t kInjectorCallerRva=0xd2c973;
  static constexpr std::uintptr_t kInjectorEntryRva=0x1000;
  static constexpr std::uintptr_t kInjectorReturnRva=0x1040;
  Fixture(){
    fixture=this;
    std::size_t n=0;const auto guards=nativeInstructionGuards(n);
    for(std::size_t i=0;i<n;++i)image.bytes(guards[i].rva,guards[i].bytes,guards[i].length);
    image.bytes(GameLayout::aggregateRemoveRva,native_aggregate,sizeof(native_aggregate));
    image.bytes(GameLayout::durabilityOwnerRva,native_durability,sizeof(native_durability));
    image.bytes(GameLayout::ropeMaximumRva,native_ropeMaximum,sizeof(native_ropeMaximum));
    image.bytes(0x159b20,native_nameLookup,sizeof(native_nameLookup));
    image.bytes(0x3fe450,native_levelPredicate,sizeof(native_levelPredicate));
    image.jump(GameLayout::mainRemoveRva,&nativeChild);
    image.jump(GameLayout::skillReaderRva,&hookSkillFloat);
    image.jump(0x429480,&preset);image.jump(0x4298a0,&preset);
    image.put(0x1927050,1.0f);image.put(0x192704c,0.0f);image.put(0x1927058,1.0f);
    for(std::size_t i=0;i<n;++i)for(auto caller:callers)if(guards[i].rva==caller)
      image.jump(caller+guards[i].length,&NightThrowReturn);
    // Win64 ABI harness for the exact 28-byte InjectionController::Consume window.
    // push rsi; sub rsp,0x60; mov rax,rcx; mov rsi,rdx; jmp r8
    image.code(kInjectorEntryRva,{0x56,0x48,0x83,0xec,0x60,0x48,0x89,0xc8,0x48,0x89,0xd6,0x41,0xff,0xe0});
    // add rsp,0x60; pop rsi; ret
    image.code(kInjectorReturnRva,{0x48,0x83,0xc4,0x60,0x5e,0xc3});
    for(std::size_t i=0;i<n;++i)if(guards[i].site==NativeGuardSite::InjectorCaller)
      image.jump(guards[i].rva+guards[i].length,reinterpret_cast<void*>(image.at(kInjectorReturnRva)));
    image.put(GameLayout::inventoryVtableRva+0x48,image.at(GameLayout::aggregateRemoveRva));
    image.put(GameLayout::mainVtableRva+0x48,image.at(GameLayout::mainRemoveRva));
    image.put(0x1701b70+0x70,image.at(0xcd2c30));
    image.put(GameLayout::proxyVtableRva+0x1c0,image.at(0x74ab60));
    image.put(0x1710000+0x1c0,image.at(0x70c220));
    image.put(GameLayout::ropeVtableRva+0x20,image.at(0x144470));
    image.put(0x137af70,reinterpret_cast<std::uintptr_t>(&noEditor));
    contextVtable.put(0x7a0,reinterpret_cast<std::uintptr_t>(&noSpecialMode));context.put(0,contextVtable.at());
    for(std::size_t i=0;i<n;++i)if(guards[i].site==NativeGuardSite::RopeRechargeCaller)
      image.jump(guards[i].rva+guards[i].length,&NightRopeReturn);
    durabilityItem.put(0x18,durabilityVtable.at());
    durabilityVtable.put(0x988,reinterpret_cast<std::uintptr_t>(&category));
    durabilityVtable.put(0x1c0,reinterpret_cast<std::uintptr_t>(&itemType));
    durabilityVtable.put(0x970,reinterpret_cast<std::uintptr_t>(&noBonus));
    presetData.put(8,1.0f);
    reset();
  }
  ~Fixture(){if(hooked){MH_DisableHook(image.data+GameLayout::aggregateRemoveRva);MH_RemoveHook(image.data+GameLayout::aggregateRemoveRva);
    MH_DisableHook(image.data+GameLayout::durabilityOwnerRva);MH_RemoveHook(image.data+GameLayout::durabilityOwnerRva);}}
  void reset(){
    childMutation={};skillMutation={};maximumMutation={};childCalls=precedingCalls=ropeUpdates=0;childReturn=0;
    g_moduleBase.store(image.at());g_state.store(HookState::Running);g_active.store(true);g_requestedActive.store(true);g_stopRequested.store(false);
    g_throwFrame={};g_durabilityFrame={};g_updateController=0;g_original[0].store(reinterpret_cast<void*>(&nativeSkill));
    g_original[4].store(reinterpret_cast<void*>(&nativeChild));
    g_original[1].store(reinterpret_cast<void*>(&ropeTransition));g_original[2].store(reinterpret_cast<void*>(&ropeUpdate));
    image.put(GameLayout::localRootRva,root.at());root.put(0x540,context.at());context.put(0xb8,handle.at());handle.put(0x50,std::uintptr_t{1});handle.put(0x58,player.at());
    image.put(NightBinding{}.globalPointerRva,world.at());world.put(0,image.at(NightBinding{}.expectedVtableRva));world.put(0x90,std::uint32_t{6});
    otherWorld.put(0,image.at(NightBinding{}.expectedVtableRva));otherWorld.put(0x90,std::uint32_t{6});
    for(auto* p:{&player,&foreign}){p->put(0,image.at(GameLayout::playerVtableRva));p->put(0x50,std::uint8_t{1});p->put(0xe58,std::uintptr_t{0});
      p->put(0x930,image.at(0x1701b70));}
    player.put(0x938,aggregate.at());foreign.put(0x938,otherAggregate.at());
    image.put(GameLayout::playerVtableRva+0x9c8,image.at(0x84840));image.code(0x84840,{0x32,0xc0,0xc3});
    image.put(0x1c122c8,skills.at());skills.put(0,image.at(0x1720000));skills.put(0xd0,table.at());
    localSkills.put(0,image.at(0x1720000));localSkills.put(0xd0,table.at());
    table.put(0,entries.at());for(unsigned id:{92,93,252,324})entries.put(id*8,entry.at());entry.put(8,8.0f);
    entries.put(92*8,ropeEntry.at());ropeEntry.put(8,3.0f);ropeEntry.put(12,3.0f);ropeEntry.put(16,0.0f);ropeEntry.put(20,0.0f);
    entries.put(93*8,rechargeEntry.at());rechargeEntry.put(8,10.0f);
    image.put(0x1d01e68,names.at(24));names.put(0,skillName.at());names.put(8,std::int32_t{16});names.put(16,std::int16_t{78});
    const char name[]="UltimateSurvivor";skillName.bytes(0,name,sizeof(name));
    skills.put(0xd8,levels.at(16));localSkills.put(0xd8,levels.at(16));levels.put(0,std::int16_t{78});levels.put(6,std::int16_t{1});
    for(auto* a:{&aggregate,&otherAggregate}){std::memset(a->data,0,a->size);a->put(0,image.at(GameLayout::inventoryVtableRva));}
    aggregate.put(0x60,main.at());otherAggregate.put(0x60,otherMain.at());
    for(auto* m:{&main,&otherMain}){m->put(0,image.at(GameLayout::mainVtableRva));m->put(0x48,std::uint32_t{1});}
    main.put(0x40,rows.at());otherMain.put(0x40,otherRows.at());rows.put(0,record.at());otherRows.put(0,otherRecord.at());
    for(auto* r:{&record,&otherRecord}){r->put(0x40,std::int32_t{5});r->put(0x58,image.at(GameLayout::proxyVtableRva));r->put(0x60,raw.at());}
    raw.put(0,image.at(0x1710000));raw.put(0x78,std::uint32_t{26<<8});
    prior.put(0,priorVtable.at());priorVtable.put(0x48,reinterpret_cast<std::uintptr_t>(&precedingChild));
    rope.put(0,image.at(GameLayout::ropeVtableRva));rope.put(8,player.at());rope.put(0x40,0.0f);rope.put(0x44,std::uint8_t{1});
  }
  void install(){
    check(MH_Initialize()==MH_OK,"MinHook init");void* trampoline=nullptr;
    check(MH_CreateHook(image.data+GameLayout::aggregateRemoveRva,reinterpret_cast<void*>(&hookAggregateRemove),&trampoline)==MH_OK,"aggregate create");
    g_original[kAggregateIndex].store(trampoline);check(MH_EnableHook(image.data+GameLayout::aggregateRemoveRva)==MH_OK,"aggregate enable");
    check(MH_CreateHook(image.data+GameLayout::durabilityOwnerRva,reinterpret_cast<void*>(&hookDurabilityOwner),&trampoline)==MH_OK,"durability create");
    g_original[kDurabilityIndex].store(trampoline);check(MH_EnableHook(image.data+GameLayout::durabilityOwnerRva)==MH_OK,"durability enable");
    image.jump(GameLayout::mainRemoveRva,&hookMainRemove);hooked=true;
  }
  // Native outer callers do not consume AL; caller two immediately overwrites RAX.
  void throwFrom(unsigned caller=0,bool other=false){
    NightThrowCall(reinterpret_cast<void*>((other?foreign:player).at(0x930)),reinterpret_cast<void*>((other?otherRecord:record).at()),reinterpret_cast<void*>(image.at(callers[caller])));
    check(g_callDepth==0&&g_inFlight.load()==0&&!g_throwFrame.occupied,"throw TLS and lifetime released");
  }
  void injectFrom(bool other=false){
    using InjectFn=void(__fastcall*)(void*,void*,void*);
    reinterpret_cast<InjectFn>(image.at(kInjectorEntryRva))(
      reinterpret_cast<void*>((other?foreign:player).at()),
      reinterpret_cast<void*>((other?otherRecord:record).at()),
      reinterpret_cast<void*>(image.at(kInjectorCallerRva)));
    check(g_callDepth==0&&g_inFlight.load()==0&&!g_throwFrame.occupied,"injector TLS and lifetime released");
  }
  int stock(bool other=false){int n=0;std::memcpy(&n,(other?otherRecord:record).data+0x40,4);return n;}
  float durability(bool other=false){
    auto function=reinterpret_cast<DurabilityOwner>(image.at(GameLayout::durabilityOwnerRva));
    const auto value=function(reinterpret_cast<void*>((other?foreign:player).at()),reinterpret_cast<void*>(durabilityItem.at()),1.0f);
    check(g_callDepth==0&&g_inFlight.load()==0&&!g_durabilityFrame.valid,"durability TLS and lifetime released");return value;
  }
};
void* __fastcall preset(void*){return fixture->presetData.data;}
void __fastcall ropeUpdate(void* controller,float){++ropeUpdates;
  NightRopeRecharge(fixture->table.data,controller,reinterpret_cast<void*>(fixture->image.at(0xd7ea5b)),&rechargeResult);}
void throwChecks(Fixture& f){
  for(unsigned i=0;i<4;++i){f.reset();check((f.throwFrom(i),true)&&f.stock()==4&&childCalls==1,"original aggregate decrements once");
    check(childReturn==f.image.at(GameLayout::aggregateChildReturnRva),"ordinary CALL puts CD6124 on actual stack");
    check(childWallet==f.main.data&&childRecord==f.record.data&&childContext==3,"wrapper and aggregate preserve arguments");}
  check(f.durability()==8.0f,"original BB93A0 consumption result before owner hook");
  f.install();
  for(unsigned i=0;i<4;++i){f.reset();check((f.throwFrom(i),true)&&f.stock()==5&&childCalls==0,"known throw outer -> actual aggregate CALL -> production child suppresses debit");}
  // Extended throwable whitelist: Flare(31), Decoy(25), Grenade/Water/Fuel(26),
  // ThrowableLiquid(27), Molotov(28), PoisonBomb(29), ThrowingStar(40), SmokeScreen(118).
  for(std::uint32_t type:{14u,25u,26u,27u,28u,29u,30u,31u,40u,41u,42u,43u,44u,45u,46u,112u,117u,118u,120u,123u}){
    f.reset();f.raw.put(0x78,type<<8);
    const unsigned caller=type==31u?0u:(type==40u?1u:3u);
    const auto beforeSkips=g_throwNight.load();
    f.throwFrom(caller);
    check(f.stock()==5&&childCalls==0&&g_throwNight.load()==beforeSkips+1,"every verified throwable type suppressed at Night");
  }
  // Grappling hook (47) and melee weapons (13) must never be suppressed on throw path.
  for(std::uint32_t excluded:{2u,3u,13u,47u,127u}){
    f.reset();f.raw.put(0x78,excluded<<8);
    f.throwFrom(3);
    check(f.stock()==4&&childCalls==1,"non-throwable / hook / melee / injector rejected on throw path");
  }
  // Night injector (Cloak, Potion_* = ItemType_Injector=3) via actual InjectionController::Consume (0xd2c973 -> 0xd2c98a, context=5).
  {
    f.reset();f.raw.put(0x78,std::uint32_t{3u<<8});
    const auto beforeInj=g_injectorNight.load();
    f.injectFrom(false);
    check(f.stock()==5&&childCalls==0&&g_injectorNight.load()==beforeInj+1,"Night ItemType_Injector suppressed via real 0xd2c98a CALL");
    // Day preserves injector debit.
    f.reset();f.raw.put(0x78,std::uint32_t{3u<<8});f.world.put(0x90,std::uint32_t{1});f.world.put(0x8c,0.5f);
    f.injectFrom(false);
    check(f.stock()==4&&childCalls==1&&childContext==5,"Day injector retains native consumption");
    // Non-injector (e.g. Medkit=2, Grenade=26) on injector caller retains native debit.
    for(std::uint32_t otherType:{2u,26u,31u}){
      f.reset();f.raw.put(0x78,otherType<<8);
      f.injectFrom(false);
      check(f.stock()==4&&childCalls==1&&childContext==5,"non-injector type on injector caller retains native debit");
    }
    // Foreign player injector retains native debit.
    f.reset();f.raw.put(0x78,std::uint32_t{3u<<8});
    f.injectFrom(true);
    check(f.stock(true)==4&&f.stock()==5&&childCalls==1,"foreign player injector cannot borrow local scope");
  }
  for(unsigned fault=0;fault<8;++fault){f.reset();
    switch(fault){case 0:f.world.put(0x90,std::uint32_t{1});break;case 1:setHooksActive(false);break;
      case 2:f.raw.put(0x78,std::uint32_t{13<<8});break;case 3:f.rows.put(0,f.otherRecord.at());break;
      case 4:f.handle.put(0x50,std::uintptr_t{0});break;case 5:f.image.put(NightBinding{}.globalPointerRva,std::uintptr_t{0});break;
      case 6:f.main.put(0,f.image.at(0x1728ac8));f.image.put(0x1728ac8+0x48,f.image.at(GameLayout::mainRemoveRva));break;
      default:f.image.put(GameLayout::inventoryVtableRva+0x48,f.image.at(GameLayout::aggregateRemoveRva+0x100));
        f.image.jump(GameLayout::aggregateRemoveRva+0x100,reinterpret_cast<void*>(f.image.at(GameLayout::aggregateRemoveRva)));break;}
    check((f.throwFrom(),true)&&f.stock()==4&&childCalls==1,"Day/disabled/type/member/player/world/loose/route rejection preserves original");
    f.image.put(GameLayout::inventoryVtableRva+0x48,f.image.at(GameLayout::aggregateRemoveRva));
  }
  f.reset();check((f.throwFrom(0,true),true)&&f.stock(true)==4&&f.stock()==5,"foreign aggregate cannot borrow local throw scope");
  f.reset();auto aggregate=reinterpret_cast<MainRemove>(f.image.at(GameLayout::aggregateRemoveRva));
  check(aggregate(f.aggregate.data,f.record.data,3)&&f.stock()==4,"same CD6124 direct caller without outer throw remains original");
  f.reset();check(aggregate(f.aggregate.data,f.record.data,7)&&f.stock()==4&&childContext==7,"other context preserved");
  f.reset();check(hookMainRemove(f.main.data,f.record.data,3)&&f.stock()==4,"direct child call cannot invent ancestry");
  f.reset();f.aggregate.put(0x40,f.prior.at());bool nesting=false;
  childMutation=[&]{if(!nesting){nesting=true;const auto before=f.stock();
    NightThrowCall(reinterpret_cast<void*>(f.player.at(0x930)),f.record.data,reinterpret_cast<void*>(f.image.at(f.callers[1])));
    check(f.stock()==before-1,"nested real outer caller retains original debit");nesting=false;}};
  check((f.throwFrom(),true)&&f.stock()==4&&childCalls==1,"outer scope resumes after recursive aggregate");
  for(unsigned mutation=0;mutation<5;++mutation){f.reset();f.aggregate.put(0x40,f.prior.at());
    childMutation=[&]{switch(mutation){case 0:f.world.put(0x90,std::uint32_t{1});break;case 1:resetHookGeneration(g_generation.load()+1);break;
      case 2:setHooksActive(false);setHooksActive(true);break;case 3:f.image.put(NightBinding{}.globalPointerRva,f.otherWorld.at());break;
      default:f.player.put(0x938,f.otherAggregate.at());break;}};
    check((f.throwFrom(),true)&&f.stock()==4&&childCalls==1,"native preceding child mutation invalidates throw scope");}
}
void durabilityChecks(Fixture& f){
  for(bool local:{false,true})for(unsigned phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u}){f.reset();f.world.put(0x90,phase);
    if(local){f.player.put(0x50,std::uint8_t{0});f.player.put(0xe58,f.localSkills.at());}
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u);
    check(f.durability()==(night?0.0f:8.0f),"actual BB93A0 owner/selector/BB945A native CALL applies only Night");
    check(f.durability(true)==8.0f,"foreign owner sharing selected global table keeps original loss");}
  f.reset();setHooksActive(false);check(f.durability()==8.0f,"disabled native durability remains original");
  for(unsigned mutation=0;mutation<6;++mutation){f.reset();skillMutation=[&]{switch(mutation){
    case 0:f.world.put(0x90,std::uint32_t{1});break;case 1:resetHookGeneration(g_generation.load()+1);break;
    case 2:f.player.put(0x50,std::uint8_t{0});break;case 3:f.handle.put(0x58,f.foreign.at());break;
    case 4:f.image.put(NightBinding{}.globalPointerRva,f.otherWorld.at());break;
    default:setHooksActive(false);setHooksActive(true);break;}};
    check(f.durability()==8.0f,"getter mutation prevents stale durability attribution");}
  f.reset();bool nested=false;skillMutation=[&]{if(!nested){nested=true;
    auto function=reinterpret_cast<DurabilityOwner>(f.image.at(GameLayout::durabilityOwnerRva));
    check(function(f.foreign.data,f.durabilityItem.data,1.0f)==8.0f,"nested foreign durability cannot borrow local scope");nested=false;}};
  check(f.durability()==0.0f,"local durability scope restored after foreign reentry");
}
void ropeChecks(Fixture& f){
  for(bool local:{false,true}){f.reset();if(local){f.player.put(0x50,std::uint8_t{0});f.player.put(0xe58,f.localSkills.at());}
    const auto before=g_ropeRecharge.load();
    hookRopeUpdate(f.rope.data,0.1f);
    float energy=0;std::memcpy(&energy,f.rope.data+0x40,4);
    check(energy==3.0f&&f.rope.data[0x44]==0,"actual native selected maximum fills empty Night rope and clears drained");
    check(ropeUpdates==1&&std::fabs(rechargeResult-3.2f)<0.0001f&&g_ropeRecharge.load()==before+1,"actual ID93 CALL calibrates selected learned Ultimate baseline");
    check(g_updateController==0&&g_callDepth==0&&g_inFlight.load()==0,"rope update frame fully released");
    f.world.put(0x90,std::uint32_t{1});f.rope.put(0x40,0.5f);f.rope.put(0x44,std::uint8_t{1});
    hookRopeUpdate(f.rope.data,0.1f);std::memcpy(&energy,f.rope.data+0x40,4);
    check(energy==0.5f&&f.rope.data[0x44]==1,"Day update never fills empty energy");
  }
  f.reset();f.rope.put(8,f.foreign.at());hookRopeUpdate(f.rope.data,0.1f);
  float energy=1;std::memcpy(&energy,f.rope.data+0x40,4);
  check(energy==0.0f&&rechargeResult==8.0f,"foreign rope with shared global table remains native");
  for(unsigned mutation=0;mutation<3;++mutation){f.reset();
    maximumMutation=[&]{switch(mutation){case 0:f.player.put(0x50,std::uint8_t{0});break;
      case 1:f.image.put(NightBinding{}.globalPointerRva,f.otherWorld.at());break;
      default:setHooksActive(false);break;}};
    hookRopeTransition(f.rope.data,2);std::memcpy(&energy,f.rope.data+0x40,4);
    check(energy==0.0f&&f.rope.data[0x44]==1,"native maximum selector/world/activation mutation prevents stale rope write");
  }
}
}
int main(){
  {Fixture f;throwChecks(f);durabilityChecks(f);ropeChecks(f);}
  check(MH_Uninitialize()==MH_OK,"MinHook shutdown");
  check(GetModuleHandleW(L"gamedll_x64_rwdi.dll")==nullptr,"game DLL never loaded");
  std::printf("PASS night-fix: %u assertions; original aggregate and BB93A0 bytes with real CALL ancestry, production TLS and MinHook; private host only.\n",checks);
}
