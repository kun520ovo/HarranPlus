#include "craft_hooks.hpp"
#include "hook_common.hpp"
#include <atomic>
#include <cmath>

namespace dying_light::runtime {
namespace {
using namespace hook_common;
static_assert(sizeof(std::uintptr_t) == 8, "verified craft binding is Win64 only");
using CraftBegin = void (__fastcall*)(void*, void*, void*, void*);
constexpr std::uintptr_t kBeginRva = addresses::game::craft::kBeginRva;
constexpr std::uintptr_t kCallerRva = addresses::game::craft::kCallerRva;
constexpr std::uintptr_t kReturnRva = addresses::game::craft::kReturnRva;
constexpr std::uintptr_t kMenuVptrRva = addresses::game::craft::kMenuVptrRva;
constexpr std::uintptr_t kProgressOffset = addresses::game::craft::kProgressOffset;
constexpr std::uintptr_t kCountdownOffset = addresses::game::craft::kCountdownOffset;
constexpr std::uint8_t kBeginBytes[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18};
constexpr std::uint8_t kCallerBytes[] = {0xe8,0xad,0x5e,0x00,0x00};
constexpr std::uint8_t kProgressAddressBytes[] = {0x48,0x8d,0x8e,0x60,0x07,0x00,0x00};
constexpr std::uint8_t kCountdownStoreBytes[] = {0xc7,0x47,0x3c,0x00,0x00,0x00,0x40};
constexpr std::uint8_t kUpdateBytes[] = {0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x8b,0xd9,0x0f,0x29,0x74,0x24,0x40};
constexpr ByteSite kDepSites[] = {
  {kCallerRva, kCallerBytes, sizeof(kCallerBytes)},
  {addresses::game::craft::kProgressAddressRva, kProgressAddressBytes, sizeof(kProgressAddressBytes)},
  {addresses::game::craft::kCountdownStoreRva, kCountdownStoreBytes, sizeof(kCountdownStoreBytes)},
  {addresses::game::craft::kUpdateRva, kUpdateBytes, sizeof(kUpdateBytes)},
};
constexpr SlotSite kMenuSlots[] = {
  {kMenuVptrRva, 0x00, 0x13488fe}, {kMenuVptrRva, 0x08, 0x847250},
  {kMenuVptrRva, 0x10, 0x846dc0},  {kMenuVptrRva, 0x18, 0x846dd0},
};

OwnedHook g_owned;
std::atomic<void*> g_original{nullptr};
std::atomic<std::uintptr_t> g_base{0}, g_self{0};
std::atomic<CraftHookState> g_state{CraftHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requestedActive{true}, g_stopRequested{false};
std::atomic<bool> g_startedOnce{false}, g_selfPinned{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_overrides{0}, g_rejects{0};
std::atomic_flag g_lifecycleBusy = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT;
thread_local std::uint32_t g_callDepth = 0;

struct CallScope : CallGuard { CallScope() noexcept : CallGuard(g_callLock, g_inFlight, g_callDepth) {} };

bool active() noexcept {
  return isGroupActive(g_active, g_requestedActive, g_stopRequested, g_state);
}
bool dependencyGuards(std::uintptr_t base) noexcept {
  return bytesMatchAll(base, kDepSites) && slotMatchAll(base, kMenuSlots);
}
bool sameMenu(std::uintptr_t base, std::uintptr_t progress, std::uintptr_t menu,
              std::uintptr_t recipe, std::uintptr_t optionalBase) noexcept {
  std::uintptr_t currentRecipe = 0, currentBase = 0;
  return vptrMatch(menu, base, kMenuVptrRva) &&
         readField(progress, 0x40, currentRecipe) && currentRecipe == recipe &&
         readField(progress, 0x48, currentBase) && currentBase == optionalBase;
}
CraftBegin originalBegin() noexcept {
  const auto saved = g_original.load(std::memory_order_acquire);
  return reinterpret_cast<CraftBegin>(saved ? saved : reinterpret_cast<void*>(g_base.load(std::memory_order_acquire) + kBeginRva));
}
__declspec(noinline) void __fastcall hookBegin(void* progressObject, void* recipeObject,
                                               void* optionalBaseObject, void* displayTtl) noexcept {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope scope;
  originalBegin()(progressObject, recipeObject, optionalBaseObject, displayTtl);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (!active()) return;
  const auto base = g_base.load(std::memory_order_acquire);
  const auto progress = reinterpret_cast<std::uintptr_t>(progressObject);
  std::uintptr_t expectedCaller = 0;
  if (!checkedAddress(base, kReturnRva, expectedCaller) || caller != expectedCaller) return;
  if (progress < kProgressOffset || recipeObject == nullptr) {
    g_rejects.fetch_add(1, std::memory_order_relaxed); return;
  }
  const auto menu = progress - kProgressOffset;
  const auto recipe = reinterpret_cast<std::uintptr_t>(recipeObject);
  const auto optionalBase = reinterpret_cast<std::uintptr_t>(optionalBaseObject);
  float remaining = 0.0f;
  if (!sameMenu(base, progress, menu, recipe, optionalBase) ||
      !readField(progress, kCountdownOffset, remaining) || !std::isfinite(remaining) || remaining < 0.0f ||
      !active()) {
    g_rejects.fetch_add(1, std::memory_order_relaxed); return;
  }
  if (remaining == 0.0f) return;
  std::uintptr_t address = 0;
  const float zero = 0.0f;
  if (checkedAddress(progress, kCountdownOffset, address) && writeSelfMemory(address, &zero, sizeof(zero))) {
    g_overrides.fetch_add(1, std::memory_order_relaxed);
  } else g_rejects.fetch_add(1, std::memory_order_relaxed);
}
bool removeOwn() noexcept {
  return removeGroupOwned(&g_owned, &g_original, 1, g_callLock, g_inFlight, g_lastStatus,
                          g_ownedCount, g_enabledCount);
}
}  // namespace

bool startCraftHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(g_lifecycleBusy);
  if (g_stopRequested.load(std::memory_order_acquire)) return false;
  bool started = false;
  if (!g_startedOnce.compare_exchange_strong(started, true, std::memory_order_acq_rel)) {
    return g_state.load(std::memory_order_acquire) == CraftHookState::Running &&
           g_base.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(game) &&
           g_self.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(self);
  }
  g_state.store(CraftHookState::Starting, std::memory_order_release);
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  g_base.store(base, std::memory_order_release);
  g_self.store(reinterpret_cast<std::uintptr_t>(self), std::memory_order_release);
  std::uintptr_t target = 0;
  if (!game || !self || !bytesMatch(base, kBeginRva, kBeginBytes) || !dependencyGuards(base) ||
      !checkedAddress(base, kBeginRva, target) || !pinModule(game, target, true) ||
      !pinModule(self, reinterpret_cast<std::uintptr_t>(&startCraftHooks))) {
    g_rejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(CraftHookState::Failed, std::memory_order_release); return false;
  }
  g_selfPinned.store(true, std::memory_order_release);
  if (!initGroupMinHook("craft", g_lastStatus)) {
    g_state.store(CraftHookState::Failed, std::memory_order_release); return false;
  }
  void* targets[] = {reinterpret_cast<void*>(target)};
  void* detours[] = {reinterpret_cast<void*>(&hookBegin)};
  const bool complete = installOwned("craft", &g_owned, &g_original, targets, detours, 1,
                                     g_lastStatus, g_ownedCount, g_enabledCount);
  if (!complete || g_stopRequested.load(std::memory_order_acquire)) {
    const auto failure = g_lastStatus.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release);
    removeOwn();
    g_lastStatus.store(failure, std::memory_order_relaxed);
    g_state.store(CraftHookState::Failed, std::memory_order_release); return false;
  }
  g_state.store(CraftHookState::Running, std::memory_order_release);
  g_active.store(g_requestedActive.load(std::memory_order_acquire), std::memory_order_release);
  return true;
}
bool stopCraftHooks() noexcept {
  return stopGroupLifecycle(g_stopRequested, g_requestedActive, g_active, g_lifecycleBusy,
                            g_state, removeOwn);
}
void setCraftHooksActive(bool enabled) noexcept {
  setGroupActive(enabled, g_stopRequested, g_requestedActive, g_active, g_state);
}
CraftHookDiagnostics craftHookDiagnostics() noexcept {
  CraftHookDiagnostics r;
  fillCommonDiagnostics(r, g_state, active(), g_selfPinned, g_ownedCount, g_enabledCount,
                        g_inFlight, g_lastStatus, g_originalCalls.load(std::memory_order_relaxed));
  r.waitOverrides = g_overrides.load(std::memory_order_relaxed);
  r.guardRejects = g_rejects.load(std::memory_order_relaxed);
  return r;
}
}  // namespace dying_light::runtime
