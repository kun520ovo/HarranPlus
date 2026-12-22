#include "game_hooks.hpp"
#include "hook_common.hpp"
#include "night_probe.hpp"
#include "rope_baseline.hpp"
#include "../policy/policy_core.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

#include "core/asm_stubs.inl"

namespace dying_light::runtime {
namespace {

using SkillFloat = float (__fastcall*)(void*, std::int32_t);
using RopeTransition = void (__fastcall*)(void*, std::int32_t);
using RopeUpdate = void (__fastcall*)(void*, float);
using RopeMaximum = float (__fastcall*)(void*);
using AmmoConsume = std::int32_t (__fastcall*)(void*, const void*, std::int32_t, std::int32_t);
using MainRemove = bool (__fastcall*)(void*, void*, std::int32_t);
using DurabilityOwner = float (__fastcall*)(void*, void*, float);
using MovementSelector = void (__fastcall*)(void*, void*, float*, float*);
using HealthUpdate = void (__fastcall*)(void*);
using HealthSet = void (__fastcall*)(void*, float, bool);
using HealthMaximum = float (__fastcall*)(void*, std::int32_t);

constexpr std::size_t kTargetCount = 12;
constexpr std::size_t kDebitIndex = 5;
constexpr std::size_t kMovementIndex = 6;
[[maybe_unused]] constexpr std::size_t kMovementSprintIndex = 7;
constexpr std::size_t kAggregateIndex = 8, kDurabilityIndex = 9;
constexpr std::size_t kHealthUpdateIndex = 10, kHealthSetIndex = 11;
struct HookSpec { NativeGuardSite site; std::uintptr_t rva; };
constexpr HookSpec kSpecs[] = {
  {NativeGuardSite::SkillReader, GameLayout::skillReaderRva},
  {NativeGuardSite::RopeTransition, GameLayout::ropeTransitionRva},
  {NativeGuardSite::RopeUpdate, GameLayout::ropeUpdateRva},
  {NativeGuardSite::AmmoConsume, GameLayout::ammoConsumeRva},
  {NativeGuardSite::MainRemove, GameLayout::mainRemoveRva},
  {NativeGuardSite::RopeDebit, GameLayout::ropeDebitRva},
  {NativeGuardSite::MovementSelector, GameLayout::movementSelectorRva},
  {NativeGuardSite::MovementSprintStore, GameLayout::movementSprintStoreRva},
  {NativeGuardSite::AggregateRemove, GameLayout::aggregateRemoveRva},
  {NativeGuardSite::DurabilityOwner, GameLayout::durabilityOwnerRva},
  {NativeGuardSite::HealthUpdate, GameLayout::healthUpdateRva},
  {NativeGuardSite::HealthSet, GameLayout::healthSetRva}
};
using hook_common::OwnedHook;
OwnedHook g_owned[kTargetCount]{};
std::atomic<void*> g_original[kTargetCount]{};
std::atomic<std::uintptr_t> g_moduleBase{0};
std::atomic<HookState> g_state{HookState::NeverStarted};
std::atomic<bool> g_active{false}, g_startedOnce{false}, g_selfPinned{false};
std::atomic<bool> g_requestedActive{true}, g_stopRequested{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0};
std::atomic<std::int32_t> g_lastMinHook{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_durability{0}, g_ropeNight{0}, g_ropeDay{0};
std::atomic<std::uint64_t> g_ammoNight{0}, g_guardRejects{0}, g_unknownPhase{0}, g_stockRejects{0};
std::atomic<std::uint64_t> g_throwNight{0}, g_injectorNight{0}, g_nightRemoveObserved{0};
std::atomic<std::uint32_t> g_lastNightRemoveCallerRva{0}, g_lastNightRemoveReason{0};
std::atomic<std::int32_t> g_lastNightRemoveContext{0}, g_lastNightRemoveType{-1};
std::atomic<std::uint64_t> g_healthCap{0}, g_healthTime{0}, g_healthTimeMul{0};
std::atomic<std::uint64_t> g_healthFactorSkips{0}, g_ropeCostOverrides{0}, g_ropeRecharge{0};
std::atomic<std::uint64_t> g_healthUpdates{0}, g_healthLockedWrites{0}, g_healthSynchronizations{0}, g_healthRejects{0};
std::atomic<std::uint64_t> g_generation{0};
std::atomic<float> g_observedRopeCost{0.0f};
SRWLOCK g_calibrationLock = SRWLOCK_INIT;
std::atomic<std::uint64_t> g_calibrationVersion{0};
struct RopeCalibration { std::uint64_t generation = 0, version = 0, tag = 0; float cost = 0.0f; };
RopeCalibration g_calibration;
thread_local std::uintptr_t g_updateController = 0;
std::atomic_flag g_lifecycleBusy = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT;
thread_local std::uint32_t g_callDepth = 0;
thread_local std::uint64_t g_callGeneration = 0, g_callVersion = 0;

bool modifiersEnabled() noexcept {
  return g_active.load(std::memory_order_acquire) &&
         g_requestedActive.load(std::memory_order_acquire) &&
         !g_stopRequested.load(std::memory_order_acquire) &&
         g_state.load(std::memory_order_acquire) == HookState::Running &&
         (g_callDepth == 0 ||
          (g_callGeneration == g_generation.load(std::memory_order_acquire) &&
           g_callVersion == g_calibrationVersion.load(std::memory_order_acquire)));
}

// stop 只 TryAcquireExclusive，不排队等写锁；嵌套原生调用复用最外层读锁。
struct CallScope {
  CallScope() noexcept {
    if (g_callDepth++ == 0) {
      AcquireSRWLockShared(&g_callLock);
      g_callGeneration = g_generation.load(std::memory_order_acquire);
      g_callVersion = g_calibrationVersion.load(std::memory_order_acquire);
    }
    g_inFlight.fetch_add(1, std::memory_order_relaxed);
  }
  ~CallScope() {
    g_inFlight.fetch_sub(1, std::memory_order_relaxed);
    if (--g_callDepth == 0) ReleaseSRWLockShared(&g_callLock);
  }
};

template<class Function>
Function original(std::size_t index) noexcept {
  const auto trampoline = g_original[index].load(std::memory_order_acquire);
  if (trampoline != nullptr) return reinterpret_cast<Function>(trampoline);
  // 停止后迟到的 detour 转发到已还原且 PIN 的原入口，不返回假默认值。
  return reinterpret_cast<Function>(g_moduleBase.load(std::memory_order_acquire) + kSpecs[index].rva);
}

PhaseSample currentPhase(std::uintptr_t base) noexcept {
  return sampleWorldPhase(NightBinding{base}, readSelfMemory, nullptr);
}
bool sameNight(const PhaseSample& before, std::uintptr_t base) noexcept {
  const auto after = currentPhase(base);
  return after.isReadable && after.phase == policy::WorldPhase::Night &&
         after.worldObject == before.worldObject;
}

#include "health_lock.inl"
#include "core/movement.inl"
#include "core/rope.inl"
#include "core/skill_dispatch.inl"
#include "core/consumables.inl"

bool disableOwnHooks() noexcept {
  // 先停中段，再停外层 transition，避免无外层共享锁的桥入口。
  return hook_common::disableOwned(g_owned, kTargetCount, g_lastMinHook, g_ownedCount, g_enabledCount, true, true);
}

bool removeOwnHooks() noexcept {
  if (!disableOwnHooks() || !TryAcquireSRWLockExclusive(&g_callLock)) return false;
  bool complete = true;
  for (std::size_t index = 0; index < kTargetCount; ++index) {
    auto& hook = g_owned[index];
    if (!hook.created) continue;
    // 所有 own 入口已还原，独占锁确保没有正在使用 trampoline 的 detour。
    const auto old = g_original[index].exchange(nullptr, std::memory_order_acq_rel);
    void* oldDebit = nullptr;
    if (index == kDebitIndex) {
      oldDebit = DyingLightRopeDebitTrampoline;
      DyingLightRopeDebitTrampoline = hook.target;
    }
    const auto status = MH_RemoveHook(hook.target);
    g_lastMinHook.store(status, std::memory_order_relaxed);
    if (status == MH_OK || status == MH_ERROR_NOT_CREATED) hook.created = false;
    else {
      g_original[index].store(old, std::memory_order_release);
      if (index == kDebitIndex) DyingLightRopeDebitTrampoline = oldDebit;
      complete = false;
    }
  }
  hook_common::updateCounts(g_owned, kTargetCount, g_ownedCount, g_enabledCount);
  ReleaseSRWLockExclusive(&g_callLock);
  return complete;
}

}  // namespace

bool startHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycleBusy};
  if (g_stopRequested.load(std::memory_order_acquire)) return false;
  bool wasStarted = false;
  if (!g_startedOnce.compare_exchange_strong(wasStarted, true, std::memory_order_acq_rel)) {
    return g_state.load(std::memory_order_acquire) == HookState::Running;
  }
  g_state.store(HookState::Starting, std::memory_order_release);
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  g_moduleBase.store(base, std::memory_order_release);
  bool guarded = game != nullptr && self != nullptr;
  std::size_t guardCount = 0;
  const auto guards = nativeInstructionGuards(guardCount);
  for (std::size_t index = 0; guarded && index < guardCount; ++index) {
    guarded = matchesNativeGuard(base, guards[index].site);
  }
  std::uintptr_t gameAddress = 0;
  if (!guarded || !checkedAddress(base, GameLayout::skillReaderRva, gameAddress) ||
      !hook_common::pinModule(game, gameAddress, true) ||
      !hook_common::pinModule(self, reinterpret_cast<std::uintptr_t>(&startHooks))) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(HookState::Failed, std::memory_order_release);
    return false;
  }
  g_selfPinned.store(true, std::memory_order_release);
  if (!hook_common::initGroupMinHook("core", g_lastMinHook)) {
    g_state.store(HookState::Failed, std::memory_order_release);
    return false;
  }
  void* targets[kTargetCount]{};
  for (std::size_t i = 0; i < kTargetCount; ++i) {
    std::uintptr_t address = 0;
    if (checkedAddress(base, kSpecs[i].rva, address)) targets[i] = reinterpret_cast<void*>(address);
  }
  void* const detours[kTargetCount] = {
    reinterpret_cast<void*>(&hookSkillFloat), reinterpret_cast<void*>(&hookRopeTransition),
    reinterpret_cast<void*>(&hookRopeUpdate), reinterpret_cast<void*>(&hookAmmoConsume),
    reinterpret_cast<void*>(&hookMainRemove), reinterpret_cast<void*>(&DyingLightRopeDebitStub),
    reinterpret_cast<void*>(&hookMovementSelector), reinterpret_cast<void*>(&DyingLightMovementSprintStub),
    reinterpret_cast<void*>(&hookAggregateRemove), reinterpret_cast<void*>(&hookDurabilityOwner),
    reinterpret_cast<void*>(&hookHealthUpdate), reinterpret_cast<void*>(&hookHealthSet)
  };
  DyingLightMovementSprintContinue = reinterpret_cast<void*>(base + GameLayout::movementSprintStoreRva + 5);
  bool complete = hook_common::createOwned("core", g_owned, g_original, targets, detours, kTargetCount, g_lastMinHook);
  if (complete) {
    DyingLightRopeDebitTrampoline = g_original[kDebitIndex].load(std::memory_order_acquire);
    complete = hook_common::enableOwned("core", g_owned, kTargetCount, g_lastMinHook);
  }
  hook_common::updateCounts(g_owned, kTargetCount, g_ownedCount, g_enabledCount);
  if (!complete || g_stopRequested.load(std::memory_order_acquire)) {
    const auto failure = g_lastMinHook.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release);
    removeOwnHooks();
    g_lastMinHook.store(failure, std::memory_order_relaxed);
    g_state.store(HookState::Failed, std::memory_order_release);
    return false;
  }
  g_active.store(g_requestedActive.load(std::memory_order_acquire), std::memory_order_release);
  g_state.store(HookState::Running, std::memory_order_release);
  return true;
}

bool stopHooks() noexcept {
  resetDayRegenState();
  clearCalibration();
  return hook_common::stopGroupLifecycle(g_stopRequested, g_requestedActive, g_active,
                                         g_lifecycleBusy, g_state, removeOwnHooks, false);
}

bool resetHookGeneration(std::uint64_t generation, GenerationReason reason) noexcept {
  if (generation == 0) return false;
  hook_common::ExclusiveLock lock{g_dayRegenLock};
  if (generation <= g_generation.load(std::memory_order_acquire)) return false;
  g_generation.store(generation, std::memory_order_release);
  if (reason == GenerationReason::Pause || reason == GenerationReason::Resume) {
    g_dayRegen.generation = generation;
    g_dayRegen.paused = reason == GenerationReason::Pause;
    g_dayRegen.lastTickUs = dayRegenNowUs();
  } else {
    g_dayRegen = DayRegenState{};
  }
  clearCalibration();
  return true;
}

void setHooksActive(bool active) noexcept {
  if (!active) {
    resetDayRegenState();
    clearCalibration();
  }
  hook_common::setGroupActive(active, g_stopRequested, g_requestedActive, g_active, g_state);
}

HookDiagnostics hookDiagnostics() noexcept {
  HookDiagnostics result;
  hook_common::fillCommonDiagnostics(result, g_state, modifiersEnabled(), g_selfPinned,
                                     g_ownedCount, g_enabledCount, g_inFlight, g_lastMinHook,
                                     g_originalCalls.load(std::memory_order_relaxed));
  result.durabilityOverrides = g_durability.load(std::memory_order_relaxed);
  result.ropeNightRestores = g_ropeNight.load(std::memory_order_relaxed);
  result.ropeDayClamps = g_ropeDay.load(std::memory_order_relaxed);
  result.ammoNightSkips = g_ammoNight.load(std::memory_order_relaxed);
  result.throwableNightSkips = g_throwNight.load(std::memory_order_relaxed);
  result.injectorNightSkips = g_injectorNight.load(std::memory_order_relaxed);
  result.nightRemoveObserved = g_nightRemoveObserved.load(std::memory_order_relaxed);
  result.lastNightRemoveCallerRva = g_lastNightRemoveCallerRva.load(std::memory_order_relaxed);
  result.lastNightRemoveContext = g_lastNightRemoveContext.load(std::memory_order_relaxed);
  result.lastNightRemoveType = g_lastNightRemoveType.load(std::memory_order_relaxed);
  result.lastNightRemoveReason = g_lastNightRemoveReason.load(std::memory_order_relaxed);
  result.healthCapOverrides = g_healthCap.load(std::memory_order_relaxed);
  result.healthTimeOverrides = g_healthTime.load(std::memory_order_relaxed);
  result.healthTimeMulOverrides = g_healthTimeMul.load(std::memory_order_relaxed);
  result.nightHealthUpdates = g_healthUpdates.load(std::memory_order_relaxed);
  result.nightHealthLockedWrites = g_healthLockedWrites.load(std::memory_order_relaxed);
  result.nightHealthSynchronizations = g_healthSynchronizations.load(std::memory_order_relaxed);
  result.nightHealthRejects = g_healthRejects.load(std::memory_order_relaxed);
  result.healthFactorSkips = g_healthFactorSkips.load(std::memory_order_relaxed);
  result.ropeCostOverrides = g_ropeCostOverrides.load(std::memory_order_relaxed);
  result.ropeRechargeOverrides = g_ropeRecharge.load(std::memory_order_relaxed);
  result.observedRopeCost = g_observedRopeCost.load(std::memory_order_acquire);
  result.guardRejects = g_guardRejects.load(std::memory_order_relaxed);
  result.unknownPhaseSkips = g_unknownPhase.load(std::memory_order_relaxed);
  result.stockReadRejects = g_stockRejects.load(std::memory_order_relaxed);
  return result;
}

std::uint64_t inventoryMutationEpoch() noexcept {
  return g_inventoryMutationEpoch.load(std::memory_order_acquire);
}
void notifyInventoryMutation() noexcept {
  g_inventoryMutationEpoch.fetch_add(1, std::memory_order_release);
}

}  // namespace dying_light::runtime

extern "C" float DyingLightAdjustRopeCost(void* controller, float originalCost) noexcept {
  return dying_light::runtime::adjustRopeCost(controller, originalCost);
}
extern "C" float DyingLightAdjustMovementSprint(void* controller, void* entry, float baseline) noexcept {
  return dying_light::runtime::adjustMovementSprint(controller, entry, baseline);
}

extern "C" void DyingLightSkillFloatDispatch(DyingLightSkillFrame* frame) {
  using namespace dying_light::runtime;
  CallScope scope;
  frame->trampoline = reinterpret_cast<std::uintptr_t>(original<SkillFloat>(0));
  DyingLightSkillFloatInvoke(frame);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  float baseline = 0.0f;
  std::memcpy(&baseline, &frame->xmm[0][0], sizeof(baseline));
  const float result = adjustSkillFloat(reinterpret_cast<void*>(frame->inputTable),
      static_cast<std::int32_t>(frame->inputId), frame->caller, baseline);
  std::memcpy(&frame->xmm[0][0], &result, sizeof(result));
}
