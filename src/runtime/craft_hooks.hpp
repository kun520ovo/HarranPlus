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

using CraftHookState = HookGroupState;
struct CraftHookDiagnostics {
  CraftHookState state = CraftHookState::NeverStarted;
  bool active = false;
  bool selfPinned = false;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::uint32_t activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t waitOverrides = 0;
  std::uint64_t guardRejects = 0;
};

// root 先核验 SHA59f439..39aa；这里再核验唯一 Begin 入口和菜单/caller 依赖。
// self/game PIN 到进程退出；loader lock 外启动/清理，不共享全局 hook 队列。
bool startCraftHooks(HMODULE game, HMODULE self) noexcept;
// false 表示自有 hook 或在途调用尚未清理完，控制 worker 可稍后重试。
bool stopCraftHooks() noexcept;
void setCraftHooksActive(bool active) noexcept;
CraftHookDiagnostics craftHookDiagnostics() noexcept;

}  // namespace dying_light::runtime
