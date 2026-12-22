#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "../../src/runtime/version_guard.hpp"
#include "../../src/runtime/equipment_hooks.hpp"
#include "../../src/runtime/craft_hooks.hpp"
#ifdef NDEBUG
#error This test requires active assertions
#endif
int wmain(int argc, wchar_t** argv) {
  using namespace dying_light::runtime;
  assert(argc == 2);
  HMODULE game = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
  assert(game && validateGameIdentity(game));
  HMODULE self = GetModuleHandleW(nullptr);
  assert(startEquipmentHooks(game, self));
  auto equipment = equipmentHookDiagnostics();
  assert(equipment.active && equipment.ownedTargets == 12 && equipment.enabledTargets == 12);
  assert(equipment.originalCalls == 0);
  assert(startCraftHooks(game, self));
  auto craft = craftHookDiagnostics();
  assert(craft.active && craft.ownedTargets == 1 && craft.enabledTargets == 1);
  setCraftHooksActive(false);
  setEquipmentHooksActive(false);
  assert(stopCraftHooks());
  assert(stopEquipmentHooks());
  assert(equipmentHookDiagnostics().ownedTargets == 0);
  assert(craftHookDiagnostics().ownedTargets == 0);
  assert(validateOriginalInstructions(game));
  std::puts("Inert original-DLL equipment and craft hooks installed and restored; no game function called.");
}
