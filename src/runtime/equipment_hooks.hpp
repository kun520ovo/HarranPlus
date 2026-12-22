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

using EquipmentHookState = HookGroupState;
struct EquipmentHookDiagnostics {
  EquipmentHookState state = EquipmentHookState::NeverStarted;
  bool active = false;
  bool selfPinned = false;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::uint32_t activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t normalGetterOverrides = 0;
  std::uint64_t uvGetterOverrides = 0;
  std::uint64_t uvRateSynchronizations = 0;
  std::uint64_t uvRateRestorations = 0;
  std::uint64_t guardRejects = 0;
  std::uint64_t unknownPhaseSkips = 0;
};

// root 先核验 SHA59f439..39aa；自有 targets/依赖字节及 vslots 在内部再次验证。
// 每次 EqpUpdate 的 TLS 限定 fresh local owner，不改共享 ItemDesc 或当前电量。
bool startEquipmentHooks(HMODULE game, HMODULE self) noexcept;
// loader lock 外清理；false 表示在途调用/自有清理尚未完成，可由 worker 重试。
bool stopEquipmentHooks() noexcept;
void setEquipmentHooksActive(bool active) noexcept;
EquipmentHookDiagnostics equipmentHookDiagnostics() noexcept;

}  // namespace dying_light::runtime
