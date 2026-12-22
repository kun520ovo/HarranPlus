#include "pickup_hooks.hpp"
#include "hook_common.hpp"
#include "pickup_identity.hpp"
#include "pickup_human_guards.hpp"
#include "pickup_zombie_guards.hpp"
#include "pickup_box_guards.hpp"
#include "game_hooks.hpp"
#include "night_probe.hpp"
#include "version_guard.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>

namespace dying_light::runtime {
namespace {

#include "pickup/context.inl"
#include "pickup/targets.inl"
#include "pickup/payload.inl"
#include "pickup/transactions.inl"
#include "pickup/scanner.inl"
}  // namespace

bool startPickupHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycleBusy};
  if (g_stopRequested.load(std::memory_order_acquire)) return false;
  bool started = false;
  if (!g_startedOnce.compare_exchange_strong(started, true, std::memory_order_acq_rel)) {
    return g_state.load(std::memory_order_acquire) == PickupHookState::Running &&
           g_base.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(game) &&
           g_self.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(self);
  }
  g_state.store(PickupHookState::Starting, std::memory_order_release);
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  const auto engineModule = GetModuleHandleW(L"engine_x64_rwdi.dll");
  const auto engine = reinterpret_cast<std::uintptr_t>(engineModule);
  g_base.store(base, std::memory_order_release);
  g_self.store(reinterpret_cast<std::uintptr_t>(self), std::memory_order_release);
  g_engine.store(engine, std::memory_order_release);
  const bool identity = game != nullptr && self != nullptr && engineModule != nullptr &&
                        validateEngineIdentity(engineModule);
  g_engineIdentity.store(identity, std::memory_order_release);
  const bool contexts = identity && contextGuards(base) && humanBindings(base);
  const bool enumeration = identity && enumerationGuards(base, engine) && pickup_identity::guards(base, engine);
  const bool payload = contexts && payloadGuards(base);
  g_contextBound.store(false, std::memory_order_release);
  g_enumerationBound.store(enumeration, std::memory_order_release);
  g_payloadBound.store(payload, std::memory_order_release);
  g_receiptBound.store(false, std::memory_order_release);
  if (!identity || !contexts || !enumeration || !payload) {
    g_rejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(PickupHookState::Failed, std::memory_order_release); return false;
  }
  const bool gamePin = hook_common::pinModule(game, base + kUpdateRva, true);
  const bool enginePin = hook_common::pinModule(engineModule, engine + kGetLevelRva, true);
  const bool selfPin = hook_common::pinModule(self, reinterpret_cast<std::uintptr_t>(&startPickupHooks));
  g_gamePinned.store(gamePin, std::memory_order_release);
  g_enginePinned.store(enginePin, std::memory_order_release);
  g_selfPinned.store(selfPin, std::memory_order_release);
  if (!gamePin || !enginePin || !selfPin) {
    g_rejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(PickupHookState::Failed, std::memory_order_release); return false;
  }
  if (!hook_common::initGroupMinHook("pickup", g_lastStatus)) {
    g_state.store(PickupHookState::Failed, std::memory_order_release); return false;
  }
  void* targets[kTargetCount]{};
  void* detours[kTargetCount]{};
  for (std::size_t i = 0; i < kTargetCount; ++i) {
    std::uintptr_t address = 0;
    if (checkedAddress(base, kTargetRvas[i], address)) targets[i] = reinterpret_cast<void*>(address);
    detours[i] = detour(i);
  }
  const bool complete = hook_common::installOwned(
      "pickup", g_owned.data(), g_original.data(), targets, detours, kTargetCount,
      g_lastStatus, g_ownedCount, g_enabledCount);
  if (!complete || g_stopRequested.load(std::memory_order_acquire)) {
    const auto failure = g_lastStatus.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release);
    removeOwn();
    g_lastStatus.store(failure, std::memory_order_relaxed);
    g_state.store(PickupHookState::Failed, std::memory_order_release); return false;
  }
  g_contextBound.store(contexts, std::memory_order_release);
  g_receiptBound.store(payload && contexts &&
      g_ownedCount.load(std::memory_order_acquire) == kTargetCount &&
      g_enabledCount.load(std::memory_order_acquire) == kTargetCount, std::memory_order_release);
  g_state.store(PickupHookState::Running, std::memory_order_release);
  g_active.store(g_requestedActive.load(std::memory_order_acquire), std::memory_order_release);
  return true;
}
bool stopPickupHooks() noexcept {
  g_contextBound.store(false, std::memory_order_release);
  g_receiptBound.store(false, std::memory_order_release);
  // Passive history nodes remain in this PINned module until their original
  // object destructors zero them. No callbacks or executable references remain;
  // the control worker must not unlink a game-thread intrusive list here.
  return hook_common::stopGroupLifecycle(g_stopRequested, g_requestedActive, g_active,
                                         g_lifecycleBusy, g_state, removeOwn);
}
void setPickupHooksActive(bool enabled) noexcept {
  hook_common::setGroupActive(enabled, g_stopRequested, g_requestedActive, g_active, g_state);
}
void setPickupGenerationObserver(PickupGenerationObserver observer) noexcept {
  g_generationObserver.store(observer, std::memory_order_release);
}
PickupHookDiagnostics pickupHookDiagnostics() noexcept {
  PickupHookDiagnostics result;
  hook_common::fillCommonDiagnostics(result, g_state, active(), g_selfPinned, g_ownedCount,
                                     g_enabledCount, g_inFlight, g_lastStatus,
                                     g_originalCalls.load(std::memory_order_relaxed));
  result.gamePinned = g_gamePinned.load(std::memory_order_acquire);
  result.enginePinned = g_enginePinned.load(std::memory_order_acquire);
  result.engineIdentityVerified = g_engineIdentity.load(std::memory_order_acquire);
  result.nativeContextBound = g_contextBound.load(std::memory_order_acquire);
  result.enumerationBound = g_enumerationBound.load(std::memory_order_acquire);
  result.payloadFilterBound = g_payloadBound.load(std::memory_order_acquire);
  const bool receiptReady = g_receiptBound.load(std::memory_order_acquire);
  result.fullCapacityBound = receiptReady;
  result.successReceiptBound = receiptReady;
  result.fullBodyCapacityBound = receiptReady;
  result.recognizedDrops = g_recognized[0].load(std::memory_order_relaxed);
  result.recognizedBodies = g_recognized[1].load(std::memory_order_relaxed);
  result.recognizedContainers = g_recognized[2].load(std::memory_order_relaxed);
  result.recognizedHumanCorpses = g_recognized[3].load(std::memory_order_relaxed);
  result.recognizedBoxItems = g_recognized[4].load(std::memory_order_relaxed);
  result.recognizedComplexBoxes = g_recognized[5].load(std::memory_order_relaxed) +
                                  g_recognized[kComplexContainerAreaIndex].load(std::memory_order_relaxed);
  result.recognizedSpawners = g_recognized[kItemSpawnerIndex].load(std::memory_order_relaxed) +
                              g_recognized[kItemSpawnerRandomIndex].load(std::memory_order_relaxed);
  result.recognizedCollectables = g_recognized[kCollectableObjectIndex].load(std::memory_order_relaxed);
  result.boxOpenRequests = g_boxOpenRequests.load(std::memory_order_relaxed);
  result.boxesOpened = g_boxesOpened.load(std::memory_order_relaxed);
  result.boxOpenSkips = g_boxOpenSkips.load(std::memory_order_relaxed);
  result.searchRequests = g_searchRequests.load(std::memory_order_relaxed);
  result.searchCompletions = g_searchCompletions.load(std::memory_order_relaxed);
  result.searchGateSkips = g_searchGateSkips.load(std::memory_order_relaxed);
  result.classOrIdentitySkips = g_classSkips.load(std::memory_order_relaxed);
  result.targetStateSkips = g_stateSkips.load(std::memory_order_relaxed);
  result.payloadSkips = g_payloadSkips.load(std::memory_order_relaxed);
  result.nativeActionSkips = g_actionSkips.load(std::memory_order_relaxed);
  result.coveragePartial = true;
  result.tickCalls = g_tickCalls.load(std::memory_order_relaxed);
  result.nativeContextsBorrowed = g_borrowed.load(std::memory_order_relaxed);
  result.scans = g_scans.load(std::memory_order_relaxed);
  result.candidates = g_candidates.load(std::memory_order_relaxed);
  result.submitted = g_submitted.load(std::memory_order_relaxed);
  result.successfulReceipts = g_success.load(std::memory_order_relaxed);
  result.guardRejects = g_rejects.load(std::memory_order_relaxed);
  result.contextSkips = g_contextSkips.load(std::memory_order_relaxed);
  result.staleSkips = g_stale.load(std::memory_order_relaxed);
  result.filterSkips = g_filter.load(std::memory_order_relaxed);
  result.fullCapacitySkips = g_capacitySkips.load(std::memory_order_relaxed);
  result.duplicateSkips = g_duplicates.load(std::memory_order_relaxed);
  result.retryLimitSkips = g_retrySkips.load(std::memory_order_relaxed);
  result.timeDeferrals = g_timeDeferrals.load(std::memory_order_relaxed);
  result.overBudgetUpdates = g_overBudgetUpdates.load(std::memory_order_relaxed);
  result.lastUnconfirmedId = g_lastUnconfirmedId.load(std::memory_order_relaxed);
  result.maxWorkUs = g_maxWorkUs.load(std::memory_order_relaxed);
  result.maxUpdateReceipts = g_maxUpdateReceipts.load(std::memory_order_relaxed);
  static_assert(static_cast<std::size_t>(TickSkip::Count) == 14, "diagnostic skip names must stay in sync");
  for (std::size_t i = 0; i < result.tickSkips.size(); ++i)
    result.tickSkips[i] = g_tickSkips[i].load(std::memory_order_relaxed);
  result.acceptedTicks = g_acceptedTicks.load(std::memory_order_relaxed);
  result.acceptedDeltaUs = g_acceptedDeltaUs.load(std::memory_order_relaxed);
  result.skippedDeltaUs = g_skippedDeltaUs.load(std::memory_order_relaxed);
  result.threadHandoffs = g_threadHandoffs.load(std::memory_order_relaxed);
  result.dueRetries = g_dueRetries.load(std::memory_order_relaxed);
  result.nativeUpdateOverlaps = g_nativeUpdateOverlaps.load(std::memory_order_relaxed);
  result.deferredPauseResets = g_deferredPauseResets.load(std::memory_order_relaxed);
  result.positionSkips = g_positionSkips.load(std::memory_order_relaxed);
  result.enumerationSkips = g_enumerationSkips.load(std::memory_order_relaxed);
  result.teleportSkips = g_teleportSkips.load(std::memory_order_relaxed);
  result.distanceSkips = g_distanceSkips.load(std::memory_order_relaxed);
  result.coordinateSkips = g_coordinateSkips.load(std::memory_order_relaxed);
  result.scanIntervalLastMs = g_scanIntervalLastMs.load(std::memory_order_relaxed);
  result.scanIntervalMaxMs = g_scanIntervalMaxMs.load(std::memory_order_relaxed);
  result.unconfirmedSubmits = g_unconfirmed.load(std::memory_order_relaxed);
  result.generationChanges = g_generations.load(std::memory_order_relaxed);
  return result;
}

}  // namespace dying_light::runtime
