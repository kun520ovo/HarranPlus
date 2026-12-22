// 合成内存/原ABI工装：不载入或调用游戏代码，不访问游戏进程或存档。
#include "../../src/runtime/inventory_hooks.cpp"
#include <cassert>
#include <cstdio>
#include <vector>
#ifdef NDEBUG
#error Assertions must remain active
#endif
using namespace dying_light::runtime;
static unsigned checks = 0;
static void check(bool value) { ++checks; assert(value); }
struct Block {
  unsigned char* data;
  std::size_t length;
  explicit Block(std::size_t size) : data(static_cast<unsigned char*>(VirtualAlloc(nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))),length(size) { check(data!=nullptr); }
  ~Block() { VirtualFree(data,0,MEM_RELEASE); }
  std::uintptr_t at() const { return reinterpret_cast<std::uintptr_t>(data); }
  template<class T> void put(std::size_t offset,T value) { check(offset+sizeof(T)<=length); std::memcpy(data+offset,&value,sizeof(value)); }
  template<class T> T get(std::size_t offset) const { T value{}; check(offset+sizeof(T)<=length); std::memcpy(&value,data+offset,sizeof(value)); return value; }
  void code(std::size_t offset,const void* value,std::size_t size) {
    check(offset+size<=length); DWORD old=0;
    check(VirtualProtect(data+offset,size,PAGE_EXECUTE_READWRITE,&old)!=0);
    std::memcpy(data+offset,value,size); FlushInstructionCache(GetCurrentProcess(),data+offset,size);
  }
  template<class Function> void jump(std::size_t offset,Function function) {
    unsigned char bytes[12]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    const auto address=reinterpret_cast<std::uintptr_t>(function); std::memcpy(bytes+2,&address,8);
    code(offset,bytes,sizeof(bytes));
  }
};
struct Fixture;
static Fixture* fixture=nullptr;
static unsigned actions=0,states=0,animations=0,complexActions=0,visuals=0;
static float lastSpeed=0,lastBlend=0,lastStart=0;
static int lastLoop=0,lastLayer=0,lastAnimation=0;
static bool useVisualForContainer=false;
static std::uint8_t nextVisualSilent=0;
static std::uint64_t __fastcall mockAction(void*,std::int32_t,const void*);
static std::uint64_t __fastcall mockComplexAction(void*,std::int32_t,const void*);
static void __fastcall mockState(void*,std::uint8_t);
static void __fastcall mockVisual(void*,std::int32_t,std::int32_t,std::uint8_t,std::uint8_t);
static std::int32_t __fastcall mockAnimation(void*,std::int32_t,const std::uint32_t*,std::int32_t,float,float,float);
static void* __fastcall mockGetBind(void*);
struct Fixture {
  Block image{0x1e20000}, engine{0xa20000}, root{0x600}, context{0x100}, handle{0x80};
  Block player{0x3000}, world{0x100}, itemA{0x200}, container{0x600}, complex{0x600}, useContext{40};
  Block model{0x20},modelVtable{0x800},bind{0x200};
  using Wrapper=std::int32_t(__fastcall*)(void*,std::int32_t,const std::uint32_t*,std::int32_t,float,float,float);
  Wrapper wrapper=nullptr, visualWrapper=nullptr;
  Fixture() {
    fixture=this;
    std::size_t count=0; const auto guards=nativeInstructionGuards(count);
    for(std::size_t i=0;i<count;++i) { check(guards[i].rva+guards[i].length<=image.length); std::memcpy(image.data+guards[i].rva,guards[i].bytes,guards[i].length); }
    image.put(GameLayout::localRootRva,root.at()); root.put(0x540,context.at()); context.put(0xb8,handle.at());
    handle.put(0x50,std::uintptr_t{1}); handle.put(0x58,player.at());
    player.put(0,image.at()+GameLayout::playerVtableRva);
    image.put(NightBinding{}.globalPointerRva,world.at()); world.put(0,image.at()+NightBinding{}.expectedVtableRva); world.put(0x90,std::uint32_t{1});
    engine.jump(0x1493f0,&mockGetBind);
    container.put(0,image.at()+0x165e268); container.put(0x18,image.at()+0x165e8b0); container.put(0x28,image.at()+0x165eb50);
    container.put(8,model.at()); model.put(0,modelVtable.at()); modelVtable.put(0x738,engine.at()+0x1000);
    container.put(0x338,std::int32_t{2}); container.put(0x4f0,std::int32_t{-1}); container.put(0x528,std::uintptr_t{0});
    container.put(0x4c4,std::uint32_t{123}); container.put(0x530,4.75f);
    complex.put(0,image.at()+kComplexVptrRva); complex.put(0x18,image.at()+kComplexControlVptr); complex.put(0x28,image.at()+kComplexIgsVptr);
    complex.put(8,model.at()); complex.put(0x338,std::int32_t{2});
    useContext.put(0,player.at()); useContext.put(8,std::uint32_t{0}); useContext.put(0x14,std::uint8_t{0});
    bind.put(0,engine.at()+0x826440); engine.put(0x826440+0xd8,reinterpret_cast<std::uintptr_t>(&hookAnimPlay));
    // 合成Win64调用者，仅重用已核验的call编码与返回RVA；没有游戏函数体。
    const unsigned char stub[]={
      0x48,0x83,0xec,0x48,
      0xf3,0x0f,0x10,0x44,0x24,0x70,0xf3,0x0f,0x11,0x44,0x24,0x20,
      0xf3,0x0f,0x10,0x44,0x24,0x78,0xf3,0x0f,0x11,0x44,0x24,0x28,
      0xf3,0x0f,0x10,0x84,0x24,0x80,0x00,0x00,0x00,0xf3,0x0f,0x11,0x44,0x24,0x30,
      0x4c,0x8b,0x11,0x90,0x90,0x90,0x90,0x90,0x90,
      0x41,0xff,0x92,0xd8,0x00,0x00,0x00,0x48,0x83,0xc4,0x48,0xc3
    };
    static_assert(sizeof(stub)==64,"synthetic caller has fixed ABI layout");
    image.code(0xa78ee0,stub,sizeof(stub)); wrapper=reinterpret_cast<Wrapper>(image.at()+0xa78ee0);
    image.code(kVisualPlayCallRva-0x34,stub,sizeof(stub)); visualWrapper=reinterpret_cast<Wrapper>(image.at()+kVisualPlayCallRva-0x34);
    g_base.store(image.at()); g_engine.store(engine.at()); g_state.store(InventoryHookState::Running);
    g_requested.store(true); g_active.store(true); g_stop.store(false);
    g_openBound.store(true);
    g_original[0].store(reinterpret_cast<void*>(&mockAction));
    g_original[1].store(reinterpret_cast<void*>(&mockState)); g_original[2].store(reinterpret_cast<void*>(&mockAnimation));
    g_original[3].store(reinterpret_cast<void*>(&mockComplexAction)); g_original[4].store(reinterpret_cast<void*>(&mockVisual));
  }
  void closed() { container.put(0x338,std::int32_t{2}); }
  void closedComplex(std::int32_t state=2) { complex.put(0x338,state); }
};
static void* __fastcall mockGetBind(void* object) {
  check(object==reinterpret_cast<void*>(fixture->container.at()) || object==reinterpret_cast<void*>(fixture->complex.at()));
  return reinterpret_cast<void*>(fixture->bind.at());
}
static std::int32_t __fastcall mockAnimation(void* bind,std::int32_t layer,const std::uint32_t* animation,
                                           std::int32_t loop,float blend,float speed,float start) {
  check(bind==reinterpret_cast<void*>(fixture->bind.at())); ++animations;
  lastLayer=layer; lastLoop=loop; lastBlend=blend; lastSpeed=speed; lastStart=start; lastAnimation=*animation;
  return 49;
}
static void __fastcall mockState(void* object,std::uint8_t silent) {
  check(object==reinterpret_cast<void*>(fixture->container.at())); check(silent==0); ++states;
  const std::uint32_t anim=123;
  check(fixture->wrapper(reinterpret_cast<void*>(fixture->bind.at()),-1,&anim,1,-1.0f,1.0f,0.0f)==49);
}
static void __fastcall mockVisual(void* object,std::int32_t visualState,std::int32_t subState,std::uint8_t silent,std::uint8_t force) {
  check(object==reinterpret_cast<void*>(fixture->container.at()) || object==reinterpret_cast<void*>(fixture->complex.at()));
  (void)visualState; (void)subState; (void)force; ++visuals;
  const std::uint32_t anim=456;
  check(fixture->visualWrapper(reinterpret_cast<void*>(fixture->bind.at()),-1,&anim,1,-1.0f,1.0f,0.0f)==49);
  (void)silent;
}
static std::uint64_t __fastcall mockAction(void* object,std::int32_t action,const void* context) {
  check(object==reinterpret_cast<void*>(fixture->container.at())); check(context!=nullptr); ++actions;
  fixture->container.put(0x338,std::int32_t{1});
  if(useVisualForContainer) hookContainerVisual(object,1,0,nextVisualSilent,0);
  else hookContainerState(object,0);
  (void)action; return 0x123456789abcdef1ULL;
}
static std::uint64_t __fastcall mockComplexAction(void* object,std::int32_t action,const void* context) {
  check(object==reinterpret_cast<void*>(fixture->complex.at())); check(context!=nullptr); ++complexActions;
  if(action==6 && fixture->complex.get<std::int32_t>(0x338)==2) fixture->complex.put(0x338,std::int32_t{1});
  hookContainerVisual(object,1,0,nextVisualSilent,0);
  return 1u;
}
static void openTests(Fixture& f) {
  auto open=[&](int action=6) { f.closed(); const auto result=hookContainerAction(reinterpret_cast<void*>(f.container.at()),action,reinterpret_cast<void*>(f.useContext.at())); check(result==0x123456789abcdef1ULL); check(f.container.get<float>(0x530)==4.75f); };
  open(); check(lastSpeed==3.0f); check(lastBlend==-1.0f && lastStart==0.0f && lastLoop==1 && lastLayer==-1 && lastAnimation==123);
  open(); check(lastSpeed==3.0f); // 新一次原baseline1，不对上次3再乘。
  f.useContext.put(8,std::uint32_t{1}); open(); check(lastSpeed==1.0f); f.useContext.put(8,std::uint32_t{0});
  f.useContext.put(0x14,std::uint8_t{4}); open(); check(lastSpeed==1.0f); f.useContext.put(0x14,std::uint8_t{0});
  f.useContext.put(0,f.itemA.at()); open(); check(lastSpeed==1.0f); f.useContext.put(0,f.player.at());
  f.container.put(0x528,f.itemA.at()); open(); check(lastSpeed==1.0f); f.container.put(0x528,std::uintptr_t{0});
  f.container.put(0x4f0,std::int32_t{567}); open(); check(lastSpeed==1.0f); f.container.put(0x4f0,std::int32_t{-1});
  f.container.put(0,f.image.at()+0x165e270); open(); check(lastSpeed==1.0f); f.container.put(0,f.image.at()+0x165e268);
  f.world.put(0x90,std::uint32_t{8}); open(); check(lastSpeed==1.0f); f.world.put(0x90,std::uint32_t{1});
  open(1); check(lastSpeed==1.0f);
  f.closed(); hookContainerState(reinterpret_cast<void*>(f.container.at()),0); check(lastSpeed==1.0f); // 非Action6开盖，包括脚本/剧情直接状态调用。
  const std::uint32_t anim=123; check(hookAnimPlay(reinterpret_cast<void*>(f.bind.at()),-1,&anim,1,-1,1,0)==49); check(lastSpeed==1.0f); // 非指定caller。
  check(g_actionLease.container==0 && g_animationLease.container==0 && g_visualLease.container==0);
  // ComplexContainer, ComplexContainerArea, and visual-state Container 3x opening animation tests.
  auto openComplex=[&](int action=6, std::int32_t initialState=2) {
    f.closedComplex(initialState);
    check(hookComplexAction(reinterpret_cast<void*>(f.complex.at()),action,reinterpret_cast<void*>(f.useContext.at()))==1u);
  };
  openComplex(); check(lastSpeed==3.0f && lastAnimation==456);
  // ComplexContainerArea uses the same Submit/SetState/updateVisual chain.
  f.complex.put(0,f.image.at()+kComplexAreaVptrRva);
  f.complex.put(0x18,f.image.at()+kComplexAreaControlVptr);
  f.complex.put(0x28,f.image.at()+kComplexAreaIgsVptr);
  openComplex(); check(lastSpeed==3.0f && lastAnimation==456);
  f.complex.put(0,f.image.at()+kComplexVptrRva);
  f.complex.put(0x18,f.image.at()+kComplexControlVptr);
  f.complex.put(0x28,f.image.at()+kComplexIgsVptr);
  // Visual-state Container also gets 3x when updateVisual drives its opening animation.
  useVisualForContainer=true; open(); check(lastSpeed==3.0f && lastAnimation==456); useVisualForContainer=false;
  // Silent visual updates, locked containers, wrong actions, non-local actors, and direct visual calls stay 1x.
  nextVisualSilent=1; openComplex(); check(lastSpeed==1.0f); nextVisualSilent=0;
  openComplex(6, 10); check(lastSpeed==1.0f);
  openComplex(60, 10); check(lastSpeed==1.0f);
  f.useContext.put(0,f.itemA.at()); openComplex(); check(lastSpeed==1.0f); f.useContext.put(0,f.player.at());
  f.closedComplex(1); hookContainerVisual(reinterpret_cast<void*>(f.complex.at()),1,0,0,0); check(lastSpeed==1.0f);
  check(g_actionLease.container==0 && g_animationLease.container==0 && g_visualLease.container==0);
}
int main() {
  check(inventory_detail::ordinaryOpeningRate(1,true)==3); check(inventory_detail::ordinaryOpeningRate(1,false)==1);
  const auto nan=std::numeric_limits<float>::quiet_NaN(); check(std::isnan(inventory_detail::ordinaryOpeningRate(nan,true)));
  check(inventory_detail::ordinaryOpeningRate(std::numeric_limits<float>::max(),true)==std::numeric_limits<float>::max());
  Fixture f; openTests(f); check(actions==11); check(states==11); check(complexActions==6); check(visuals==8); check(animations==20);
  check(g_animationOverrides.load()==5);
  const auto d=inventoryHookDiagnostics();
  check(d.openingAnimationBound && d.openingAnimationActive && d.active);
  setInventoryHooksActive(false);
  f.closed(); hookContainerAction(reinterpret_cast<void*>(f.container.at()),6,reinterpret_cast<void*>(f.useContext.at()));
  check(lastSpeed==1.0f && !inventoryHookDiagnostics().active && !inventoryHookDiagnostics().openingAnimationActive);
  setInventoryHooksActive(true);
  f.closed(); hookContainerAction(reinterpret_cast<void*>(f.container.at()),6,reinterpret_cast<void*>(f.useContext.at()));
  check(lastSpeed==3.0f && inventoryHookDiagnostics().openingAnimationActive);
  g_openBound.store(false);
  const auto actionBefore=actions, stateBefore=states, animationBefore=animations;
  f.closed(); hookContainerAction(reinterpret_cast<void*>(f.container.at()),6,reinterpret_cast<void*>(f.useContext.at()));
  check(lastSpeed==1.0f && actions==actionBefore+1 && states==stateBefore+1 && animations==animationBefore+1);
  check(!inventoryHookDiagnostics().active && !inventoryHookDiagnostics().openingAnimationActive);
  check(stopInventoryHooks()); check(!inventoryHookDiagnostics().active);
  std::printf("Inventory synthetic local-animation tests passed (8-slot UI hook removed): %u active checks; no game code/process/save used.\n",checks);
}
