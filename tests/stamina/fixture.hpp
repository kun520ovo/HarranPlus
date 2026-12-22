#pragma once
// Self-owned synthetic memory and mock originals. Production source is included
// unchanged so private dispatchers, TLS, guards, and the assembly stub execute.
#include "../../src/runtime/stamina_hooks.cpp"
#include <cassert>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>
#include <vector>
#ifdef NDEBUG
#error Stamina regressions require active assertions
#endif
using namespace dying_light::runtime;

namespace stamina_test {
inline void put64(std::uintptr_t p,std::uintptr_t o,std::uintptr_t v){std::memcpy(reinterpret_cast<void*>(p+o),&v,8);}
inline void put32(std::uintptr_t p,std::uintptr_t o,std::uint32_t v){std::memcpy(reinterpret_cast<void*>(p+o),&v,4);}
inline void put8(std::uintptr_t p,std::uintptr_t o,std::uint8_t v){std::memcpy(reinterpret_cast<void*>(p+o),&v,1);}
inline void putFloat(std::uintptr_t p,std::uintptr_t o,float v){std::memcpy(reinterpret_cast<void*>(p+o),&v,4);}
inline float getFloat(std::uintptr_t p,std::uintptr_t o){float v;std::memcpy(&v,reinterpret_cast<const void*>(p+o),4);return v;}
inline std::uint32_t floatBits(float v){std::uint32_t b;std::memcpy(&b,&v,4);return b;}
inline void jump(std::uintptr_t p,void* f){std::uint8_t b[12]={0x48,0xb8};const auto addr=reinterpret_cast<std::uintptr_t>(f);std::memcpy(b+2,&addr,8);b[10]=0xff;b[11]=0xe0;std::memcpy(reinterpret_cast<void*>(p),b,12);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<const void*>(p),12);}
struct Mock {
  float cost=7.25f,maximum=100.0f,lastAmount=0.0f;
  void* lastPlayer=nullptr;void* lastProxy=nullptr;void* lastModule=nullptr;
  void* lastController=nullptr;
  std::uint8_t lastHeavy=0,lastEmpty=0;
  std::int32_t lastReason=0,lastAction=0;
  float lastInput=0.0f;std::uintptr_t lastOpaque=0;
  unsigned costCalls=0,debitCalls=0,maximumCalls=0,tickCalls=0,inputCalls=0;
  bool nonStaminaAllowed=true;
  std::uintptr_t module=0;
  std::function<void()> body,costMutation,maxMutation;
};
inline Mock mock;
inline void __fastcall originalTick(void* c){++mock.tickCalls;mock.lastController=c;if(mock.body)mock.body();}
inline void __fastcall originalInput(void* c,std::int32_t a,float v,std::uintptr_t o){++mock.inputCalls;mock.lastController=c;mock.lastAction=a;mock.lastInput=v;mock.lastOpaque=o;if(mock.body)mock.body();}
inline float __fastcall originalCost(void* p,void* x,std::uint8_t h,std::uint8_t e){++mock.costCalls;mock.lastPlayer=p;mock.lastProxy=x;mock.lastHeavy=h;mock.lastEmpty=e;if(mock.costMutation)mock.costMutation();return mock.cost;}
inline void __fastcall originalDebit(void* p,float a,std::int32_t r){++mock.debitCalls;mock.lastPlayer=p;mock.lastAmount=a;mock.lastReason=r;
  // Model the documented primitive solely for positive baseline calls; zero
  // requests leave this synthetic module unchanged, as real CF0070 does.
  if(std::isfinite(a)&&a>0.0f&&mock.module)putFloat(mock.module,0x10,getFloat(mock.module,0x10)-a);
}
inline float __fastcall originalMaximum(void* m){++mock.maximumCalls;mock.lastModule=m;if(mock.maxMutation)mock.maxMutation();return mock.maximum;}
inline bool __fastcall nonStaminaPredicate(void*){return mock.nonStaminaAllowed;}
struct Fixture {
  std::uint8_t* image=nullptr;std::uint8_t* arena=nullptr;
  std::uintptr_t base=0,root=0,context=0,handle=0,world=0,otherWorld=0,player=0,controller=0,module=0;
  std::uintptr_t item0=0,item1=0,desc0=0,desc1=0,alternate=0,foreign=0,foreignController=0,foreignModule=0;
  std::uintptr_t skillContext=0,table=0,entries=0,maxNode=0,auraNode=0;
  bool nativeGateInstalled=false;
  std::array<std::uint8_t,64> nativeGateSaved{},nativeMaximumSaved{};
  Fixture(){
    image=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,0x1c20000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
    arena=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,0x50000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));assert(image&&arena);
    base=reinterpret_cast<std::uintptr_t>(image);const auto a=reinterpret_cast<std::uintptr_t>(arena);
    root=a;context=a+0x1000;handle=a+0x2000;world=a+0x3000;otherWorld=a+0x4000;
    player=a+0x6000;controller=a+0xc000;module=a+0xd000;item0=a+0xe000;desc0=a+0xf000;item1=a+0x10000;desc1=a+0x11000;alternate=a+0x12000;
    foreign=a+0x16000;foreignController=a+0x1c000;foreignModule=a+0x1d000;
    skillContext=a+0x24000;table=a+0x25000;entries=a+0x26000;maxNode=a+0x28000;auraNode=a+0x29000;
    for(const auto& s:kTargets)std::memcpy(image+s.rva,s.bytes,s.size);
    for(const auto& s:kSupport)std::memcpy(image+s.rva,s.bytes,s.size);
    for(const auto& s:kCostSites)std::memcpy(image+s.site.rva,s.site.bytes,s.site.size);
    for(const auto& s:kDebitSites)std::memcpy(image+s.site.rva,s.site.bytes,s.site.size);
    for(const auto& s:kMaximumSites)std::memcpy(image+s.site.rva,s.site.bytes,s.site.size);
    std::size_t count=0;const auto* guards=nativeInstructionGuards(count);
    for(std::size_t i=0;i<count;++i)if(guards[i].site==NativeGuardSite::LocalPlayerAnchor||guards[i].site==NativeGuardSite::RopeOwnerGetter||guards[i].site==NativeGuardSite::RawItemType||guards[i].site==NativeGuardSite::ProxyItemType)std::memcpy(image+guards[i].rva,guards[i].bytes,guards[i].length);
    put64(base,GameLayout::playerVtableRva+0x798,base+0x9fb370);
    put64(base,kControllerVptr+0x20,base+0x144470);put64(base,kStaminaVptr+0x20,base+0x144470);
    put64(base,GameLayout::proxyVtableRva+0x1c0,base+0x74ab60);put64(base,kMeleeDescVptr+0x1c0,base+0x70c220);
    putFloat(base,0x1927050,1.0f);putFloat(base,0x1926ef4,0.75f);
    reset();
  }
  ~Fixture(){if(nativeGateInstalled)uninstallNativeGate();VirtualFree(arena,0,MEM_RELEASE);VirtualFree(image,0,MEM_RELEASE);}
  void reset(){
    mock=Mock{};mock.module=module;
    put64(base,GameLayout::localRootRva,root);put64(root,0x540,context);put64(context,0xb8,handle);put64(handle,0x50,1);put64(handle,0x58,player);put64(player,0,base+GameLayout::playerVtableRva);
    put64(base,0x1c11bd0,world);put64(world,0,base+0x149f0a0);put32(world,0x90,6);put64(otherWorld,0,base+0x149f0a0);put32(otherWorld,0x90,6);
    put64(player,0xc10,controller);put64(controller,0,base+kControllerVptr);put64(controller,8,player);put8(controller,0x10,1);put32(controller,0x110,0);put32(controller,0x328,0);put32(controller,0x648,0);
    put64(player,0x1340,module);put64(module,0,base+kStaminaVptr);put64(module,8,player);putFloat(module,0x10,50.0f);put8(module,0x20,0);
    put8(player,0x50,0);put64(skillContext,0,base+0x1720000);
    put64(player,0xe58,skillContext);put64(skillContext,0xd0,table);put64(table,0,entries);put64(entries,0xf80,maxNode);put64(entries,0x1a80,auraNode);putFloat(maxNode,8,100.0f);putFloat(auraNode,8,1.0f);put64(player,0x2a88,0);
    for(unsigned i=0;i<2;++i){const auto item=i?item1:item0,desc=i?desc1:desc0;put64(player,0x1630+i*0x20,100+i);put64(player,0x1638+i*0x20,item);put64(item,0,base+kInventoryItemVptr);put64(item,0x58,base+GameLayout::proxyVtableRva);put64(item,0x60,desc);put64(item,0x70,0);put64(desc,0,base+kMeleeDescVptr);put32(desc,0x78,(i?15u:13u)<<8);}
    put64(alternate,0,base+kMeleeDescVptr);put32(alternate,0x78,13u<<8);
    put64(foreign,0,base+GameLayout::playerVtableRva);put64(foreign,0xc10,foreignController);put64(foreign,0x1340,foreignModule);put64(foreignController,0,base+kControllerVptr);put64(foreignController,8,foreign);put8(foreignController,0x10,1);put64(foreignModule,0,base+kStaminaVptr);put64(foreignModule,8,foreign);putFloat(foreignModule,0x10,50.0f);put8(foreignModule,0x20,0);
    g_base.store(base);g_state.store(StaminaHookState::Running);g_active.store(true);g_requested.store(true);g_stopping.store(false);g_originalGuarded.store(true);g_frame=MeleeFrame{};g_rawReceipts={};
    g_original[TickIndex].store(reinterpret_cast<void*>(&originalTick));g_original[InputIndex].store(reinterpret_cast<void*>(&originalInput));g_original[CostIndex].store(reinterpret_cast<void*>(&originalCost));g_original[DebitIndex].store(reinterpret_cast<void*>(&originalDebit));g_original[MaximumIndex].store(reinterpret_cast<void*>(&originalMaximum));
    assert(resetStaminaHookGeneration(10));
  }
  void globalOnly() {
    put8(player,0x50,1);put64(base,GameLayout::playerVtableRva+0x9c8,base+0x84840);
    const std::uint8_t leaf[]={0x32,0xc0,0xc3};std::memcpy(image+0x84840,leaf,sizeof(leaf));
    put64(base,0x1c122c8,skillContext);put64(player,0xe58,0);
  }
  unsigned slot()const{std::int32_t state=0,seq=0;field(controller,0x110,state);field(controller,0x648,seq);return nativeSlot(state,seq);}
  void* proxy()const{return reinterpret_cast<void*>((slot()?item1:item0)+0x58);}
  void tick(const std::function<void()>& body,void* c=nullptr){mock.body=body;tickDetour(c?c:reinterpret_cast<void*>(controller));mock.body={};assert(g_depth==0&&g_inFlight.load()==0&&!g_frame.occupied);}
  void input(std::int32_t action,const std::function<void()>& body,float value=1.0f,std::uintptr_t opaque=0){mock.body=body;inputDetour(reinterpret_cast<void*>(controller),action,value,opaque);mock.body={};assert(g_depth==0&&g_inFlight.load()==0&&!g_frame.occupied);}
  float cost(std::uintptr_t ret=0xdc80e0,std::uint8_t heavy=0,std::uint8_t empty=0,void* p=nullptr,void* x=nullptr){return observeCost(base+ret,p?p:reinterpret_cast<void*>(player),x?x:proxy(),heavy,empty);}
  void debit(float amount,std::uintptr_t ret=0xdc80ff,std::int32_t reason=0,void* p=nullptr){observeDebit(base+ret,p?p:reinterpret_cast<void*>(player),amount,reason);}
  float maximum(std::uintptr_t ret=0xdb9bff,void* m=nullptr){return observeMaximum(base+ret,m?m:reinterpret_cast<void*>(module));}
  void installNativeGate(){
    assert(!nativeGateInstalled);const auto status=MH_Initialize();assert(status==MH_OK||status==MH_ERROR_ALREADY_INITIALIZED);
    // Exact bounded DBB370 body copied into self-owned image. Its two native
    // callees are self-owned leaf/mock functions, never the installed Game.
    const std::uint8_t code[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xa2,0xfe,0xff,0xff,0x84,0xc0,0x74,0x4e,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x50,0x20,0x48,0x8b,0x90,0x40,0x13,0x00,0x00,0x80,0x7a,0x20,0x00,0x75,0x38,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x50,0x20,0x48,0x8b,0x98,0x40,0x13,0x00,0x00,0x48,0x8b,0xcb,0xe8,0x20,0x4b,0xf3,0xff,0x0f,0x57,0xc9,0x0f,0x2f,0xc1,0x76,0x10,0x80,0x7b,0x20,0x00,0x75,0x12,0xf3,0x0f,0x10,0x43,0x10,0x0f,0x2f,0xc1,0x76,0x08,0xb0,0x01,0x48,0x83,0xc4,0x20,0x5b,0xc3,0x32,0xc0,0x48,0x83,0xc4,0x20,0x5b,0xc3};
    static_assert(sizeof(code)==104);std::memcpy(image+0xdbb370,code,sizeof(code));
    std::memcpy(nativeGateSaved.data(),image+0xdbb392,64);std::memcpy(nativeMaximumSaved.data(),image+0xcefed0,64);
    jump(base+0xdbb220,reinterpret_cast<void*>(&nonStaminaPredicate));jump(base+0xcefed0,reinterpret_cast<void*>(&DyingLightStaminaMaximumEntry));
    DyingLightStaminaGateContinue=reinterpret_cast<void*>(base+0xdbb398);DyingLightStaminaGateReject=reinterpret_cast<void*>(base+0xdbb3d0);
    void* unused=nullptr;assert(MH_CreateHook(image+0xdbb392,reinterpret_cast<void*>(&DyingLightStaminaDrainedStub),&unused)==MH_OK);assert(MH_EnableHook(image+0xdbb392)==MH_OK);nativeGateInstalled=true;
  }
  bool nativeGate(void* c=nullptr){return reinterpret_cast<bool(__fastcall*)(void*)>(image+0xdbb370)(c?c:reinterpret_cast<void*>(controller));}
  void uninstallNativeGate(){assert(nativeGateInstalled);assert(MH_DisableHook(image+0xdbb392)==MH_OK);assert(MH_RemoveHook(image+0xdbb392)==MH_OK);assert(std::memcmp(nativeGateSaved.data(),image+0xdbb392,64)==0);std::memcpy(image+0xcefed0,nativeMaximumSaved.data(),64);nativeGateInstalled=false;}
};
}
