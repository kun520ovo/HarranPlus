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

using InventoryHookState = HookGroupState;
struct InventoryHookDiagnostics {
  InventoryHookState state = InventoryHookState::NeverStarted;
  bool active = false;
  bool selfPinned = false;
  bool engineIdentity = false;
  bool openingAnimationBound = false;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::uint32_t activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t ordinaryOpenScopes = 0;
  std::uint64_t animationOverrides = 0;
  std::uint64_t guardRejects = 0;
  std::uint64_t unknownWorldSkips = 0;
  bool openingAnimationActive = false;
};

// 单一worker在loader lock外启动/停止，管理本模块 5 个普通开箱动画加速 targets。
// 8 格装备栏 UI 扩展已撤回，不再 Hook MenuInventory (0x8d41c0)。
// 不改安装文件、全局时钟、输入键位或存档；所有实际对象在每次调用重读。
bool startInventoryHooks(HMODULE game, HMODULE self) noexcept;
bool stopInventoryHooks() noexcept;
void setInventoryHooksActive(bool active) noexcept;
InventoryHookDiagnostics inventoryHookDiagnostics() noexcept;

namespace inventory_detail {
// 可离线验证的原生边界契约；实际开箱加速仅在原 Action 6 作用域内生效。
float ordinaryOpeningRate(float originalRate, bool eligible) noexcept;
}  // namespace inventory_detail

}  // namespace dying_light::runtime
