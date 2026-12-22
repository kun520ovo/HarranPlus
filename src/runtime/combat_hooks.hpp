#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cmath>
#include "hook_group.hpp"

namespace dying_light::runtime {
using CombatHookState = HookGroupState;
struct CombatHookDiagnostics {
  CombatHookState state = CombatHookState::NeverStarted;
  bool active = false, selfPinned = false, uvSuppressionBound = false;
  std::uint32_t ownedTargets = 0, enabledTargets = 0, activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0, uvSuppressionOverrides = 0;
  std::uint64_t sourceRejects = 0, unknownPhaseSkips = 0;
  bool uvHookWired = false;
  bool uvReceiptObserved = false;
  std::uint64_t uvIngressCalls = 0, uvAcceptedReceipts = 0, uvNoReceipt = 0;
  std::uint64_t uvSpeciesRejects = 0, uvStaleReceipts = 0;
  std::uint64_t uvNativeAcceptedWrites = 0, uvHitCalls = 0;
};

namespace combat {
// Fixed latest-plan decision: knockback enhancement is cancelled, not postponed.
inline constexpr bool nightKickKnockbackCancelled = true;
// 原 F28 的有限有效窗口是 duration + 0.5；只在原受理回执成立时扩展整个窗口。
inline bool uvExpiry(bool originalResult, float elapsed, float duration, bool night,
                     bool localAcceptedUv, bool volatileVictim) noexcept {
  if (originalResult || !night || !localAcceptedUv || !volatileVictim ||
      !std::isfinite(elapsed) || !std::isfinite(duration) || elapsed < 0.0f) return originalResult;
  const float originalWindow = duration + 0.5f;
  const float extendedWindow = originalWindow * 1.25f;
  if (!std::isfinite(originalWindow) || originalWindow <= 0.0f ||
      !std::isfinite(extendedWindow) || extendedWindow <= 0.0f) return originalResult;
  return elapsed >= originalWindow && elapsed < extendedWindow;
}
}

// 只绑定真实UV原受理；击退增强已取消，不安装任何踢击 Hook。
// 原判定/抗性/clamp/重置保留，uvReceiptObserved不由装卸或pure测试冒充。
// Loader 在外层先验证原安装 SHA59f439..39aa，模块再次逐条核对 own targets 字节。
bool startCombatHooks(HMODULE game, HMODULE self) noexcept;
bool stopCombatHooks() noexcept;
void setCombatHooksActive(bool active) noexcept;
bool resetCombatHookGeneration(std::uint64_t generation, GenerationChange change = {}) noexcept;
CombatHookDiagnostics combatHookDiagnostics() noexcept;
}  // namespace dying_light::runtime
