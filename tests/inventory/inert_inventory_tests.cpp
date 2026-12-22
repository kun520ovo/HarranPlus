// 原DLL惰性映射，仅验证本模块三targets重定位/恢复且0x8d41c0保持原字节，绝不调用游戏函数。
#include "../../src/runtime/inventory_hooks.cpp"
#include <cassert>
#include <cstdio>
#include <cwchar>
#ifdef NDEBUG
#error Assertions must remain active
#endif
using namespace dying_light::runtime;
int wmain(int argc,wchar_t** argv) {
  assert(argc==4);
  const auto engine=LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  const auto game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(engine && game && validateGameIdentity(game));
  std::string hash;
  assert(hashLoadedModuleFile(engine,hash) && hash==supportedEngineSha256);
  const auto base=reinterpret_cast<std::uintptr_t>(game);
  const auto engineBase=reinterpret_cast<std::uintptr_t>(engine);
  std::array<std::uint8_t,64> uiBefore{};
  assert(readSelfMemory(nullptr,base+0x8d41c0,uiBefore.data(),uiBefore.size()));
  std::array<std::array<std::uint8_t,64>,kTargetCount> before{};
  for(std::size_t i=0;i<kTargetCount;++i) {
    const auto address=(kSpecs[i].engine?engineBase:base)+kSpecs[i].rva;
    assert(readSelfMemory(nullptr,address,before[i].data(),kSpecs[i].size));
    assert(std::memcmp(before[i].data(),kSpecs[i].bytes,kSpecs[i].size)==0);
  }
  const auto self=GetModuleHandleW(nullptr);
  if(std::wcscmp(argv[3],L"unresolved-negative")==0) {
    assert(startInventoryHooks(game,self));
    const auto diag=inventoryHookDiagnostics();
    assert(!diag.active && !diag.openingAnimationBound && !diag.openingAnimationActive);
    assert(diag.ownedTargets==0 && diag.enabledTargets==0 && diag.originalCalls==0);
    assert(stopInventoryHooks());
    std::array<std::uint8_t,64> uiAfter{};
    assert(readSelfMemory(nullptr,base+0x8d41c0,uiAfter.data(),uiAfter.size()) && uiAfter==uiBefore);
    for(std::size_t i=0;i<kTargetCount;++i) {
      std::array<std::uint8_t,64> after{};
      const auto address=(kSpecs[i].engine?engineBase:base)+kSpecs[i].rva;
      assert(readSelfMemory(nullptr,address,after.data(),kSpecs[i].size));
      assert(std::memcmp(after.data(),before[i].data(),kSpecs[i].size)==0);
    }
    std::puts("Inventory inert unresolved opening import stays cleanly inert (no UI hook); zero game calls.");
    return 0;
  }
  assert(std::wcscmp(argv[3],L"seeded-positive")==0);
  // 在本测试进程的惰性映射中只seed已核验的GetAnimBind import，不解析或调用其他import/TLS。
  const auto exported=GetProcAddress(engine,"?GetAnimBind@IModelObject@@QEAAPEAVIAnimBind@@XZ");
  assert(reinterpret_cast<std::uintptr_t>(exported)==engineBase+kGetAnimBindRva);
  auto* slot=reinterpret_cast<std::uintptr_t*>(base+kGetAnimImportRva);
  std::uintptr_t originalImport=0;
  assert(readSelfMemory(nullptr,reinterpret_cast<std::uintptr_t>(slot),&originalImport,sizeof(originalImport)));
  DWORD old=0;
  assert(VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&old));
  *slot=reinterpret_cast<std::uintptr_t>(exported);
  DWORD ignored=0; assert(VirtualProtect(slot,sizeof(*slot),old,&ignored));
  assert(startInventoryHooks(game,self));
  const auto diag=inventoryHookDiagnostics();
  assert(diag.active && diag.engineIdentity && diag.openingAnimationBound);
  assert(diag.ownedTargets==5 && diag.enabledTargets==5 && diag.originalCalls==0);
  std::array<std::uint8_t,64> uiDuring{};
  assert(readSelfMemory(nullptr,base+0x8d41c0,uiDuring.data(),uiDuring.size()) && uiDuring==uiBefore);
  assert(startInventoryHooks(game,self));
  assert(inventoryHookDiagnostics().ownedTargets==5);
  setInventoryHooksActive(false); assert(!inventoryHookDiagnostics().active);
  assert(stopInventoryHooks());
  const auto stopped=inventoryHookDiagnostics();
  assert(stopped.ownedTargets==0 && stopped.enabledTargets==0 && stopped.originalCalls==0);
  std::array<std::uint8_t,64> uiAfter{};
  assert(readSelfMemory(nullptr,base+0x8d41c0,uiAfter.data(),uiAfter.size()) && uiAfter==uiBefore);
  for(std::size_t i=0;i<kTargetCount;++i) {
    std::array<std::uint8_t,64> after{};
    const auto address=(kSpecs[i].engine?engineBase:base)+kSpecs[i].rva;
    assert(readSelfMemory(nullptr,address,after.data(),kSpecs[i].size));
    assert(std::memcmp(after.data(),before[i].data(),kSpecs[i].size)==0);
  }
  assert(VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&old)); *slot=originalImport;
  assert(VirtualProtect(slot,sizeof(*slot),old,&ignored));
  assert(validateGameIdentity(game) && validateOriginalInstructions(game));
  assert(hashLoadedModuleFile(engine,hash) && hash==supportedEngineSha256);
  std::puts("Inventory inert five-hook install/remove/prefix restore passed (MenuInventory untouched); no game entry/import/TLS/native call executed.");
}
