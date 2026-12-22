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

using HookState = HookGroupState;
struct HookDiagnostics {
  HookState state = HookState::NeverStarted;
  bool active = false;
  bool selfPinned = false;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::uint32_t activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t durabilityOverrides = 0;
  std::uint64_t ropeNightRestores = 0;
  std::uint64_t ropeDayClamps = 0;
  std::uint64_t ammoNightSkips = 0;
  std::uint64_t throwableNightSkips = 0;
  std::uint64_t injectorNightSkips = 0;
  std::uint64_t nightRemoveObserved = 0;
  std::uint32_t lastNightRemoveCallerRva = 0;
  std::int32_t lastNightRemoveContext = 0;
  std::int32_t lastNightRemoveType = -1;
  std::uint32_t lastNightRemoveReason = 0;
  std::uint64_t healthCapOverrides = 0;
  std::uint64_t healthTimeOverrides = 0;
  std::uint64_t healthTimeMulOverrides = 0;
  std::uint64_t healthFactorSkips = 0;
  std::uint64_t ropeCostOverrides = 0;
  std::uint64_t ropeRechargeOverrides = 0;
  float observedRopeCost = 0.0f;
  std::uint64_t guardRejects = 0;
  std::uint64_t unknownPhaseSkips = 0;
  std::uint64_t stockReadRejects = 0;
  std::uint64_t nightHealthUpdates = 0;
  std::uint64_t nightHealthLockedWrites = 0;
  std::uint64_t nightHealthSynchronizations = 0;
  std::uint64_t nightHealthRejects = 0;
};

// root 先执行 version_guard 的 SHA/原字节核验，再从单次 worker 同步调用。
// 本模块再次校验 own targets；self PIN 到进程退出，避免迟到 detour/动态卸载竞态。
bool startHooks(HMODULE game, HMODULE self) noexcept;
// loader lock 外调用；false 表示在途调用/清理尚未完成，可由控制 worker 稍后重试。
bool stopHooks() noexcept;
// detach 可只置 false，不等待、不操作 MinHook；无菜单或倍率配置。
void setHooksActive(bool active) noexcept;
// root 对读档/切图/重生/暂停恢复显式换代，清空标量成本校准。
bool resetHookGeneration(std::uint64_t generation, GenerationReason reason = GenerationReason::Session) noexcept;
// 独立原子字段快照，仅作诊断，不代表原子游戏帧或实际玩法验收。
HookDiagnostics hookDiagnostics() noexcept;
// O(1) 背包/弹药变更纪元：供自动拾取在满包退避时零开销感知物品移除、消耗或入包。
std::uint64_t inventoryMutationEpoch() noexcept;
void notifyInventoryMutation() noexcept;

}  // namespace dying_light::runtime

extern "C" {
  extern void* DyingLightRopeDebitTrampoline;
  void DyingLightRopeDebitStub();
  float DyingLightAdjustRopeCost(void* controller, float originalCost) noexcept;
}
