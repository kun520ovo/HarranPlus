// Execute the actual production scalar detours against private memory only.
#include "../../src/runtime/equipment_hooks.cpp"
#include <cassert>
#include <cstdio>
#ifdef NDEBUG
#error UV identity regression requires active assertions
#endif
using namespace dying_light::runtime;
static float observed = 0.0f;
static unsigned originalCalls = 0;
static std::uintptr_t fixturePlayer=0,fixtureItem=0,fixtureDesc=0;
static std::uintptr_t phaseMutationAddress=0;
static std::uint32_t phaseMutationValue=0;
static void* __fastcall uvItemQuery(void* p){return reinterpret_cast<std::uintptr_t>(p)==fixturePlayer?reinterpret_cast<void*>(fixtureItem):nullptr;}
static void* __fastcall uvDescQuery(const std::uint32_t* p){return p&&*p==0x1234?reinterpret_cast<void*>(fixtureDesc):nullptr;}
static void seedJump(std::uintptr_t p,void* f){unsigned char bytes[12]={0x48,0xb8};const auto v=reinterpret_cast<std::uintptr_t>(f);std::memcpy(bytes+2,&v,8);bytes[10]=0xff;bytes[11]=0xe0;std::memcpy(reinterpret_cast<void*>(p),bytes,12);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(p),12);}
static float __fastcall scalar(void*) {
  ++originalCalls;
  if(phaseMutationAddress)std::memcpy(reinterpret_cast<void*>(phaseMutationAddress),&phaseMutationValue,4);
  return observed;
}
static std::uint32_t bits(float x){std::uint32_t v;std::memcpy(&v,&x,4);return v;}
static void put64(std::uintptr_t p,std::size_t n,std::uintptr_t v){std::memcpy(reinterpret_cast<void*>(p+n),&v,8);}
static void put32(std::uintptr_t p,std::size_t n,std::uint32_t v){std::memcpy(reinterpret_cast<void*>(p+n),&v,4);}
static void putFloat(std::uintptr_t p,std::size_t n,float v){std::memcpy(reinterpret_cast<void*>(p+n),&v,4);}
static float getFloat(std::uintptr_t p,std::size_t n){float v;std::memcpy(&v,reinterpret_cast<void*>(p+n),4);return v;}
int main(){
  unsigned checks=0;auto check=[&](bool v){assert(v);++checks;};
  auto* image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x1c20000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
  auto* arena=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x40000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));check(image&&arena);
  const auto base=reinterpret_cast<std::uintptr_t>(image),a=reinterpret_cast<std::uintptr_t>(arena);
  const auto root=a,context=a+0x1000,handle=a+0x2000,world=a+0x3000,player=a+0x5000,controller=a+0x9000;
  const auto uvDesc=a+0x10000,normalDesc=a+0x14000,uvItem=a+0x18000;
  put64(base,GameLayout::localRootRva,root);put64(root,0x540,context);put64(context,0xb8,handle);
  put64(handle,0x50,1);put64(handle,0x58,player);put64(player,0,base+GameLayout::playerVtableRva);
  put64(player,kPlayerEquipment,controller);put64(controller,0,base+kControllerVptr);put64(controller,8,player);
  put64(controller,kNormalDesc,normalDesc);put64(uvDesc,0,base+kRawDescVptr);put64(normalDesc,0,base+kRawDescVptr);
  put64(base,0x1c11bd0,world);put64(world,0,base+0x149f0a0);put32(world,0x90,6);
  std::size_t guardCount=0;const auto* guards=nativeInstructionGuards(guardCount);
  for(std::size_t i=0;i<guardCount;++i)if(guards[i].site==NativeGuardSite::LocalPlayerAnchor)
    std::memcpy(image+guards[i].rva,guards[i].bytes,guards[i].length);
  for(const auto& s:kScaled){put64(base+kRawDescVptr,s.slot,base+s.rva);put64(base+kProxyVptr,s.slot,base+s.proxyRva);}
  g_base.store(base);g_state.store(EquipmentHookState::Running);g_requestedActive.store(true);g_active.store(true);g_stopRequested.store(false);
  g_frame.player=player;g_frame.controller=controller;g_frame.normalDesc=normalDesc;g_frame.uvDesc=uvDesc;g_frame.uvItem=uvItem;
  g_frame.insideUpdate=true;g_frame.phase=currentPhase(base);g_frame.packedId=0x1234;
  g_frame.uvProxy=uvItem+kItemProxy;put64(g_frame.uvProxy,0,base+kProxyVptr);put64(g_frame.uvProxy,kProxyRaw,uvDesc);
  put32(controller,kPackedId,0x1234);fixturePlayer=player;fixtureItem=uvItem;fixtureDesc=uvDesc;
  seedJump(base+kCurrentItemRva,reinterpret_cast<void*>(&uvItemQuery));seedJump(base+kLookupRva,reinterpret_cast<void*>(&uvDescQuery));
  check(freshController(base,controller,player));check(sameNight(base,g_frame));check(sameUv(base,g_frame));
  // The valid positive tuple reaches production UV passthrough, rather than only rejected contexts.
  for(const auto& s:kScaled){check(multiplier(s,true)==1.0f);check(multiplier(s,false)==(s.kind==FieldKind::Brightness?1.5f:s.kind==FieldKind::Range?1.5f:1.25f));}
  float(__fastcall* calls[])(void*)={&hookScalar<0>,&hookScalar<1>,&hookScalar<2>,&hookScalar<3>,&hookScalar<4>,&hookScalar<5>,&hookScalar<6>,&hookScalar<7>,&hookScalar<8>,&hookScalar<9>};
  for(unsigned i=0;i<kScaledCount;++i)g_original[i+2].store(reinterpret_cast<void*>(&scalar));
  const std::uint32_t values[]={0,0x80000000u,0x3f800000u,0x41200000u,1,0x7f800000u,0x7fc01234u};
  for(const auto raw:values){std::memcpy(&observed,&raw,4);
    for(unsigned i=0;i<kScaledCount;++i){std::memcpy(reinterpret_cast<void*>(uvDesc+kScaled[i].field),&observed,4);
      check(bits(calls[i](reinterpret_cast<void*>(uvDesc)))==raw);}
  }
  check(g_uvOverrides.load()==0);
  // Other illumination still uses its established scoped multiplier.
  observed=4.0f;
  for(unsigned i=0;i<kScaledCount;++i){std::memcpy(reinterpret_cast<void*>(normalDesc+kScaled[i].field),&observed,4);
    const float expected=observed*multiplier(kScaled[i],false);check(calls[i](reinterpret_cast<void*>(normalDesc))==expected);}
  put32(world,0x90,1);
  for(unsigned i=0;i<kScaledCount;++i)check(calls[i](reinterpret_cast<void*>(normalDesc))==observed);
  // Real production scalar detours and UV cache synchronizer, with private
  // descriptors/query stubs. Every native night phase must reach the same
  // multiplier/rate behavior without broadening owner or current-item scope.
  const float durations[]={30.0f,12.0f,15.0f};
  for(unsigned i=0;i<3;++i){const auto& s=kDurations[i];
    put64(base+kRawDescVptr,s.slot,base+s.rva);put64(base+kProxyVptr,s.slot,base+s.proxyRva);
    putFloat(uvDesc,s.field,durations[i]);}
  auto checkRates=[&](bool night){
    check(bits(getFloat(controller,kUvState+0x0c))==bits(1.0f/(night?90.0f:30.0f)));
    check(bits(getFloat(controller,kUvState+0x10))==bits(1.0f/(night?4.0f:12.0f)));
    check(bits(getFloat(controller,kUvState+0x1c))==bits(1.0f/(night?5.0f:15.0f)));
  };
  for(const auto phase:{4u,5u,6u,7u,0u,1u,2u,3u,8u}){
    put32(world,0x90,phase);g_frame.phase=currentPhase(base);
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u),known=phase<=7;
    check(sameNight(base,g_frame)==night);check(sameKnownPhase(base,g_frame)==known);
    for(unsigned i=0;i<kScaledCount;++i){
      putFloat(normalDesc,kScaled[i].field,observed);putFloat(uvDesc,kScaled[i].field,observed);
      const auto count=originalCalls;
      check(calls[i](reinterpret_cast<void*>(normalDesc))==(known?observed*multiplier(kScaled[i],false):observed));
      check(bits(calls[i](reinterpret_cast<void*>(uvDesc)))==bits(observed));
      check(originalCalls==count+2);
    }
    check(synchronizeUvRates(base,g_frame));checkRates(night);
    if(night){
      // A foreign owner still cannot receive scaled light or UV cache writes.
      put64(controller,8,a+0x1c000);const auto before=g_normalOverrides.load();
      check(calls[0](reinterpret_cast<void*>(normalDesc))==observed);
      check(g_normalOverrides.load()==before);
      putFloat(controller,kUvState+0x0c,0.75f);check(synchronizeUvRates(base,g_frame));
      check(getFloat(controller,kUvState+0x0c)==0.75f);put64(controller,8,player);
      // Losing the exact currently selected UV also leaves the cache alone.
      fixtureItem=0;check(synchronizeUvRates(base,g_frame));check(getFloat(controller,kUvState+0x0c)==0.75f);
      fixtureItem=uvItem;check(synchronizeUvRates(base,g_frame));checkRates(true);
    }
  }
  // Even 5->6 changes raw identity. The new Night classification must not
  // reuse a frame across that boundary inside the original scalar call.
  for(const auto next:{6u,1u,8u}){
    put32(world,0x90,next==6?5u:7u);g_frame.phase=currentPhase(base);
    check(sameNight(base,g_frame));check(synchronizeUvRates(base,g_frame));checkRates(true);
    const auto before=g_normalOverrides.load();phaseMutationAddress=world+0x90;phaseMutationValue=next;
    check(calls[0](reinterpret_cast<void*>(normalDesc))==observed);phaseMutationAddress=0;
    check(g_normalOverrides.load()==before);check(!sameNight(base,g_frame));
    check(synchronizeUvRates(base,g_frame));checkRates(false);
    g_frame.phase=currentPhase(base);check(synchronizeUvRates(base,g_frame));checkRates(next==6);
  }
  check(g_uvOverrides.load()==0);check(originalCalls>0);check(g_inFlight.load()==0&&g_callDepth==0);
  VirtualFree(arena,0,MEM_RELEASE);VirtualFree(image,0,MEM_RELEASE);
  std::printf("latest UV visual identity/normal preservation: %u assertions passed; synthetic only\n",checks);
}
