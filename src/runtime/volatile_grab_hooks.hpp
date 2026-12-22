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
using VolatileGrabHookState = HookGroupState;
struct VolatileGrabHookDiagnostics {
  VolatileGrabHookState state = VolatileGrabHookState::NeverStarted;
  bool active = false, selfPinned = false;
  std::uint32_t ownedTargets = 0, enabledTargets = 0, activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0, guardRejects = 0;
  std::uint64_t decisions = 0, allowed = 0, blocked = 0;
  std::uint64_t nativeAccepted=0, nativeDenied=0;
  std::uint64_t otherLocalRequests=0, otherLocalNativeAccepted=0;
  std::uint64_t otherDecisions=0, otherAllowed=0, otherBlocked=0, cooldownBlocked=0;
  std::uint64_t sharedComparisons=0, sharedPassed=0, sharedDenied=0, volatileComparisons=0;
  float lastSharedChance=0, lastSharedSample=0;
};
bool startVolatileGrabHooks(HMODULE game, HMODULE self) noexcept;
bool stopVolatileGrabHooks() noexcept;
void setVolatileGrabHooksActive(bool active) noexcept;
bool resetVolatileGrabHookGeneration(std::uint64_t generation, GenerationChange change = {}) noexcept;
VolatileGrabHookDiagnostics volatileGrabHookDiagnostics() noexcept;
} // namespace dying_light::runtime
