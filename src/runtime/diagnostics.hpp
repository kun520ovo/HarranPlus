#pragma once
#include <cstdint>
// 仅诊断 ABI；不暴露倍率配置，不把模块装载状态当作玩法已验收。
struct CustomGameplayDiagnostics {
  std::uint32_t abiVersion = 2;
  std::uint32_t structureBytes = sizeof(CustomGameplayDiagnostics);
  std::uint32_t moduleState = 0;
  std::uint32_t coreTargets = 0;
  std::uint32_t equipmentTargets = 0;
  std::uint32_t craftTargets = 0;
  std::uint32_t pickupTargets = 0;
  std::uint32_t pickupBindingFlags = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t durabilityOverrides = 0;
  std::uint64_t ropeNightRestores = 0;
  std::uint64_t ammoNightSkips = 0;
  std::uint64_t throwableNightSkips = 0;
  std::uint64_t healthCapOverrides = 0;
  std::uint64_t healthTimeOverrides = 0;
  std::uint64_t ropeCostOverrides = 0;
  std::uint64_t ropeRechargeOverrides = 0;
  std::uint64_t normalLightOverrides = 0;
  std::uint64_t uvLightOverrides = 0;
  std::uint64_t uvRateSynchronizations = 0;
  std::uint64_t craftWaitOverrides = 0;
  std::uint64_t pickupSubmitted = 0;
  std::uint64_t pickupSuccessfulReceipts = 0;
  std::uint64_t pickupBonusSkipped = 0;
  std::uint64_t guardRejects = 0;
  // 新字段只追加；旧v1调用者仍可读取原前缀，structureBytes注明完整大小。
  std::uint32_t combatTargets = 0;
  std::uint32_t inventoryTargets = 0;
  std::uint32_t completionBindingFlags = 0;
  std::uint32_t reserved = 0;
  std::uint64_t kickPhysicsOverrides = 0;
  std::uint64_t uvSuppressionOverrides = 0;
  std::uint64_t equipmentExtendedRows = 0;
  std::uint64_t ordinaryOpeningOverrides = 0;
  // v2 original full216-byte prefix retained; new tail is advertised by structureBytes.
  std::uint32_t staminaTargets = 0;
  std::uint32_t staminaBindingFlags = 0;
  // Decision counters, not gameplay hits; cost/debit and maximum/raw-gate are distinct.
  std::uint64_t staminaCostDecisionOverrides = 0;
  std::uint64_t staminaAvailabilityDecisionOverrides = 0;
};
