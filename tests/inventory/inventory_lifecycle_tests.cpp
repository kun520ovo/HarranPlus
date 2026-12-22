#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#ifdef NDEBUG
#error Active assertions required
#endif
namespace fixture {
HMODULE engine=nullptr, game=nullptr;
bool validIdentity=true, validEngine=true, validPin=true;
bool failInitialize=false, failDisable=false, failRemove=false;
int failCreate=-1, failEnable=-1;
unsigned initializes=0, creates=0, enables=0, disables=0, removes=0;
std::set<void*> owned, enabled;
HMODULE WINAPI module(LPCWSTR) { return engine; }
BOOL WINAPI pin(DWORD flags,LPCWSTR address,HMODULE* result) {
  const auto value=reinterpret_cast<std::uintptr_t>(address);
  if(!validPin) return FALSE;
  if(value>=reinterpret_cast<std::uintptr_t>(game) && value<reinterpret_cast<std::uintptr_t>(game)+0x1e20000) { *result=game; return TRUE; }
  if(engine && value>=reinterpret_cast<std::uintptr_t>(engine) && value<reinterpret_cast<std::uintptr_t>(engine)+0xa20000) { *result=engine; return TRUE; }
  return GetModuleHandleExW(flags,address,result);
}
FARPROC WINAPI exported(HMODULE value,LPCSTR) {
  return reinterpret_cast<FARPROC>(reinterpret_cast<std::uintptr_t>(value)+0x1493f0);
}
}
#define GetModuleHandleW fixture::module
#define GetModuleHandleExW fixture::pin
#define GetProcAddress fixture::exported
#include "../../src/runtime/inventory_hooks.cpp"
#undef GetModuleHandleW
#undef GetModuleHandleExW
#undef GetProcAddress

namespace dying_light::runtime {
bool validateGameIdentity(HMODULE value) noexcept { return fixture::validIdentity && value==fixture::game; }
bool validateEngineIdentity(HMODULE value) noexcept { return fixture::validEngine && value==fixture::engine; }
}
extern "C" {
MH_STATUS WINAPI MH_Initialize() { ++fixture::initializes; return fixture::failInitialize?MH_ERROR_MEMORY_ALLOC:MH_OK; }
MH_STATUS WINAPI MH_CreateHook(void* target,void*,void** original) {
  const auto index=fixture::creates++;
  if(static_cast<int>(index)==fixture::failCreate) return MH_ERROR_MEMORY_ALLOC;
  assert(fixture::owned.insert(target).second); *original=target; return MH_OK;
}
MH_STATUS WINAPI MH_EnableHook(void* target) {
  const auto index=fixture::enables++;
  if(static_cast<int>(index)==fixture::failEnable) return MH_ERROR_MEMORY_PROTECT;
  assert(fixture::owned.count(target)); assert(fixture::enabled.insert(target).second); return MH_OK;
}
MH_STATUS WINAPI MH_DisableHook(void* target) {
  ++fixture::disables; assert(fixture::owned.count(target));
  if(fixture::failDisable) return MH_ERROR_MEMORY_PROTECT;
  fixture::enabled.erase(target); return MH_OK;
}
MH_STATUS WINAPI MH_RemoveHook(void* target) {
  ++fixture::removes; assert(fixture::owned.count(target) && !fixture::enabled.count(target));
  if(fixture::failRemove) return MH_ERROR_MEMORY_ALLOC;
  fixture::owned.erase(target); return MH_OK;
}
}
using namespace dying_light::runtime;
struct Block {
  unsigned char* data;
  explicit Block(std::size_t size):data(static_cast<unsigned char*>(VirtualAlloc(nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))) { assert(data); }
  ~Block() { VirtualFree(data,0,MEM_RELEASE); }
  std::uintptr_t at() const { return reinterpret_cast<std::uintptr_t>(data); }
  template<class T> void put(std::size_t offset,T value) { std::memcpy(data+offset,&value,sizeof(value)); }
  template<std::size_t N> void bytes(std::size_t offset,const std::uint8_t (&value)[N]) { std::memcpy(data+offset,value,N); }
};
int main(int argc,char** argv) {
  assert(argc>=2);
  using namespace fixture;
  const auto mode=argv[1];
  Block image(0x1e20000), nativeEngine(0xa20000);
  game=reinterpret_cast<HMODULE>(image.data); engine=reinterpret_cast<HMODULE>(nativeEngine.data);
  for(const auto& spec:kSpecs) std::memcpy((spec.engine?nativeEngine.data:image.data)+spec.rva,spec.bytes,spec.size);
  image.put(kContainerVptrRva+0x460,image.at()+kActionRva);
  image.put(kContainerVptrRva+0x610,image.at()+0xa78e00);
  image.put(kComplexVptrRva+0x460,image.at()+kComplexActionRva);
  image.put(kComplexVptrRva+0x610,image.at()+0xa6dbf0);
  image.put(kComplexAreaVptrRva+0x460,image.at()+kComplexActionRva);
  image.put(kComplexAreaVptrRva+0x610,image.at()+0xa6dbf0);
  nativeEngine.put(kAnimVptrRva+0xd8,nativeEngine.at()+kPlayRva);
  image.bytes(0xa78f14,kOpenPlayCall); image.bytes(kVisualPlayCallRva,kOpenPlayCall);
  nativeEngine.bytes(kGetAnimBindRva,kGetAnimBytes);
  nativeEngine.bytes(0xdef59,kRateStore); nativeEngine.bytes(0xdf2a0,kRateConsumer);
  image.put(kGetAnimImportRva,nativeEngine.at()+kGetAnimBindRva);
  bool expectOpening=true;
  if(!std::strcmp(mode,"opening-conflict")) { image.data[kGetAnimImportRva]^=1; expectOpening=false; }
  if(!std::strcmp(mode,"opening-target-conflict")) { image.data[kActionRva]^=1; expectOpening=false; }
  if(!std::strcmp(mode,"engine-missing")) { engine=nullptr; expectOpening=false; }
  if(!std::strcmp(mode,"engine-identity")) { validEngine=false; expectOpening=false; }
  if(!std::strcmp(mode,"game-identity")) validIdentity=false;
  if(!std::strcmp(mode,"pin-failure")) validPin=false;
  if(!std::strcmp(mode,"initialize-failure")) failInitialize=true;
  if(!std::strcmp(mode,"create-failure")) { assert(argc==3); failCreate=std::atoi(argv[2]); }
  if(!std::strcmp(mode,"enable-failure")) { assert(argc==3); failEnable=std::atoi(argv[2]); }
  if(!std::strcmp(mode,"cleanup-failure")) { failEnable=4; failRemove=true; }
  const bool expectFailure=!validIdentity||!validPin||failInitialize||failCreate>=0||failEnable>=0;
  const auto self=GetModuleHandleW(nullptr);
  assert(startInventoryHooks(game,self)==!expectFailure);
  auto d=inventoryHookDiagnostics();
  assert(d.originalCalls==0);
  if(expectFailure) {
    assert(!d.active && !d.openingAnimationBound);
    assert(d.state==InventoryHookState::Failed);
    if(!failRemove) assert(owned.empty() && enabled.empty() && d.ownedTargets==0 && d.enabledTargets==0);
    else { assert(!owned.empty() && enabled.empty()); failRemove=false; }
  } else {
    assert(d.openingAnimationBound==expectOpening);
    assert(d.openingAnimationActive==expectOpening);
    assert(d.active==expectOpening);
    assert(d.ownedTargets==(expectOpening?5u:0u));
    assert(d.enabledTargets==d.ownedTargets);
    assert(initializes==(expectOpening?1u:0u));
    const auto previousCreates=creates;
    assert(startInventoryHooks(game,self) && creates==previousCreates);
    assert(!startInventoryHooks(reinterpret_cast<HMODULE>(0x10),self));
    setInventoryHooksActive(false); d=inventoryHookDiagnostics();
    assert(!d.active&&!d.openingAnimationActive && d.openingAnimationBound==expectOpening);
    setInventoryHooksActive(true); d=inventoryHookDiagnostics();
    assert(d.openingAnimationActive==expectOpening);
  }
  if(!std::strcmp(mode,"disable-retry")) {
    failDisable=true; assert(!stopInventoryHooks()); assert(!inventoryHookDiagnostics().active && !enabled.empty()); failDisable=false;
  }
  if(!std::strcmp(mode,"remove-retry")) {
    failRemove=true; assert(!stopInventoryHooks()); assert(!inventoryHookDiagnostics().active && enabled.empty() && !owned.empty());
    for(const auto& original:g_original) assert(original.load()!=nullptr);
    failRemove=false;
  }
  if(!std::strcmp(mode,"inflight-retry")) {
    { CallScope call; assert(!stopInventoryHooks()); assert(owned.size()==5 && enabled.empty()); }
  }
  assert(stopInventoryHooks() && stopInventoryHooks());
  d=inventoryHookDiagnostics();
  assert(d.state==InventoryHookState::Stopped && !d.active && !d.openingAnimationBound);
  assert(owned.empty()&&enabled.empty()&&d.ownedTargets==0&&d.enabledTargets==0&&d.originalCalls==0);
  setInventoryHooksActive(true); assert(!inventoryHookDiagnostics().active);
  assert(!startInventoryHooks(game,self));
  std::printf("PASS inventory lifecycle: %s; synthetic guards, own targets, no game\n",mode);
}
