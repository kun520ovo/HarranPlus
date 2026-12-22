#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "../../src/runtime/diagnostics.hpp"
#ifdef NDEBUG
#error Active assertions are required
#endif
int wmain(int argc, wchar_t** argv) {
  assert(argc == 2);
  HMODULE plugin = LoadLibraryW(argv[1]);
  assert(plugin);
  using State = unsigned (*)();
  using Stop = BOOL (*)();
  using Diagnostics = BOOL (*)(CustomGameplayDiagnostics*, std::uint32_t);
  auto state = reinterpret_cast<State>(GetProcAddress(plugin, "CustomGameplayModuleState"));
  auto stop = reinterpret_cast<Stop>(GetProcAddress(plugin, "CustomGameplayShutdown"));
  auto diagnostics = reinterpret_cast<Diagnostics>(GetProcAddress(plugin, "CustomGameplayReadDiagnostics"));
  assert(state && stop && diagnostics && state() == 0);
  constexpr std::size_t legacyBytes = offsetof(CustomGameplayDiagnostics, combatTargets);
  constexpr std::size_t fullBytes = sizeof(CustomGameplayDiagnostics);
  assert(legacyBytes == 168 && fullBytes == 240);
  static_assert(offsetof(CustomGameplayDiagnostics, staminaTargets) == 216);
  assert(!diagnostics(nullptr, static_cast<std::uint32_t>(fullBytes)));
  for (const auto requested : {legacyBytes - 1, legacyBytes, std::size_t{216}, fullBytes, fullBytes + 16}) {
    alignas(CustomGameplayDiagnostics) std::array<std::uint8_t, fullBytes + 64> storage{};
    storage.fill(0xa7);
    auto* output = reinterpret_cast<CustomGameplayDiagnostics*>(storage.data() + 16);
    const bool accepted = diagnostics(output, static_cast<std::uint32_t>(requested)) != FALSE;
    assert(accepted == (requested >= legacyBytes));
    const auto copied = accepted ? (requested < fullBytes ? requested : fullBytes) : 0;
    for (std::size_t i = 0; i < 16; ++i) assert(storage[i] == 0xa7);
    for (std::size_t i = 16 + copied; i < storage.size(); ++i) assert(storage[i] == 0xa7);
    if (accepted) {
      CustomGameplayDiagnostics value{};
      std::memcpy(&value, output, copied);
      assert(value.abiVersion == 2 && value.structureBytes == fullBytes);
      assert(value.moduleState == 0 && value.originalCalls == 0);
      assert(value.coreTargets == 0 && value.equipmentTargets == 0 && value.craftTargets == 0 && value.pickupTargets == 0);
      if (copied >= 216) assert(value.combatTargets == 0 && value.inventoryTargets == 0);
      if (copied == fullBytes) assert(value.staminaTargets == 0 && value.staminaBindingFlags == 0 &&
                                     value.staminaCostDecisionOverrides == 0 && value.staminaAvailabilityDecisionOverrides == 0);
    }
  }
  assert(stop() && state() == 6);
  CustomGameplayDiagnostics stopped{};
  assert(diagnostics(&stopped, static_cast<std::uint32_t>(fullBytes)) && stopped.moduleState == 6);
  assert(stopped.originalCalls == 0);
  assert(stop());
  assert(FreeLibrary(plugin));
  std::puts("V2 real-export load/stop and legacy/full/oversized canary checks passed; no game process used.");
}
