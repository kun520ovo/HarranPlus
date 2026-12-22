#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <atomic>
#include "version_guard.hpp"
#include "game_hooks.hpp"
#include "equipment_hooks.hpp"
#include "craft_hooks.hpp"
#include "pickup_hooks.hpp"
#include "combat_hooks.hpp"
#include "inventory_hooks.hpp"
#include "stamina_hooks.hpp"
#include "volatile_grab_hooks.hpp"
#include <algorithm>
#include <cstddef>
#include "diagnostics.hpp"

namespace {
using dying_light::runtime::ExclusiveLock;
using dying_light::runtime::HookGroupDescriptor;
using dying_light::runtime::HookGroupSummary;
using dying_light::runtime::makeGroupSummary;

HMODULE selfModule = nullptr;
std::atomic<bool> shouldStop{false};
std::atomic<unsigned> moduleState{0};
HANDLE workerHandle = nullptr;
HANDLE processClaim = nullptr;
std::atomic<bool> initializationRequested{false};
SRWLOCK controlLock = SRWLOCK_INIT;
SRWLOCK effectsLock = SRWLOCK_INIT;

HookGroupSummary coreSummary() noexcept { const auto d = dying_light::runtime::hookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }
HookGroupSummary pickupSummary() noexcept { const auto d = dying_light::runtime::pickupHookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }
HookGroupSummary combatSummary() noexcept { const auto d = dying_light::runtime::combatHookDiagnostics(); return makeGroupSummary(d, d.sourceRejects); }
HookGroupSummary staminaSummary() noexcept { const auto d = dying_light::runtime::staminaHookDiagnostics(); return makeGroupSummary(d, d.sourceRejects + d.kindRejects); }
HookGroupSummary volatileGrabSummary() noexcept { const auto d = dying_light::runtime::volatileGrabHookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }
HookGroupSummary equipmentSummary() noexcept { const auto d = dying_light::runtime::equipmentHookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }
HookGroupSummary craftSummary() noexcept { const auto d = dying_light::runtime::craftHookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }
HookGroupSummary inventorySummary() noexcept { const auto d = dying_light::runtime::inventoryHookDiagnostics(); return makeGroupSummary(d, d.guardRejects); }

constexpr HookGroupDescriptor kHookGroups[] = {
  {"core",          false, dying_light::runtime::startHooks,             dying_light::runtime::stopHooks,             dying_light::runtime::setHooksActive,             nullptr,                                             coreSummary},
  {"pickup",        false, dying_light::runtime::startPickupHooks,       dying_light::runtime::stopPickupHooks,       dying_light::runtime::setPickupHooksActive,       nullptr,                                             pickupSummary},
  {"combat",        false, dying_light::runtime::startCombatHooks,       dying_light::runtime::stopCombatHooks,       dying_light::runtime::setCombatHooksActive,       dying_light::runtime::resetCombatHookGeneration,     combatSummary},
  {"stamina",       false, dying_light::runtime::startStaminaHooks,      dying_light::runtime::stopStaminaHooks,      dying_light::runtime::setStaminaHooksActive,      dying_light::runtime::resetStaminaHookGeneration,    staminaSummary},
  {"volatile_grab", false, dying_light::runtime::startVolatileGrabHooks, dying_light::runtime::stopVolatileGrabHooks, dying_light::runtime::setVolatileGrabHooksActive, dying_light::runtime::resetVolatileGrabHookGeneration, volatileGrabSummary},
  {"equipment",     true,  dying_light::runtime::startEquipmentHooks,    dying_light::runtime::stopEquipmentHooks,    dying_light::runtime::setEquipmentHooksActive,    nullptr,                                             equipmentSummary},
  {"craft",         true,  dying_light::runtime::startCraftHooks,        dying_light::runtime::stopCraftHooks,        dying_light::runtime::setCraftHooksActive,        nullptr,                                             craftSummary},
  {"inventory",     false, dying_light::runtime::startInventoryHooks,    dying_light::runtime::stopInventoryHooks,    dying_light::runtime::setInventoryHooksActive,    nullptr,                                             inventorySummary},
};
constexpr std::size_t kHookGroupCount = sizeof(kHookGroups) / sizeof(kHookGroups[0]);
bool groupGenerationFailed[kHookGroupCount]{};

// 0未开始，1待游戏模块，2必需组已启用，3版本不同，4指令不同，5挂钩失败，6已停止。
void setGroupsActive(bool active) noexcept {
  for (std::size_t i = 0; i < kHookGroupCount; ++i) {
    kHookGroups[i].setActive(active && !groupGenerationFailed[i]);
  }
}
void generationChanged(std::uint64_t generation, dying_light::runtime::GenerationChange change) noexcept {
  ExclusiveLock effects(effectsLock);
  if (shouldStop.load(std::memory_order_acquire)) return;
  for (std::size_t i = 0; i < kHookGroupCount; ++i) {
    if (kHookGroups[i].resetGeneration && !kHookGroups[i].resetGeneration(generation, change)) {
      groupGenerationFailed[i] = true;
      kHookGroups[i].setActive(false);
    }
  }
}
bool stopGroups() noexcept {
  bool allStopped = true;
  for (std::size_t i = kHookGroupCount; i-- != 0;) {
    const bool stopped = kHookGroups[i].stop();
    allStopped = allStopped && stopped;
  }
  return allStopped;
}
__declspec(noinline) bool isGameProcess() noexcept {
  // This predicate is also reached from DllMain. Keep its full-path buffer off
  // the stack, and never inline it into thread attach/detach notification paths.
  constexpr DWORD capacity = 32768;
  auto* executable = static_cast<WCHAR*>(HeapAlloc(GetProcessHeap(), 0, capacity * sizeof(WCHAR)));
  if (!executable) return false;
  const DWORD size = GetModuleFileNameW(nullptr, executable, capacity);
  bool eligible = false;
  if (size && size < capacity) {
    const wchar_t* filename = executable + size;
    while (filename > executable && filename[-1] != L'\\' && filename[-1] != L'/') --filename;
    eligible = lstrcmpiW(filename, L"DyingLightGame.exe") == 0;
  }
  HeapFree(GetProcessHeap(), 0, executable);
  return eligible;
}
bool claimProcess() noexcept {
  wchar_t name[96];
  constexpr wchar_t prefix[] = L"Local\\DyingLight.CustomGameplay.";
  constexpr std::size_t prefixLen = (sizeof(prefix) / sizeof(prefix[0])) - 1;
  for (std::size_t i = 0; i < prefixLen; ++i) name[i] = prefix[i];
  wchar_t digits[16];
  std::size_t digitCount = 0;
  DWORD pid = GetCurrentProcessId();
  do {
    digits[digitCount++] = static_cast<wchar_t>(L'0' + (pid % 10u));
    pid /= 10u;
  } while (pid != 0);
  for (std::size_t i = 0; i < digitCount; ++i) name[prefixLen + i] = digits[digitCount - 1 - i];
  name[prefixLen + digitCount] = L'\0';
  const HANDLE claim = CreateMutexW(nullptr, FALSE, name);
  const auto error = GetLastError();
  if (!claim) return false;
  if (error == ERROR_ALREADY_EXISTS) { CloseHandle(claim); return false; }
  const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
  if (snapshot == INVALID_HANDLE_VALUE) { CloseHandle(claim); return false; }
  MODULEENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  bool safe = Module32FirstW(snapshot, &entry) != FALSE;
  if (safe) do {
    if (entry.hModule != selfModule && GetProcAddress(entry.hModule, "CustomGameplayModuleState") &&
        GetProcAddress(entry.hModule, "CustomGameplayReadDiagnostics") &&
        GetProcAddress(entry.hModule, "CustomGameplayShutdown") &&
        !GetProcAddress(entry.hModule, "InitializeASI")) { safe = false; break; }
  } while (Module32NextW(snapshot, &entry));
  CloseHandle(snapshot);
  if (!safe) { CloseHandle(claim); return false; }
  processClaim = claim;
  return true;
}
bool startGroup(const HookGroupDescriptor& group, HMODULE game) noexcept {
  if (shouldStop.load()) return false;
  return group.start(game, selfModule);
}
bool initializeGroups(HMODULE game) noexcept {
  for (const auto& group : kHookGroups) {
    if (shouldStop.load()) return false;
    if (!startGroup(group, game)) {
      if (!group.optionalGuard || !group.summary().isOptionalGuardRejection()) return false;
    }
  }
  return !shouldStop.load();
}
DWORD WINAPI initializeWorker(void*) {
  HMODULE game = nullptr;
  if (shouldStop.load()) return 0;
  if (!claimProcess()) {
    moduleState.store(5);
    return 0;
  }
  for (unsigned attempt = 0; attempt < 300 && !shouldStop.load(); ++attempt) {
    game = GetModuleHandleW(L"gamedll_x64_rwdi.dll");
    if (game) break;
    Sleep(200);
  }
  if (shouldStop.load() || !game) {
    moduleState.store(6);
    return 0;
  }
  if (!dying_light::runtime::validateGameIdentity(game)) {
    moduleState.store(3);
    return 0;
  }
  if (!dying_light::runtime::validateOriginalInstructions(game)) {
    moduleState.store(4);
    return 0;
  }
  // 必需组完成装载前只透传原逻辑；可选组的bound状态独立决定能力。
  {
    ExclusiveLock effects(effectsLock);
    setGroupsActive(false);
    dying_light::runtime::setPickupGenerationObserver(&generationChanged);
  }
  if (!initializeGroups(game)) {
    {
      ExclusiveLock effects(effectsLock);
      setGroupsActive(false);
      dying_light::runtime::setPickupGenerationObserver(nullptr);
    }
    moduleState.store(5, std::memory_order_release);
    // 复用初始化 worker 限频清理；不持 controlLock，Shutdown 会持该锁等我们退出。
    while (!shouldStop.load(std::memory_order_acquire)) {
      if (stopGroups()) {
        // Shutdown 只在等待 worker 完成后访问 claim；模块 PIN 仍保留到进程退出。
        if (processClaim) { CloseHandle(processClaim); processClaim = nullptr; }
        break;
      }
      if (shouldStop.load(std::memory_order_acquire)) break;
      Sleep(100);
    }
    return 0;
  }
  {
    ExclusiveLock effects(effectsLock);
    if (!shouldStop.load(std::memory_order_acquire)) {
      setGroupsActive(true);
      moduleState.store(2, std::memory_order_release);
    }
  }
  return 0;
}
void requestInitialization(bool eligible) noexcept {
  if (!eligible || shouldStop.load(std::memory_order_acquire) ||
      initializationRequested.exchange(true, std::memory_order_acq_rel)) return;
  ExclusiveLock control(controlLock);
  if (shouldStop.load(std::memory_order_acquire)) return;
  HMODULE pinned = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                         reinterpret_cast<LPCWSTR>(&initializeWorker), &pinned) || pinned != selfModule) {
    moduleState.store(5); return;
  }
  moduleState.store(1, std::memory_order_release);
  workerHandle = CreateThread(nullptr, 0, initializeWorker, nullptr, 0, nullptr);
  if (!workerHandle) moduleState.store(5, std::memory_order_release);
}
}
extern "C" __declspec(dllexport) void InitializeASI() noexcept {
  requestInitialization(isGameProcess());
}
extern "C" __declspec(dllexport) unsigned CustomGameplayModuleState() noexcept {
  return moduleState.load(std::memory_order_acquire);
}
extern "C" __declspec(dllexport) BOOL CustomGameplayReadDiagnostics(CustomGameplayDiagnostics* output, std::uint32_t outputBytes) noexcept {
  constexpr auto legacyPrefixBytes = offsetof(CustomGameplayDiagnostics, combatTargets);
  if (!output || outputBytes < legacyPrefixBytes) return FALSE;
  CustomGameplayDiagnostics result;
  const auto core = dying_light::runtime::hookDiagnostics();
  const auto equipment = dying_light::runtime::equipmentHookDiagnostics();
  const auto craft = dying_light::runtime::craftHookDiagnostics();
  const auto pickup = dying_light::runtime::pickupHookDiagnostics();
  const auto combat = dying_light::runtime::combatHookDiagnostics();
  const auto inventory = dying_light::runtime::inventoryHookDiagnostics();
  const auto stamina = dying_light::runtime::staminaHookDiagnostics();
  const auto volatileGrab = dying_light::runtime::volatileGrabHookDiagnostics();
  result.moduleState = moduleState.load();
  result.coreTargets = core.enabledTargets;
  result.equipmentTargets = equipment.enabledTargets;
  result.craftTargets = craft.enabledTargets;
  result.pickupTargets = pickup.enabledTargets;
  result.pickupBindingFlags = (pickup.nativeContextBound ? 1u : 0u) |
                              (pickup.enumerationBound ? 2u : 0u) |
                              (pickup.payloadFilterBound ? 4u : 0u) |
                              (pickup.fullCapacityBound ? 8u : 0u) |
                              (pickup.successReceiptBound ? 16u : 0u) |
                              (pickup.coveragePartial ? 32u : 0u);
  result.originalCalls = core.originalCalls + equipment.originalCalls + craft.originalCalls + pickup.originalCalls +
                         combat.originalCalls + inventory.originalCalls + stamina.originalCalls + volatileGrab.originalCalls;
  result.combatTargets = combat.enabledTargets;
  result.inventoryTargets = inventory.enabledTargets;
  result.completionBindingFlags = (combat.uvSuppressionBound ? 2u : 0u) |
                                  (inventory.openingAnimationBound ? 16u : 0u) | (pickup.fullBodyCapacityBound ? 32u : 0u) |
                                  (stamina.hookWired && stamina.costPathBound && stamina.debitPathBound &&
                                   stamina.availabilityPathBound && stamina.rawDrainedGateBound ? 64u : 0u);
  result.staminaTargets = stamina.enabledTargets;
  result.staminaBindingFlags = (stamina.hookWired ? 1u : 0u) | (stamina.costPathBound ? 2u : 0u) |
                               (stamina.debitPathBound ? 4u : 0u) | (stamina.availabilityPathBound ? 8u : 0u) |
                               (stamina.rawDrainedGateBound ? 16u : 0u);
  result.staminaCostDecisionOverrides = stamina.costOverrides + stamina.debitOverrides;
  result.staminaAvailabilityDecisionOverrides = stamina.availabilityOverrides + stamina.rawGateOverrides;
  result.kickPhysicsOverrides = 0;
  result.uvSuppressionOverrides = combat.uvSuppressionOverrides;
  result.equipmentExtendedRows = 0;
  result.ordinaryOpeningOverrides = inventory.animationOverrides;
  result.durabilityOverrides = core.durabilityOverrides;
  result.ropeNightRestores = core.ropeNightRestores;
  result.ammoNightSkips = core.ammoNightSkips;
  result.throwableNightSkips = core.throwableNightSkips;
  result.healthCapOverrides = core.healthCapOverrides;
  result.healthTimeOverrides = core.healthTimeOverrides;
  result.ropeCostOverrides = core.ropeCostOverrides;
  result.ropeRechargeOverrides = core.ropeRechargeOverrides;
  result.normalLightOverrides = equipment.normalGetterOverrides;
  result.uvLightOverrides = equipment.uvGetterOverrides;
  result.uvRateSynchronizations = equipment.uvRateSynchronizations;
  result.craftWaitOverrides = craft.waitOverrides;
  result.pickupSubmitted = pickup.submitted;
  result.pickupSuccessfulReceipts = pickup.successfulReceipts;
  result.pickupBonusSkipped = 0;
  result.guardRejects = core.guardRejects + equipment.guardRejects + craft.guardRejects + pickup.guardRejects +
                        combat.sourceRejects + inventory.guardRejects +
                         stamina.sourceRejects + stamina.kindRejects + stamina.staleFrameSkips + stamina.invalidValueSkips + volatileGrab.guardRejects;
  SIZE_T written = 0;
  const auto copyBytes = std::min<std::size_t>(outputBytes, sizeof(result));
  return WriteProcessMemory(GetCurrentProcess(), output, &result, copyBytes, &written) != 0 && written == copyBytes;
}

// 只在普通调用上下文使用；卸载入口仅失活，不在loader lock中等待。
extern "C" __declspec(dllexport) BOOL CustomGameplayShutdown() noexcept {
  shouldStop.store(true, std::memory_order_release);
  ExclusiveLock control(controlLock);
  {
    ExclusiveLock effects(effectsLock);
    setGroupsActive(false);
    dying_light::runtime::setPickupGenerationObserver(nullptr);
  }
  if (workerHandle && WaitForSingleObject(workerHandle, 5000) != WAIT_OBJECT_0) return FALSE;
  if (workerHandle) { CloseHandle(workerHandle); workerHandle = nullptr; }
  if (!stopGroups()) return FALSE;
  if (processClaim) { CloseHandle(processClaim); processClaim = nullptr; }
  moduleState.store(6);
  return TRUE;
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
  if (reason == DLL_PROCESS_ATTACH) {
    selfModule = module;
    DisableThreadLibraryCalls(module);
    requestInitialization(isGameProcess());
  } else if (reason == DLL_PROCESS_DETACH) {
    shouldStop.store(true);
    (void)reserved;
  }
  return TRUE;
}
