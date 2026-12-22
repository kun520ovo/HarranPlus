#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include "game_bindings.hpp"
namespace dying_light::runtime {
using BaselineRead = bool (*)(void*, std::uintptr_t, void*, std::size_t) noexcept;
struct SkillBaselineView {
  std::uintptr_t nameRoot = 0;
  std::uintptr_t learnedRoot = 0;
  float currentRopeBase = 3.0f;
  float currentRopeAdd = 0.0f;
  float currentRopeMultiplier = 0.0f;
  float currentRopeEffective = 3.0f;
};
// 读取真正的名称索引和已学等级；不通过相关buff猜测Ultimate是否拥有。
std::optional<float> originalRopeMaximum(const SkillBaselineView&, BaselineRead, void*) noexcept;
struct RopeBaselineSnapshot {
  SelectedSkillSnapshot selected;
  std::uintptr_t state = 0, table = 0, entries = 0, entry = 0, stateVptr = 0;
  std::uintptr_t localStateVptr = 0, globalStateVptr = 0;
  std::uintptr_t nameRoot = 0, learnedRoot = 0, predicate = 0, playerVptr = 0;
  std::uint8_t selectorFlag = 0;
  bool localStateSelected = false;
  SkillBaselineView view{};
  float originalMaximum = 0.0f;
};
// 按原flag/v9c8常量leaf选择local/global，且必须匹配原93实际传入表；不猜状态值等价。
std::optional<RopeBaselineSnapshot> readRopeBaselineSnapshot(std::uintptr_t moduleBase, std::uintptr_t player,
    std::uintptr_t actualTable, BaselineRead read, void* context) noexcept;
bool sameRopeBaseline(const RopeBaselineSnapshot&, const RopeBaselineSnapshot&) noexcept;
std::optional<RopeBaselineSnapshot> freshRopeBaselineSnapshot(std::uintptr_t moduleBase, std::uintptr_t player,
    std::uintptr_t actualTable) noexcept;
std::optional<float> freshOriginalRopeMaximum(std::uintptr_t moduleBase, std::uintptr_t player,
                                            std::uintptr_t actualTable) noexcept;
std::optional<float> calibratedRopeRecharge(float actualNewMaximum, float originalCost,
                                          float originalMaximum) noexcept;
}
