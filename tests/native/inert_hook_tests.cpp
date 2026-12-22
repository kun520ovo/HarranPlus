#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "../../src/runtime/version_guard.hpp"
#include "../../src/runtime/game_bindings.hpp"
#include "../../src/runtime/game_hooks.hpp"
#ifdef NDEBUG
#error This test requires active assertions
#endif
int wmain(int argc, wchar_t** argv) {
  using namespace dying_light::runtime;
  assert(argc == 2);
  // 仅映射真实游戏DLL字节；不调用它的入口、导入、TLS或任何游戏函数。
  HMODULE game = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
  assert(game);
  assert(validateGameIdentity(game));
  assert(validateOriginalInstructions(game));
  assert(startHooks(game, GetModuleHandleW(nullptr)));
  auto running = hookDiagnostics();
  assert(running.state == HookState::Running && running.active);
  assert(running.ownedTargets == 12 && running.enabledTargets == 12);
  assert(running.originalCalls == 0 && running.activeDetours == 0);
  setHooksActive(false);
  assert(stopHooks());
  assert(validateOriginalInstructions(game));
  auto stopped = hookDiagnostics();
  assert(stopped.ownedTargets == 0 && stopped.enabledTargets == 0 && !stopped.active);
  std::puts("Inert real-DLL hook create/enable/remove guards passed; no game code executed.");
}
