#pragma once
#include <cstddef>
#include <cstdint>
#include "addresses.hpp"
#include "../policy/policy_core.hpp"

namespace dying_light::runtime {
using ReadMemory = bool (*)(void*, std::uintptr_t, void*, std::size_t) noexcept;
struct NightBinding {
  std::uintptr_t moduleBase = 0;
  std::uintptr_t globalPointerRva = addresses::game::world::kGlobalPointerRva;
  std::uintptr_t expectedVtableRva = addresses::game::world::kExpectedVtableRva;
  std::uintptr_t phaseOffset = addresses::game::world::kPhaseOffset;
};
struct PhaseSample {
  policy::WorldPhase phase = policy::WorldPhase::Unknown;
  std::uintptr_t worldObject = 0;
  std::uint32_t rawPhase = 8;
  float dayTime = -1.0f;
  bool isReadable = false;
};
// 每次重读当前世界指针；不跨读档保留对象，不用电脑时钟猜测昼夜。
PhaseSample sampleWorldPhase(const NightBinding&, ReadMemory, void*) noexcept;
bool readLocalMemory(void*, std::uintptr_t, void*, std::size_t) noexcept;
}
