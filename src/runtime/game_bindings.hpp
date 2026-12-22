#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include "addresses.hpp"

namespace dying_light::runtime {

// 仅当前 SHA59f439..39aa 静态核验的 RVA/字段；引用 addresses.hpp 权威常量。
struct GameLayout final {
  static constexpr std::uintptr_t localRootRva = addresses::game::player::kLocalRootRva;
  static constexpr std::uintptr_t playerVtableRva = addresses::game::player::kVtableRva;
  static constexpr std::uintptr_t walletVtableRva = addresses::game::player::kWalletVtableRva;
  static constexpr std::uintptr_t inventoryVtableRva = addresses::game::player::kInventoryVtableRva;
  static constexpr std::uintptr_t playerInventoryOffset = addresses::game::player::kInventoryOffset;
  static constexpr std::uintptr_t inventoryWalletsOffset = addresses::game::player::kInventoryWalletsOff;
  static constexpr std::uint32_t ammoWalletIndex = 1;
  static constexpr std::uint32_t mainWalletIndex = 4;
  static constexpr std::uintptr_t ropeVtableRva = addresses::game::core::kRopeVtableRva;
  static constexpr std::uintptr_t skillReaderRva = addresses::game::core::kSkillReaderRva;
  static constexpr std::uintptr_t movementSelectorRva = addresses::game::core::kMovementSelectorRva;
  static constexpr std::uintptr_t movementCallerReturnRva = addresses::game::core::kMovementCallerRetRva;
  static constexpr std::uintptr_t movementStrafeReturnRva = addresses::game::core::kMovementStrafeRetRva;
  static constexpr std::uintptr_t movementForwardBackwardReturnRva = addresses::game::core::kMovementFwdBackRetRva;
  static constexpr std::uintptr_t movementSprintStoreRva = addresses::game::core::kMovementSprintStoreRva;
  static constexpr std::uintptr_t movementVtableRva = addresses::game::core::kMovementVtableRva;
  static constexpr std::uintptr_t ropeTransitionRva = addresses::game::core::kRopeTransitionRva;
  static constexpr std::uintptr_t ropeUpdateRva = addresses::game::core::kRopeUpdateRva;
  static constexpr std::uintptr_t ropeMaximumRva = addresses::game::core::kRopeMaximumRva;
  static constexpr std::uintptr_t ammoConsumeRva = addresses::game::core::kAmmoConsumeRva;
  static constexpr std::uintptr_t ropeDebitRva = addresses::game::core::kRopeDebitRva;
  static constexpr std::uintptr_t ropeRechargeReturnRva = addresses::game::core::kRopeRechargeReturnRva;
  static constexpr std::uintptr_t mainRemoveRva = addresses::game::core::kMainRemoveRva;
  static constexpr std::uintptr_t mainVtableRva = addresses::game::player::kMainWalletVtableRva;
  static constexpr std::uintptr_t proxyVtableRva = addresses::game::player::kProxyVtableRva;
  static constexpr std::uintptr_t presetGetterRva = addresses::game::player::kPresetGetterRva;
  static constexpr std::uintptr_t healthCapReturnRva = addresses::game::core::kHealthCapReturnRva;
  static constexpr std::uintptr_t healthTimeReturnRva = addresses::game::core::kHealthTimeReturnRva;
  static constexpr std::uintptr_t healthTimeMulReturnRva = addresses::game::core::kHealthTimeMulReturnRva;
  static constexpr std::uintptr_t durabilityReturnRva = addresses::game::core::kDurabilityReturnRva;
  static constexpr std::uintptr_t durabilityOwnerRva = addresses::game::core::kDurabilityOwnerRva;
  static constexpr std::uintptr_t aggregateRemoveRva = addresses::game::core::kAggregateRemoveRva;
  static constexpr std::uintptr_t aggregateChildReturnRva = addresses::game::core::kAggregateChildRetRva;
  static constexpr std::uintptr_t healthUpdateRva = addresses::game::core::kHealthUpdateRva;
  static constexpr std::uintptr_t healthSetRva = addresses::game::core::kHealthSetRva;
  static constexpr std::uintptr_t healthMaximumRva = addresses::game::core::kHealthMaximumRva;
  static constexpr std::uintptr_t healthVariableVtableRva = addresses::game::core::kHealthVarVtableRva;
  static constexpr std::uintptr_t healthVariableOffset = addresses::game::player::kHealthVariableOffset;
  static constexpr std::uintptr_t ammoReturnOneRva = addresses::game::core::kAmmoReturnOneRva;
  static constexpr std::uintptr_t ammoReturnTwoRva = addresses::game::core::kAmmoReturnTwoRva;
  static constexpr std::uintptr_t walletRowsOffset = addresses::game::player::kWalletRowsOffset;
  static constexpr std::uintptr_t walletRowCountOffset = addresses::game::player::kWalletRowCountOffset;
  static constexpr std::size_t walletRowStride = 16;
  static constexpr std::uint32_t maximumWalletRows = 4096;
  static constexpr std::uintptr_t ropeEnergyOffset = 0x40;
  static constexpr std::uintptr_t ropeDrainedOffset = 0x44;
};

enum class NativeGuardSite {
  SkillReader, RopeTransition, RopeUpdate, AmmoConsume, RopeMaximum,
  LocalPlayerAnchor, RopeOwnerGetter, DurabilityCaller, AmmoCallerOne, AmmoCallerTwo,
  HealthCapCaller, HealthTimeCaller, HealthTimeMulCaller, HealthCapSentinel,
  PresetGetter, PresetSource, RopeRechargeCaller, RopeDebit, MainRemove,
  MainRemoveWrapper, ThrowCallerOne, ThrowCallerTwo, ThrowCallerThree, ThrowCallerFour,
  InjectorCaller, RawItemType, ProxyItemType, MovementSelector, MovementCaller,
  MovementStrafe, MovementForwardBackward, MovementSprintStore, MovementSprintSource,
  MovementCarryEmpty, DurabilityOwner, AggregateRemove, AggregateChild,
  HealthUpdate, HealthSet, HealthMaximum, HealthCurrent, HealthDead,
  HealthForcedDeathCall, HealthForcedStateCall, RopeNameLookup, RopeLevelPredicate
};
struct NativeInstructionGuard {
  NativeGuardSite site;
  std::uintptr_t rva;
  const std::uint8_t* bytes;
  std::size_t length;
};
const NativeInstructionGuard* nativeInstructionGuards(std::size_t& count) noexcept;
bool matchesNativeGuard(std::uintptr_t moduleBase, NativeGuardSite site) noexcept;

bool checkedAddress(std::uintptr_t base, std::uintptr_t offset,
                     std::uintptr_t& result) noexcept;
bool readSelfMemory(void*, std::uintptr_t address, void* result,
                     std::size_t count) noexcept;
bool writeSelfMemory(std::uintptr_t address, const void* value,
                      std::size_t count) noexcept;

// 每次完整自读且复核；不缓存对象、不给默认表或旧玩家兜底。
std::optional<std::uintptr_t> freshLocalPlayer(std::uintptr_t moduleBase) noexcept;
std::optional<std::uintptr_t> freshInventoryAggregate(std::uintptr_t moduleBase,
                                                     std::uintptr_t player) noexcept;
std::optional<std::uintptr_t> freshSkillTable(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept;
// Native selection is flag50 != 0 && v9C8 == false -> global; otherwise local.
// A missing local state is NOT a selector. Unknown predicate code fails closed.
// This snapshot proves the selected data chain, not ownership of a consumer.
using SkillStateRead = bool (*)(void*, std::uintptr_t, void*, std::size_t) noexcept;
struct SelectedSkillSnapshot {
  std::uintptr_t player = 0, playerVptr = 0, predicate = 0;
  std::uintptr_t state = 0, stateVptr = 0, table = 0, entries = 0;
  std::uint8_t selectorFlag = 0, predicateResult = 0;
  bool localStateSelected = false;
};
bool sameSelectedSkillSnapshot(const SelectedSkillSnapshot&, const SelectedSkillSnapshot&) noexcept;
std::optional<SelectedSkillSnapshot> readSelectedSkillSnapshot(std::uintptr_t moduleBase,
    std::uintptr_t player, SkillStateRead read, void* context) noexcept;
std::optional<SelectedSkillSnapshot> freshSelectedSkillSnapshot(std::uintptr_t moduleBase,
    std::uintptr_t player) noexcept;
std::optional<std::uintptr_t> freshSelectedSkillTable(std::uintptr_t moduleBase,
    std::uintptr_t player) noexcept;
std::optional<std::uintptr_t> freshAmmoWallet(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept;
bool isReadableSkillValue(std::uintptr_t table, std::int32_t id) noexcept;
bool isFreshLocalRope(std::uintptr_t moduleBase, std::uintptr_t controller) noexcept;
std::optional<float> freshHealthRegenerationFactor(std::uintptr_t moduleBase) noexcept;
std::optional<std::uintptr_t> freshMainWallet(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept;
std::optional<std::int32_t> freshRecordItemType(std::uintptr_t moduleBase,
                                               std::uintptr_t record) noexcept;
bool isFreshMainRecord(std::uintptr_t moduleBase, std::uintptr_t wallet,
                        std::uintptr_t record) noexcept;

struct AmmoStock {
  std::uint32_t key = 0;
  std::int32_t count = 0;
  std::uintptr_t rowAddress = 0;
  std::uintptr_t item = 0;
};
// 只读已存在 key 的 uint32；row+4 为库存，row+8 为原生物品指针，不猜其余布局。
std::optional<AmmoStock> freshAmmoStock(std::uintptr_t moduleBase,
                                       std::uintptr_t wallet,
                                       const void* existingKey) noexcept;

}  // namespace dying_light::runtime
