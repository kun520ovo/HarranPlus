#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include "hook_group.hpp"

namespace dying_light::runtime {

using StaminaHookState = HookGroupState;
struct StaminaHookDiagnostics {
  StaminaHookState state = StaminaHookState::NeverStarted;
  bool active = false, selfPinned = false;
  // Wiring is static/installation evidence, not a claim of gameplay acceptance.
  bool hookWired = false, costPathBound = false, debitPathBound = false;
  bool availabilityPathBound = false, rawDrainedGateBound = false;
  std::uint32_t ownedTargets = 0, enabledTargets = 0, activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t generation = 0, epoch = 0;
  std::uint64_t originalCalls = 0, tickOriginalCalls = 0, inputOriginalCalls = 0;
  std::uint64_t costOriginalCalls = 0, debitOriginalCalls = 0, maximumOriginalCalls = 0;
  std::uint64_t costOverrides = 0, debitOverrides = 0, availabilityOverrides = 0;
  std::uint64_t rawGateComparisons = 0, rawGateOverrides = 0;
  std::uint64_t lightCostOverrides = 0, heavyCostOverrides = 0, chargedCostOverrides = 0;
  std::uint64_t sourceRejects = 0, kindRejects = 0, unknownPhaseSkips = 0;
  std::uint64_t staleFrameSkips = 0, invalidValueSkips = 0;
};

// SHA59f439..39aa only. Loader verifies full installation identity first; this
// module rechecks original entry/callsite bytes before creating its six hooks.
// No stamina value or exhausted flag is written. Throw/rope/special attacks,
// fists, UI, foreign/stale identities, Day and Unknown retain the native path.
bool startStaminaHooks(HMODULE game, HMODULE self) noexcept;
bool stopStaminaHooks() noexcept;
void setStaminaHooksActive(bool active) noexcept;
bool resetStaminaHookGeneration(std::uint64_t generation, GenerationChange change = {}) noexcept;
StaminaHookDiagnostics staminaHookDiagnostics() noexcept;

}  // namespace dying_light::runtime
