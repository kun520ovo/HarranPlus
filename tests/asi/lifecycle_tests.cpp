#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
#include "../../src/runtime/pickup_hooks.hpp"
using dying_light::runtime::GenerationReason;
#ifdef NDEBUG
#error Active assertions required
#endif
namespace fixture {
enum Group { Core, Equipment, Craft, Pickup, Combat, Inventory, Stamina, VolatileGrab, Count };
std::atomic<unsigned> starts[Count]{}, stops[Count]{};
std::atomic<bool> requested[Count]{};
std::atomic<bool> cleanupPending[Count]{};
std::atomic<unsigned> workers{0}, validations{0};
std::atomic<unsigned> pins{0};
int failGroup = -1;
bool guardFailure = false, failPin = false, failThread = false, failWait = false;
bool failIdentity = false, failInstructions = false, failStop = false;
bool failCombatReset = false, failStaminaReset = false, failVolatileGrabReset = false;
bool blockValidation = false, earlyNotification = false;
bool startupCleanup = false;
HANDLE cleanupEntered = nullptr, cleanupProceed = nullptr;
ULONGLONG cleanupTimes[3]{};
void verifyCleanupState();
HANDLE entered = nullptr, proceed = nullptr;
std::atomic<std::uint64_t> combatGeneration{0}, staminaGeneration{0}, volatileGrabGeneration{0};
std::atomic<dying_light::runtime::PickupGenerationObserver> observer{nullptr};
HMODULE WINAPI module(LPCWSTR) { return reinterpret_cast<HMODULE>(0x10000); }
BOOL WINAPI pin(DWORD flags, LPCWSTR address, HMODULE* result) {
  if (failPin) return FALSE;
  const auto resultCode = GetModuleHandleExW(flags, address, result);
  if (resultCode && (flags & GET_MODULE_HANDLE_EX_FLAG_PIN)) ++pins;
  return resultCode;
}
HANDLE WINAPI thread(LPSECURITY_ATTRIBUTES a, SIZE_T b, LPTHREAD_START_ROUTINE c, LPVOID d, DWORD e, LPDWORD f) {
  ++workers;
  if (failThread) return nullptr;
  return CreateThread(a,b,c,d,e,f);
}
DWORD WINAPI wait(HANDLE handle, DWORD time) {
  return failWait ? WAIT_TIMEOUT : WaitForSingleObject(handle,time);
}
bool start(Group group) {
  ++starts[group];
  cleanupPending[group] = true;
  if (earlyNotification && group == Pickup) observer.load()(37, GenerationReason::Session);
  return group != failGroup;
}
bool stop(Group group) {
  const auto attempt = ++stops[group];
  requested[group] = false;
  if (startupCleanup && group == Core && attempt <= 3) {
    verifyCleanupState();
    cleanupTimes[attempt - 1] = GetTickCount64();
    if (attempt == 1) {
      assert(SetEvent(cleanupEntered));
      assert(WaitForSingleObject(cleanupProceed, 5000) == WAIT_OBJECT_0);
    }
    if (attempt <= 2) return false;
  }
  if (failStop && group == Core) return false;
  cleanupPending[group] = false;
  return true;
}
bool active(Group group) { return requested[group] && starts[group] && group != failGroup; }
}
#define GetModuleHandleW fixture::module
#define GetModuleHandleExW fixture::pin
#define CreateThread fixture::thread
#define WaitForSingleObject fixture::wait
#include "../../src/runtime/dll_entry.cpp"
#undef GetModuleHandleW
#undef GetModuleHandleExW
#undef CreateThread
#undef WaitForSingleObject

void fixture::verifyCleanupState() {
  assert(CustomGameplayModuleState() == 5);
  assert(observer.load() == nullptr);
  for (unsigned i = 0; i < Count; ++i) assert(!requested[i]);
}

namespace dying_light::runtime {
bool validateGameIdentity(HMODULE) noexcept {
  ++fixture::validations;
  if (fixture::blockValidation) {
    SetEvent(fixture::entered);
    assert(WaitForSingleObject(fixture::proceed,5000)==WAIT_OBJECT_0);
  }
  return !fixture::failIdentity;
}
bool validateOriginalInstructions(HMODULE) noexcept { return !fixture::failInstructions; }
#define GROUP(NAME, INDEX, DIAGNOSTICS, GETTER) \
bool start##NAME(HMODULE, HMODULE) noexcept { return fixture::start(fixture::INDEX); } \
bool stop##NAME() noexcept { return fixture::stop(fixture::INDEX); } \
void set##NAME##Active(bool value) noexcept { fixture::requested[fixture::INDEX] = value; } \
DIAGNOSTICS GETTER() noexcept { \
  DIAGNOSTICS d; d.active=fixture::active(fixture::INDEX); \
  d.enabledTargets=d.active?1:0; d.ownedTargets=d.enabledTargets; \
  if (fixture::failGroup==fixture::INDEX) { \
    d.guardRejects=fixture::guardFailure?1:0; d.lastMinHookStatus=fixture::guardFailure?0:10; \
  } return d; }
GROUP(Hooks, Core, HookDiagnostics, hookDiagnostics)
GROUP(EquipmentHooks, Equipment, EquipmentHookDiagnostics, equipmentHookDiagnostics)
GROUP(CraftHooks, Craft, CraftHookDiagnostics, craftHookDiagnostics)
GROUP(PickupHooks, Pickup, PickupHookDiagnostics, pickupHookDiagnostics)
GROUP(InventoryHooks, Inventory, InventoryHookDiagnostics, inventoryHookDiagnostics)
GROUP(VolatileGrabHooks, VolatileGrab, VolatileGrabHookDiagnostics, volatileGrabHookDiagnostics)
#undef GROUP
bool startCombatHooks(HMODULE,HMODULE) noexcept { return fixture::start(fixture::Combat); }
bool stopCombatHooks() noexcept { return fixture::stop(fixture::Combat); }
void setCombatHooksActive(bool v) noexcept { fixture::requested[fixture::Combat]=v; }
CombatHookDiagnostics combatHookDiagnostics() noexcept { CombatHookDiagnostics d; d.active=fixture::active(fixture::Combat); return d; }
bool startStaminaHooks(HMODULE,HMODULE) noexcept { return fixture::start(fixture::Stamina); }
bool stopStaminaHooks() noexcept { return fixture::stop(fixture::Stamina); }
void setStaminaHooksActive(bool v) noexcept { fixture::requested[fixture::Stamina]=v; }
StaminaHookDiagnostics staminaHookDiagnostics() noexcept { StaminaHookDiagnostics d; d.active=fixture::active(fixture::Stamina); return d; }
void setPickupGenerationObserver(PickupGenerationObserver value) noexcept { fixture::observer=value; }
bool resetCombatHookGeneration(std::uint64_t value, GenerationChange) noexcept { fixture::combatGeneration=value; return !fixture::failCombatReset; }
bool resetStaminaHookGeneration(std::uint64_t value, GenerationChange) noexcept { fixture::staminaGeneration=value; return !fixture::failStaminaReset; }
bool resetVolatileGrabHookGeneration(std::uint64_t value, GenerationChange) noexcept { fixture::volatileGrabGeneration=value; return !fixture::failVolatileGrabReset; }
}

int main(int argc,char** argv) {
  assert(argc>=2);
  using namespace fixture;
  const auto mode=argv[1];
  startupCleanup = !std::strcmp(mode, "startup-cleanup-retry");
  const bool shutdownCleanup = startupCleanup && argc >= 3 && !std::strcmp(argv[2], "shutdown");
  selfModule=GetModuleHandleW(nullptr);
  assert(!isGameProcess());
  for(unsigned i=0;i<16;++i) InitializeASI();
  assert(CustomGameplayModuleState()==0 && !initializationRequested && workers==0);
  if (!std::strcmp(mode,"pin-failure")) failPin=true;
  if (!std::strcmp(mode,"thread-failure")) failThread=true;
  if (!std::strcmp(mode,"identity-failure")) failIdentity=true;
  if (!std::strcmp(mode,"instruction-failure")) failInstructions=true;
  if (!std::strcmp(mode,"core-failure")) failGroup=Core;
  if (!std::strcmp(mode,"pickup-failure")) failGroup=Pickup;
  if (!std::strcmp(mode,"volatile-grab-failure")) failGroup=VolatileGrab;
  if (!std::strcmp(mode,"craft-guard")) { failGroup=Craft; guardFailure=true; }
  if (!std::strcmp(mode,"equipment-guard")) { failGroup=Equipment; guardFailure=true; }
  if (!std::strcmp(mode,"craft-install")) failGroup=Craft;
  if (!std::strcmp(mode,"inventory-install")) failGroup=Inventory;
  if (!std::strcmp(mode,"early-reset-failure")) { earlyNotification=true; failCombatReset=true; }
  if (startupCleanup) {
    failGroup = Pickup;
    cleanupEntered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    cleanupProceed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    assert(cleanupEntered && cleanupProceed);
  }
  HANDLE occupied=nullptr;
  if (!std::strcmp(mode,"duplicate")) {
    wchar_t name[96]; swprintf_s(name,L"Local\\DyingLight.CustomGameplay.%lu",GetCurrentProcessId());
    occupied=CreateMutexW(nullptr,FALSE,name); assert(occupied);
  }
  HMODULE legacy=nullptr;
  if (!std::strcmp(mode,"legacy")) { assert(argc==3); legacy=LoadLibraryA(argv[2]); assert(legacy); }
  blockValidation=!std::strcmp(mode,"shutdown-race");
  if(blockValidation) { entered=CreateEventW(nullptr,TRUE,FALSE,nullptr); proceed=CreateEventW(nullptr,TRUE,FALSE,nullptr); assert(entered&&proceed); }
  std::vector<std::thread> callers;
  for(unsigned i=0;i<24;++i) callers.emplace_back([] { requestInitialization(true); });
  for(auto& c:callers)c.join();
  assert(workers==(failPin?0u:1u));
  if (startupCleanup) {
    assert(WaitForSingleObject(cleanupEntered, 5000) == WAIT_OBJECT_0);
    verifyCleanupState();
    assert(workers == 1 && pins == 1 && processClaim && workerHandle);
    assert(stops[Core] == 1 && cleanupPending[Core]);
    const auto completedWorker = workerHandle;
    if (shutdownCleanup) {
      std::thread stopper([] { assert(!CustomGameplayShutdown()); });
      while (!shouldStop.load(std::memory_order_acquire)) SwitchToThread();
      assert(SetEvent(cleanupProceed));
      stopper.join();
      assert(workerHandle == nullptr && processClaim && stops[Core] == 2);
      assert(cleanupPending[Core] && moduleState == 5);
      assert(CustomGameplayShutdown());
    } else {
      assert(SetEvent(cleanupProceed));
      assert(WaitForSingleObject(completedWorker, 5000) == WAIT_OBJECT_0);
      verifyCleanupState();
      assert(stops[Core] == 3 && !shouldStop && processClaim == nullptr);
      // GetTickCount64 粒度可能略小于 Sleep 请求值；验证重试没有忙循环。
      assert(cleanupTimes[1] - cleanupTimes[0] >= 80);
      assert(cleanupTimes[2] - cleanupTimes[1] >= 80);
      for (unsigned i = 0; i < Count; ++i) {
        assert(stops[i] == 3 && !requested[i] && !cleanupPending[i]);
      }
      assert(CustomGameplayShutdown());
    }
    DWORD flags = 0;
    assert(!GetHandleInformation(completedWorker, &flags) && GetLastError() == ERROR_INVALID_HANDLE);
    for (unsigned i = 0; i < Count; ++i) assert(!requested[i] && !cleanupPending[i]);
    wchar_t name[96]; swprintf_s(name, L"Local\\DyingLight.CustomGameplay.%lu", GetCurrentProcessId());
    const auto releasedClaim = OpenMutexW(SYNCHRONIZE, FALSE, name);
    assert(!releasedClaim && GetLastError() == ERROR_FILE_NOT_FOUND);
    HMODULE stillPinned = nullptr;
    assert(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
      reinterpret_cast<LPCWSTR>(&initializeWorker), &stillPinned) && stillPinned == selfModule);
    assert(pins == 1 && workers == 1);
    CloseHandle(cleanupEntered); CloseHandle(cleanupProceed);
  } else if(blockValidation) {
    assert(WaitForSingleObject(entered,5000)==WAIT_OBJECT_0);
    std::thread stopper([] { assert(CustomGameplayShutdown()); });
    while(!shouldStop.load()) SwitchToThread();
    SetEvent(proceed); stopper.join();
    assert(moduleState==6 && starts[Core]==0 && workerHandle==nullptr);
    CloseHandle(entered); CloseHandle(proceed);
  } else {
    if(workerHandle) assert(WaitForSingleObject(workerHandle,5000)==WAIT_OBJECT_0);
    const bool installationFailure=failGroup>=0 && !guardFailure;
    const unsigned expected=(failPin||failThread||occupied||legacy||installationFailure)?5:failIdentity?3:failInstructions?4:2;
    assert(moduleState==expected);
    if(expected==2) {
      assert(active(Core)&&active(Pickup)&&active(Stamina)&&active(VolatileGrab));
      assert(observer.load());
      observer.load()(41, GenerationReason::Session); assert(combatGeneration==41 && staminaGeneration==41 && volatileGrabGeneration==41);
      if(earlyNotification) assert(!active(Combat));
      failCombatReset=true; observer.load()(42, GenerationReason::Pause); assert(!active(Combat)&&active(Stamina));
      failStaminaReset=true; observer.load()(43, GenerationReason::Resume); assert(!active(Stamina)&&active(Core));
      failVolatileGrabReset=true; observer.load()(44, GenerationReason::PhaseChange); assert(!active(VolatileGrab)&&active(Core));
      { ExclusiveLock lock(effectsLock); setGroupsActive(true); }
      assert(!active(Combat)&&!active(Stamina)&&!active(VolatileGrab));
    } else for(unsigned i=0;i<Count;++i) assert(!active(static_cast<Group>(i)));
    if(!std::strcmp(mode,"stop-retry")) {
      failWait=true; const auto handle=workerHandle;
      assert(!CustomGameplayShutdown() && workerHandle==handle && handle);
      failWait=false; failStop=true;
      assert(!CustomGameplayShutdown() && workerHandle==nullptr && processClaim);
      failStop=false;
    }
    const auto completedWorker=workerHandle;
    assert(CustomGameplayShutdown());
    if(completedWorker) { DWORD flags=0; assert(!GetHandleInformation(completedWorker,&flags) && GetLastError()==ERROR_INVALID_HANDLE); }
    callers.clear();
    for(unsigned i=0;i<12;++i) callers.emplace_back([] { assert(CustomGameplayShutdown()); });
    for(auto& c:callers)c.join();
  }
  assert(CustomGameplayShutdown() && workerHandle==nullptr && processClaim==nullptr && moduleState==6);
  assert(observer==nullptr);
  const auto count=workers.load(); requestInitialization(true); InitializeASI(); assert(workers==count && moduleState==6);
  generationChanged(99, GenerationReason::Session);
  if(occupied) CloseHandle(occupied);
  if(legacy) FreeLibrary(legacy);
  std::printf("PASS root lifecycle: %s; real threads/handles, injected hooks, no game\n",mode);
  return 0;
}
