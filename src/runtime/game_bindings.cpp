#include "game_bindings.hpp"
#include "core_guard_bytes.hpp"
#include "pickup_reads.hpp"
#include "health_lock_guards.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace dying_light::runtime {
namespace {

static_assert(sizeof(std::uintptr_t) == 8, "verified binding is Win64 only");
using core_guards::kSkillReader;
using core_guards::kRopeTransition;
using core_guards::kRopeUpdate;
using core_guards::kAmmoConsume;
using core_guards::kRopeMaximum;
using core_guards::kLocalPlayerAnchor;
constexpr std::uint8_t kRopeOwnerGetter[] = {0x48,0x8b,0x41,0x08,0xc3};
// ID252/324 两条分支、同一 float call 和返回后的 XMM0 消费。
constexpr std::uint8_t kDurabilityCaller[] = {
  0xba,0xfc,0x00,0x00,0x00,0xeb,0x05,0xba,0x44,0x01,0x00,0x00,0x48,0x8b,0xce,
  0xe8,0xe1,0xf9,0x09,0x00,0x44,0x0f,0x28,0xc0
};
constexpr std::uint8_t kDurabilityOwner[] = {
  0x48,0x89,0x5c,0x24,0x10,0x56,0x48,0x83,0xec,0x50,0x48,0x8d,0x5a,0x18,
  0x0f,0x29,0x74,0x24,0x40,0x0f,0x28,0xf2,0x48,0x8b,0xf1
};
constexpr std::uint8_t kAggregateRemove[] = {
  0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,
  0x57,0x48,0x83,0xec,0x20,0x41,0x8b,0xf0,0x48,0x8d,0x79,0x40,0x48,0x8b,0xea,0x33,0xdb
};
constexpr std::uint8_t kAggregateChild[] = {
  0x48,0x8b,0x0f,0x48,0x85,0xc9,0x74,0x10,0x48,0x8b,0x01,0x44,0x8b,0xc6,0x48,0x8b,0xd5,
  0xff,0x50,0x48,0x84,0xc0,0x75,0x22
};
// 两个实际武器 caller：amount=1、context=-1，返回后均覆盖/不读 EAX。
constexpr std::uint8_t kAmmoCallerOne[] = {
  0x41,0xb9,0xff,0xff,0xff,0xff,0x48,0x8d,0x54,0x24,0x60,0x45,0x8d,0x41,0x02,
  0xe8,0x76,0x78,0xf3,0xff,0x48,0x8b,0xcb
};
constexpr std::uint8_t kAmmoCallerTwo[] = {
  0x41,0xb9,0xff,0xff,0xff,0xff,0x48,0x8b,0xd3,0x45,0x8d,0x41,0x02,
  0xe8,0x47,0x23,0xf3,0xff,0x49,0x8b,0x07
};
constexpr std::uint8_t kHealthCapCaller[] = {
  0xba,0xca,0x02,0x00,0x00,0x48,0x89,0x5c,0x24,0x70,0xe8,0xd4,0x81,0x09,0x00,0x48,0x8b,0x87,0x90,0x13,0x00,0x00
};
constexpr std::uint8_t kHealthTimeCaller[] = {
  0xba,0xcb,0x02,0x00,0x00,0xe8,0x26,0x80,0x09,0x00,0x80,0x7f,0x50,0x00,0x0f,0x28,0xf0
};
constexpr std::uint8_t kHealthTimeMulCaller[] = {
  0xba,0xcc,0x02,0x00,0x00,0xe8,0xee,0x7f,0x09,0x00,0xf3,0x0f,0x59,0xc6,0xf3,0x41,0x0f,0x59,0xc0,0x45,0x0f,0x28,0xc1,0xf3,0x44,0x0f,0x5e,0xc0
};
constexpr std::uint8_t kHealthCapSentinel[] = {
  0x48,0x8b,0x07,0xba,0xff,0xff,0xff,0xff,0x48,0x8b,0xcf,0xff,0x90,0x48,0x01,0x00,0x00,0x44,0x0f,0x28,0xc8
};
constexpr std::uint8_t kPresetGetter[] = {
  0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0xe8,0x01,0xe3,0xff,0xff,0x48,0x8b,0x1d,0xb2,0xce,0x7e,0x01,0x48,0x8b,0xf8,0x48,0x8b,0x8b,0x60,0x0c,0x00,0x00
};
constexpr std::uint8_t kPresetSource[] = {
  0x48,0x83,0xec,0x28,0x65,0x48,0x8b,0x04,0x25,0x58,0x00,0x00,0x00,0x8b,0x0d,0xa9,0xa2,0x7e,0x01,0xba,0x10,0x00,0x00,0x00,0x48,0x8b,0x0c,0xc8,0x8b,0x04,0x0a,0x39
};
constexpr std::uint8_t kRopeRechargeCaller[] = {
  0xba,0x5d,0x00,0x00,0x00,0xe8,0xdb,0xa3,0xed,0xff,0x48,0x8b,0x03,0x41,0x0f,0x28,0xf0,0x48,0x8b,0xcb,0xf3,0x0f,0x5e,0xf0
};
constexpr std::uint8_t kRopeDebit[] = {
  0xf3,0x0f,0x10,0x47,0x40,0xf3,0x0f,0x5c,0xc7,0x0f,0x2f,0xc6,0xf3,0x0f,0x11,0x47,0x40
};
constexpr std::uint8_t kMainRemove[] = {
  0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48
};
constexpr std::uint8_t kMainRemoveWrapper[] = {
  0x49,0x63,0xc1,0x48,0x8b,0x4c,0xc1,0x08,0x48,0x8b,0x01,0x48,0xff,0x60,0x48
};
constexpr std::uint8_t kThrowCallerOne[] = {
  0x45,0x33,0xc9,0x49,0x8b,0xd6,0x45,0x8d,0x41,0x03,0xff,0x50,0x70,0x48,0x8b,0xce
};
constexpr std::uint8_t kThrowCallerTwo[] = {
  0x45,0x33,0xc9,0x45,0x8d,0x41,0x03,0xff,0x50,0x70,0x48,0x8b,0x06
};
constexpr std::uint8_t kThrowCallerThree[] = {
  0x45,0x33,0xc9,0x45,0x8d,0x41,0x03,0xff,0x50,0x70,0x83,0x7d,0xb0,0x01
};
constexpr std::uint8_t kThrowCallerFour[] = {
  0x45,0x33,0xc9,0x49,0x8b,0xd6,0x45,0x8d,0x41,0x03,0xff,0x50,0x70,0x48,0x8b,0xce
};
constexpr std::uint8_t kInjectorCaller[] = {
  0x45,0x33,0xc9,0x48,0x8b,0xd6,0x48,0x8d,0x88,0x30,0x09,0x00,0x00,0x48,0x8b,0x01,
  0x45,0x8d,0x41,0x05,0xff,0x50,0x70,0x48,0x8b,0x74,0x24,0x60
};
constexpr std::uint8_t kRawItemType[] = {
  0x8b,0x41,0x78,0xc1,0xe0,0x0c,0xc1,0xf8,0x14,0xc3
};
constexpr std::uint8_t kProxyItemType[] = {
  0x48,0x8b,0x49,0x08,0x48,0x8b,0x01,0x48,0xff,0xa0,0xc0,0x01,0x00,0x00
};
constexpr std::uint8_t kMovementSelector[] = {0x48,0x8b,0xc4,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x89,0x58,0x08,0x4d,0x8b,0xf8};
constexpr std::uint8_t kMovementCaller[] = {0x48,0x8b,0xce,0xe8,0xef,0x09,0x00,0x00,0xf3,0x44,0x0f,0x10,0x5c,0x24,0x34};
constexpr std::uint8_t kMovementStrafe[] = {0xba,0x6f,0x02,0x00,0x00,0x48,0x8b,0x89,0xd0,0x00,0x00,0x00,0xe8,0x62,0xfa,0xf0,0xff,0xf3,0x41,0x0f,0x11,0x07};
constexpr std::uint8_t kMovementForwardBackward[] = {0xba,0x6b,0x02,0x00,0x00,0x48,0x8b,0x88,0xd0,0x00,0x00,0x00,0xe8,0xed,0xf4,0xf0,0xff,0xf3,0x41,0x0f,0x11,0x07};
constexpr std::uint8_t kMovementSprintStore[] = {0xf3,0x41,0x0f,0x11,0x07,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x50,0x20};
constexpr std::uint8_t kMovementSprintSource[] = {0x48,0x8b,0x80,0xd0,0x00,0x00,0x00,0x48,0x8b,0x08,0x48,0x8b,0x05,0xc7,0xc7,0xec,0x00,0x48,0x8b,0x91,0x88,0x13,0x00,0x00};
constexpr std::uint8_t kMovementCarryEmpty[] = {0x83,0x79,0x10,0x00,0x0f,0x94,0xc0,0xc3};
constexpr std::uint8_t kRopeNameLookup[] = {0x4c,0x8b,0x09,0x45,0x33,0xd2,0x4c,0x8b,0xda,0x4d,0x85,0xc9,0x0f,0x84,0x91,0x00,0x00,0x00,0x49,0x8b,0x41,0xe8,0x48,0x85};
constexpr std::uint8_t kRopeLevelPredicate[] = {0x40,0x55,0x56,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x70,0x66,0x83,0x79,0x28,0x00,0x48,0x8b,0xf1,0x7d,0x2f,0xe8,0xa6,0x52};
constexpr NativeInstructionGuard kGuards[] = {
  {NativeGuardSite::SkillReader, GameLayout::skillReaderRva, kSkillReader, sizeof(kSkillReader)},
  {NativeGuardSite::RopeTransition, GameLayout::ropeTransitionRva, kRopeTransition, sizeof(kRopeTransition)},
  {NativeGuardSite::RopeUpdate, GameLayout::ropeUpdateRva, kRopeUpdate, sizeof(kRopeUpdate)},
  {NativeGuardSite::AmmoConsume, GameLayout::ammoConsumeRva, kAmmoConsume, sizeof(kAmmoConsume)},
  {NativeGuardSite::RopeMaximum, GameLayout::ropeMaximumRva, kRopeMaximum, sizeof(kRopeMaximum)},
  {NativeGuardSite::LocalPlayerAnchor, 0x365310, kLocalPlayerAnchor, sizeof(kLocalPlayerAnchor)},
  {NativeGuardSite::RopeOwnerGetter, 0x144470, kRopeOwnerGetter, sizeof(kRopeOwnerGetter)},
  {NativeGuardSite::DurabilityCaller, 0xbb944b, kDurabilityCaller, sizeof(kDurabilityCaller)},
  {NativeGuardSite::AmmoCallerOne, 0xd9c396, kAmmoCallerOne, sizeof(kAmmoCallerOne)},
  {NativeGuardSite::AmmoCallerTwo, 0xda18c7, kAmmoCallerTwo, sizeof(kAmmoCallerTwo)},
  {NativeGuardSite::HealthCapCaller, 0xbc0c5d, kHealthCapCaller, sizeof(kHealthCapCaller)},
  {NativeGuardSite::HealthTimeCaller, 0xbc0e10, kHealthTimeCaller, sizeof(kHealthTimeCaller)},
  {NativeGuardSite::HealthTimeMulCaller, 0xbc0e48, kHealthTimeMulCaller, sizeof(kHealthTimeMulCaller)},
  {NativeGuardSite::HealthCapSentinel, 0xbc0d40, kHealthCapSentinel, sizeof(kHealthCapSentinel)},
  {NativeGuardSite::PresetGetter, 0x429480, kPresetGetter, sizeof(kPresetGetter)},
  {NativeGuardSite::PresetSource, 0x427790, kPresetSource, sizeof(kPresetSource)},
  {NativeGuardSite::RopeRechargeCaller, 0xd7ea5b, kRopeRechargeCaller, sizeof(kRopeRechargeCaller)},
  {NativeGuardSite::RopeDebit, 0xd7b56b, kRopeDebit, sizeof(kRopeDebit)},
  {NativeGuardSite::MainRemove, 0xcd4a70, kMainRemove, sizeof(kMainRemove)},
  {NativeGuardSite::MainRemoveWrapper, 0xcd2c30, kMainRemoveWrapper, sizeof(kMainRemoveWrapper)},
  {NativeGuardSite::ThrowCallerOne, 0xdd1d78, kThrowCallerOne, sizeof(kThrowCallerOne)},
  {NativeGuardSite::ThrowCallerTwo, 0xdd2865, kThrowCallerTwo, sizeof(kThrowCallerTwo)},
  {NativeGuardSite::ThrowCallerThree, 0xdd28fa, kThrowCallerThree, sizeof(kThrowCallerThree)},
  {NativeGuardSite::ThrowCallerFour, 0xdd336c, kThrowCallerFour, sizeof(kThrowCallerFour)},
  {NativeGuardSite::InjectorCaller, 0xd2c973, kInjectorCaller, sizeof(kInjectorCaller)},
  {NativeGuardSite::RawItemType, 0x70c220, kRawItemType, sizeof(kRawItemType)},
  {NativeGuardSite::ProxyItemType, 0x74ab60, kProxyItemType, sizeof(kProxyItemType)},
  {NativeGuardSite::MovementSelector, GameLayout::movementSelectorRva, kMovementSelector, sizeof(kMovementSelector)},
  {NativeGuardSite::MovementCaller, 0xd48689, kMovementCaller, sizeof(kMovementCaller)},
  {NativeGuardSite::MovementStrafe, 0xd493cd, kMovementStrafe, sizeof(kMovementStrafe)},
  {NativeGuardSite::MovementForwardBackward, 0xd49942, kMovementForwardBackward, sizeof(kMovementForwardBackward)},
  {NativeGuardSite::MovementSprintStore, GameLayout::movementSprintStoreRva, kMovementSprintStore, sizeof(kMovementSprintStore)},
  {NativeGuardSite::MovementSprintSource, 0xd49b70, kMovementSprintSource, sizeof(kMovementSprintSource)},
  {NativeGuardSite::MovementCarryEmpty, 0xb37020, kMovementCarryEmpty, sizeof(kMovementCarryEmpty)},
  {NativeGuardSite::DurabilityOwner, GameLayout::durabilityOwnerRva, kDurabilityOwner, sizeof(kDurabilityOwner)},
  {NativeGuardSite::AggregateRemove, GameLayout::aggregateRemoveRva, kAggregateRemove, sizeof(kAggregateRemove)},
  {NativeGuardSite::AggregateChild, 0xcd6110, kAggregateChild, sizeof(kAggregateChild)},
  {NativeGuardSite::HealthUpdate,GameLayout::healthUpdateRva,health_lock::kHealthUpdate,sizeof(health_lock::kHealthUpdate)},
  {NativeGuardSite::HealthSet,GameLayout::healthSetRva,health_lock::kHealthSet,sizeof(health_lock::kHealthSet)},
  {NativeGuardSite::HealthMaximum,GameLayout::healthMaximumRva,health_lock::kHealthMaximum,sizeof(health_lock::kHealthMaximum)},
  {NativeGuardSite::HealthCurrent,0x9fb340,health_lock::kHealthCurrent,sizeof(health_lock::kHealthCurrent)},
  {NativeGuardSite::HealthDead,0xbceb70,health_lock::kHealthDead,sizeof(health_lock::kHealthDead)},
  {NativeGuardSite::HealthForcedDeathCall,0xba8fe3,health_lock::kForcedHealthZero,sizeof(health_lock::kForcedHealthZero)},
  {NativeGuardSite::HealthForcedStateCall,0xbca107,health_lock::kForcedHealthZero,sizeof(health_lock::kForcedHealthZero)},
  {NativeGuardSite::RopeNameLookup,0x159b20,kRopeNameLookup,sizeof(kRopeNameLookup)},
  {NativeGuardSite::RopeLevelPredicate,0x3fe450,kRopeLevelPredicate,sizeof(kRopeLevelPredicate)},
};

template<class T>
bool readField(std::uintptr_t base, std::uintptr_t offset, T& value) noexcept {
  std::uintptr_t address = 0;
  return checkedAddress(base, offset, address) &&
         readSelfMemory(nullptr, address, &value, sizeof(value));
}

struct LocalPath {
  std::uintptr_t root = 0;
  std::uintptr_t context = 0;
  std::uintptr_t handle = 0;
  std::uintptr_t valid = 0;
  std::uintptr_t player = 0;
  std::uintptr_t vtable = 0;
};
bool readLocalPath(std::uintptr_t base, LocalPath& path) noexcept {
  std::uintptr_t expected = 0;
  return checkedAddress(base, GameLayout::playerVtableRva, expected) &&
         readField(base, GameLayout::localRootRva, path.root) && path.root != 0 &&
         readField(path.root, 0x540, path.context) && path.context != 0 &&
         readField(path.context, 0xb8, path.handle) && path.handle != 0 &&
         readField(path.handle, 0x50, path.valid) && path.valid != 0 &&
         readField(path.handle, 0x58, path.player) && path.player != 0 &&
         readField(path.player, 0, path.vtable) && path.vtable == expected;
}
bool equalPath(const LocalPath& a, const LocalPath& b) noexcept {
  return a.root == b.root && a.context == b.context && a.handle == b.handle &&
         a.valid == b.valid && a.player == b.player && a.vtable == b.vtable;
}

struct WalletHeader {
  std::uintptr_t vtable = 0;
  std::uintptr_t rows = 0;
  std::uint32_t count = 0;
};
bool readWalletHeader(std::uintptr_t base, std::uintptr_t wallet,
                      WalletHeader& header) noexcept {
  std::uintptr_t expected = 0;
  if (!checkedAddress(base, GameLayout::walletVtableRva, expected) ||
      !readField(wallet, 0, header.vtable) || header.vtable != expected ||
      !readField(wallet, GameLayout::walletRowsOffset, header.rows) ||
      !readField(wallet, GameLayout::walletRowCountOffset, header.count) ||
      header.count > GameLayout::maximumWalletRows) return false;
  return header.count == 0 || header.rows != 0;
}
bool equalHeader(const WalletHeader& a, const WalletHeader& b) noexcept {
  return a.vtable == b.vtable && a.rows == b.rows && a.count == b.count;
}
struct AmmoRow {
  std::uint32_t key;
  std::int32_t count;
  std::uintptr_t item;
};
static_assert(sizeof(AmmoRow) == GameLayout::walletRowStride, "observed ammo row stride");
static_assert(offsetof(AmmoRow, count) == 4 && offsetof(AmmoRow, item) == 8,
              "observed ammo row scalar offsets");

}  // namespace

const NativeInstructionGuard* nativeInstructionGuards(std::size_t& count) noexcept {
  count = sizeof(kGuards) / sizeof(kGuards[0]);
  return kGuards;
}

bool checkedAddress(std::uintptr_t base, std::uintptr_t offset,
                     std::uintptr_t& result) noexcept {
  if (base == 0 || offset > std::numeric_limits<std::uintptr_t>::max() - base) return false;
  result = base + offset;
  return true;
}

bool readSelfMemory(void*, std::uintptr_t address, void* result, std::size_t count) noexcept {
  return pickup_reads::readMemory(address, result, count);
}

bool writeSelfMemory(std::uintptr_t address, const void* value, std::size_t count) noexcept {
  if (address == 0 || value == nullptr || count == 0 || count > 8 ||
      count - 1 > std::numeric_limits<std::uintptr_t>::max() - address) return false;
  SIZE_T bytesWritten = 0;
  return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address),
                            value, count, &bytesWritten) != 0 && bytesWritten == count;
}

bool matchesNativeGuard(std::uintptr_t moduleBase, NativeGuardSite site) noexcept {
  const auto index = static_cast<std::size_t>(site);
  constexpr auto kGuardCount = sizeof(kGuards) / sizeof(kGuards[0]);
  const NativeInstructionGuard* matched = (index < kGuardCount && kGuards[index].site == site) ? &kGuards[index] : nullptr;
  if (!matched) {
    for (const auto& guard : kGuards) if (guard.site == site) { matched = &guard; break; }
  }
  std::uintptr_t address = 0;
  return matched != nullptr && checkedAddress(moduleBase, matched->rva, address) &&
         pickup_reads::bytesEqual(address, matched->bytes, matched->length);
}

std::optional<std::uintptr_t> freshLocalPlayer(std::uintptr_t moduleBase) noexcept {
  LocalPath first, second;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readLocalPath(moduleBase, first) || !readLocalPath(moduleBase, second) ||
      !equalPath(first, second)) return std::nullopt;
  return first.player;  // 不加 CndIsLocalPlayer 比较用的 +0x350。
}

namespace {
bool readInventoryOnce(std::uintptr_t base, std::uintptr_t expectedPlayer,
                       LocalPath& path, std::uintptr_t& inventory) noexcept {
  std::uintptr_t expected = 0, table = 0;
  return checkedAddress(base, GameLayout::inventoryVtableRva, expected) &&
         readLocalPath(base, path) && (expectedPlayer == 0 || path.player == expectedPlayer) &&
         readField(path.player, GameLayout::playerInventoryOffset, inventory) && inventory != 0 &&
         readField(inventory, 0, table) && table == expected;
}
bool readAmmoWalletOnce(std::uintptr_t base, std::uintptr_t player, LocalPath& path,
                        std::uintptr_t& inventory, std::uintptr_t& wallet, WalletHeader& header) noexcept {
  constexpr auto offset = GameLayout::inventoryWalletsOffset + GameLayout::ammoWalletIndex * sizeof(std::uintptr_t);
  return readInventoryOnce(base, player, path, inventory) &&
         readField(inventory, offset, wallet) && wallet != 0 &&
         readWalletHeader(base, wallet, header);
}
bool readMainWalletOnce(std::uintptr_t base, std::uintptr_t player, LocalPath& path,
                        std::uintptr_t& inventory, std::uintptr_t& wallet,
                        std::uintptr_t& rows, std::uint32_t& count) noexcept {
  constexpr auto offset = GameLayout::inventoryWalletsOffset + GameLayout::mainWalletIndex * sizeof(std::uintptr_t);
  std::uintptr_t expected = 0, vptr = 0;
  return readInventoryOnce(base, player, path, inventory) &&
         checkedAddress(base, GameLayout::mainVtableRva, expected) &&
         readField(inventory, offset, wallet) && wallet != 0 &&
         readField(wallet, 0, vptr) && vptr == expected &&
         readField(wallet, 0x40, rows) && readField(wallet, 0x48, count) &&
         count <= GameLayout::maximumWalletRows && (count == 0 || rows != 0);
}
}  // namespace

std::optional<std::uintptr_t> freshSkillTable(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept {
  LocalPath first, second;
  std::uintptr_t context = 0, table = 0, entries = 0, nextContext = 0, nextTable = 0, nextEntries = 0;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readLocalPath(moduleBase, first) || first.player != player ||
      !readField(player, 0xe58, context) || context == 0 ||
      !readField(context, 0xd0, table) || table == 0 ||
      !readField(table, 0, entries) || entries == 0 ||
      !readLocalPath(moduleBase, second) || !equalPath(first, second) ||
      !readField(player, 0xe58, nextContext) || nextContext != context ||
      !readField(context, 0xd0, nextTable) || nextTable != table ||
      !readField(table, 0, nextEntries) || nextEntries != entries) return std::nullopt;
  return table;
}

bool sameSelectedSkillSnapshot(const SelectedSkillSnapshot& a,const SelectedSkillSnapshot& b) noexcept {
  return a.player==b.player && a.playerVptr==b.playerVptr && a.predicate==b.predicate &&
    a.state==b.state && a.stateVptr==b.stateVptr && a.table==b.table && a.entries==b.entries &&
    a.selectorFlag==b.selectorFlag && a.predicateResult==b.predicateResult &&
    a.localStateSelected==b.localStateSelected;
}
namespace {
std::optional<SelectedSkillSnapshot> readSelectedSkillOnce(std::uintptr_t base,
    std::uintptr_t player, SkillStateRead reader, void* context) noexcept {
  SelectedSkillSnapshot s; s.player = player;
  auto field = [&](std::uintptr_t object, std::uintptr_t offset, auto& value) {
    std::uintptr_t address = 0;
    return checkedAddress(object, offset, address) && reader(context, address, &value, sizeof(value));
  };
  if (!field(player, 0, s.playerVptr) || !s.playerVptr || !field(player, 0x50, s.selectorFlag)) return std::nullopt;
  s.localStateSelected = s.selectorFlag == 0;
  if (s.selectorFlag != 0) {
    std::array<std::uint8_t, 3> code{}; std::uintptr_t codeStart = 0, codeEnd = 0;
    if (!field(s.playerVptr, 0x9c8, s.predicate) ||
        !checkedAddress(base, 0x1000, codeStart) || !checkedAddress(base, 0x1379200, codeEnd) ||
        s.predicate < codeStart || s.predicate > codeEnd - code.size() ||
        !reader(context, s.predicate, code.data(), code.size())) return std::nullopt;
    // Verified constant AL leaves only. Do not invoke arbitrary game code.
    if (code == std::array<std::uint8_t, 3>{0x32, 0xc0, 0xc3}) s.predicateResult = 0;
    else if (code == std::array<std::uint8_t, 3>{0xb0, 0x01, 0xc3}) s.predicateResult = 1;
    else return std::nullopt;
    s.localStateSelected = s.predicateResult != 0;
  }
  if (!(s.localStateSelected ? field(player, 0xe58, s.state) : field(base, 0x1c122c8, s.state)) || !s.state ||
      !field(s.state, 0, s.stateVptr) || !s.stateVptr || !field(s.state, 0xd0, s.table) || !s.table ||
      !field(s.table, 0, s.entries) || !s.entries) return std::nullopt;
  return s;
}
}  // namespace
std::optional<SelectedSkillSnapshot> readSelectedSkillSnapshot(std::uintptr_t base,
    std::uintptr_t player,SkillStateRead reader,void* context) noexcept {
  if(!base || !player || !reader)return std::nullopt;
  const auto first=readSelectedSkillOnce(base,player,reader,context);
  const auto second=first?readSelectedSkillOnce(base,player,reader,context):std::nullopt;
  return first&&second&&sameSelectedSkillSnapshot(*first,*second)?second:std::nullopt;
}
std::optional<SelectedSkillSnapshot> freshSelectedSkillSnapshot(std::uintptr_t base,std::uintptr_t player) noexcept {
  LocalPath before, after;
  if(!base||!player||!matchesNativeGuard(base,NativeGuardSite::LocalPlayerAnchor)||
     !readLocalPath(base,before)||before.player!=player)return std::nullopt;
  const auto first=readSelectedSkillOnce(base,player,readSelfMemory,nullptr);
  if(!first)return std::nullopt;
  const auto second=readSelectedSkillOnce(base,player,readSelfMemory,nullptr);
  return second&&sameSelectedSkillSnapshot(*first,*second)&&
    readLocalPath(base,after)&&equalPath(before,after)?second:std::nullopt;
}
std::optional<std::uintptr_t> freshSelectedSkillTable(std::uintptr_t base,std::uintptr_t player) noexcept {
  const auto selected=freshSelectedSkillSnapshot(base,player);
  return selected?std::optional<std::uintptr_t>{selected->table}:std::nullopt;
}

std::optional<std::uintptr_t> freshInventoryAggregate(std::uintptr_t moduleBase,
                                                     std::uintptr_t player) noexcept {
  LocalPath firstPath, secondPath;
  std::uintptr_t firstInv = 0, secondInv = 0;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readInventoryOnce(moduleBase, player, firstPath, firstInv) ||
      !readInventoryOnce(moduleBase, player, secondPath, secondInv) ||
      !equalPath(firstPath, secondPath) || firstInv != secondInv) return std::nullopt;
  return firstInv;
}

std::optional<std::uintptr_t> freshAmmoWallet(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept {
  LocalPath firstPath, secondPath;
  std::uintptr_t firstInv = 0, secondInv = 0, firstWallet = 0, secondWallet = 0;
  WalletHeader first, second;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readAmmoWalletOnce(moduleBase, player, firstPath, firstInv, firstWallet, first)) return std::nullopt;
  if (first.count != 0) {
    AmmoRow readable{};
    if (!readSelfMemory(nullptr, first.rows, &readable, sizeof(readable))) return std::nullopt;
  }
  if (!readAmmoWalletOnce(moduleBase, player, secondPath, secondInv, secondWallet, second) ||
      !equalPath(firstPath, secondPath) || firstInv != secondInv ||
      firstWallet != secondWallet || !equalHeader(first, second)) return std::nullopt;
  return firstWallet;
}

bool isReadableSkillValue(std::uintptr_t table, std::int32_t id) noexcept {
  if (id < 1 || id > 895) return false;
  std::uintptr_t entries = 0, entry = 0;
  float effective = 0.0f;
  const auto offset = static_cast<std::uintptr_t>(id) * 8;
  if (!readField(table, 0, entries) || entries == 0 ||
      !readField(entries, offset, entry) || entry == 0 ||
      !readField(entry, 0x8, effective) || !std::isfinite(effective)) return false;
  std::uintptr_t againEntries = 0, againEntry = 0;
  return readField(table, 0, againEntries) && againEntries == entries &&
         readField(entries, offset, againEntry) && againEntry == entry;
}

bool isFreshLocalRope(std::uintptr_t moduleBase, std::uintptr_t controller) noexcept {
  LocalPath first, second;
  std::uintptr_t expected = 0, vtable = 0, owner = 0, nextOwner = 0, nextVtable = 0;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !checkedAddress(moduleBase, GameLayout::ropeVtableRva, expected) ||
      !readLocalPath(moduleBase, first) ||
      !readField(controller, 0, vtable) || vtable != expected ||
      !readField(controller, 0x8, owner) || owner != first.player) return false;
  return readLocalPath(moduleBase, second) && equalPath(first, second) &&
         readField(controller, 0x8, nextOwner) && nextOwner == owner &&
         readField(controller, 0, nextVtable) && nextVtable == vtable;
}

std::optional<AmmoStock> freshAmmoStock(std::uintptr_t moduleBase, std::uintptr_t wallet,
                                       const void* existingKey) noexcept {
  LocalPath firstPath, secondPath;
  std::uintptr_t firstInv = 0, secondInv = 0, firstWallet = 0, secondWallet = 0;
  WalletHeader first, next;
  std::uint32_t key = 0;
  const auto keyAddress = reinterpret_cast<std::uintptr_t>(existingKey);
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readAmmoWalletOnce(moduleBase, 0, firstPath, firstInv, firstWallet, first) ||
      firstWallet != wallet || first.count == 0 ||
      !readSelfMemory(nullptr, keyAddress, &key, sizeof(key))) return std::nullopt;

  std::array<AmmoRow, 64> batch{};
  for (std::uint32_t start = 0; start < first.count;) {
    const auto remaining = first.count - start;
    const auto count = remaining < batch.size() ? remaining : static_cast<std::uint32_t>(batch.size());
    std::uintptr_t batchAddress = 0;
    if (!checkedAddress(first.rows, static_cast<std::uintptr_t>(start) * sizeof(AmmoRow), batchAddress) ||
        !readSelfMemory(nullptr, batchAddress, batch.data(), count * sizeof(AmmoRow))) return std::nullopt;
    for (std::uint32_t index = 0; index < count; ++index) {
      const auto& row = batch[index];
      if (row.key != key) continue;
      if (row.count <= 0 || row.item == 0) return std::nullopt;
      std::uintptr_t itemVtable = 0, rowAddress = 0;
      if (!readField(row.item, 0, itemVtable) || itemVtable == 0 ||
          !checkedAddress(batchAddress, static_cast<std::uintptr_t>(index) * sizeof(AmmoRow), rowAddress)) {
        return std::nullopt;
      }
      AmmoRow second{};
      std::uint32_t nextKey = 0;
      if (!readAmmoWalletOnce(moduleBase, firstPath.player, secondPath, secondInv, secondWallet, next) ||
          !equalPath(firstPath, secondPath) || secondInv != firstInv || secondWallet != wallet ||
          !equalHeader(first, next) ||
          !readSelfMemory(nullptr, keyAddress, &nextKey, sizeof(nextKey)) || nextKey != key ||
          !readSelfMemory(nullptr, rowAddress, &second, sizeof(second)) ||
          second.key != row.key || second.count != row.count || second.item != row.item) return std::nullopt;
      return AmmoStock{key, row.count, rowAddress, row.item};
    }
    start += count;
  }
  return std::nullopt;
}


namespace {
using PresetGetter = void* (__fastcall*)();
bool guardedPresetCall(PresetGetter getter, std::uintptr_t* result) noexcept {
  __try {
    *result = reinterpret_cast<std::uintptr_t>(getter());
    return *result != 0;
  } __except(GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
             GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ?
             EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
    return false;
  }
}
}

std::optional<float> freshHealthRegenerationFactor(std::uintptr_t moduleBase) noexcept {
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::PresetGetter) ||
      !matchesNativeGuard(moduleBase, NativeGuardSite::PresetSource)) return std::nullopt;
  std::uintptr_t address = 0, storage = 0, preset = 0, again = 0;
  float factor = 0.0f, next = 0.0f;
  if (!checkedAddress(moduleBase, GameLayout::presetGetterRva, address) ||
      !checkedAddress(moduleBase, 0x1d072b0, storage) ||
      !guardedPresetCall(reinterpret_cast<PresetGetter>(address), &preset) ||
      preset < storage || (preset - storage) % 0x380 != 0 ||
      (preset - storage) / 0x380 >= 64 ||
      !readField(preset, 0xc, factor) || !std::isfinite(factor) || factor <= 0.0f ||
      !guardedPresetCall(reinterpret_cast<PresetGetter>(address), &again) || again != preset ||
      !readField(again, 0xc, next) || next != factor) return std::nullopt;
  return factor;  // 64 是读取预算，不宣称实际 preset 个数或默认模式。
}

std::optional<std::uintptr_t> freshMainWallet(std::uintptr_t moduleBase,
                                             std::uintptr_t player) noexcept {
  LocalPath firstPath, secondPath;
  std::uintptr_t firstInv = 0, secondInv = 0, wallet = 0, nextWallet = 0, rows = 0, nextRows = 0;
  std::uint32_t count = 0, nextCount = 0;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readMainWalletOnce(moduleBase, player, firstPath, firstInv, wallet, rows, count) ||
      !readMainWalletOnce(moduleBase, player, secondPath, secondInv, nextWallet, nextRows, nextCount) ||
      !equalPath(firstPath, secondPath) || firstInv != secondInv || wallet != nextWallet ||
      rows != nextRows || count != nextCount) return std::nullopt;
  return wallet;
}

std::optional<std::int32_t> freshRecordItemType(std::uintptr_t moduleBase,
                                               std::uintptr_t record) noexcept {
  std::uintptr_t proxy = 0, expectedProxy = 0, expectedRawFn = 0, expectedProxyFn = 0;
  std::uintptr_t vptr = 0, raw = 0, rawVptr = 0, rawFn = 0, proxyFn = 0;
  std::uint32_t packed = 0;
  if (!checkedAddress(record, 0x58, proxy) ||
      !checkedAddress(moduleBase, GameLayout::proxyVtableRva, expectedProxy) ||
      !checkedAddress(moduleBase, 0x70c220, expectedRawFn) ||
      !checkedAddress(moduleBase, 0x74ab60, expectedProxyFn) ||
      !matchesNativeGuard(moduleBase, NativeGuardSite::RawItemType) ||
      !matchesNativeGuard(moduleBase, NativeGuardSite::ProxyItemType) ||
      !readField(proxy, 0, vptr) || vptr != expectedProxy ||
      !readField(vptr, 0x1c0, proxyFn) || proxyFn != expectedProxyFn ||
      !readField(proxy, 8, raw) || raw == 0 || !readField(raw, 0, rawVptr) || rawVptr == 0 ||
      !readField(rawVptr, 0x1c0, rawFn) || rawFn != expectedRawFn ||
      !readField(raw, 0x78, packed)) return std::nullopt;
  std::uintptr_t nextVptr = 0, nextRaw = 0, nextRawVptr = 0;
  std::uint32_t nextPacked = 0;
  if (!readField(proxy, 0, nextVptr) || nextVptr != vptr ||
      !readField(proxy, 8, nextRaw) || nextRaw != raw ||
      !readField(raw, 0, nextRawVptr) || nextRawVptr != rawVptr ||
      !readField(raw, 0x78, nextPacked) || nextPacked != packed) return std::nullopt;
  // 重现已核验 mov [raw+78]; shl12; sar20，不按名字猜类别。
  std::int32_t type = static_cast<std::int32_t>((packed >> 8U) & 0xfffU);
  if (type >= 0x800) type -= 0x1000;
  if (type < 1 || type > 143) return std::nullopt;
  return type;
}

bool isFreshMainRecord(std::uintptr_t moduleBase, std::uintptr_t wallet,
                        std::uintptr_t record) noexcept {
  LocalPath firstPath, secondPath;
  std::uintptr_t firstInv = 0, secondInv = 0, firstWallet = 0, secondWallet = 0, rows = 0, nextRows = 0;
  std::uint32_t count = 0, nextCount = 0;
  std::int32_t quantity = 0;
  if (!matchesNativeGuard(moduleBase, NativeGuardSite::LocalPlayerAnchor) ||
      !readMainWalletOnce(moduleBase, 0, firstPath, firstInv, firstWallet, rows, count) ||
      firstWallet != wallet || count == 0 ||
      !readField(record, 0x40, quantity) || quantity <= 0) return false;
  std::array<std::uintptr_t, 64> batch{};
  for (std::uint32_t start = 0; start < count;) {
    const auto size = std::min<std::uint32_t>(count - start, static_cast<std::uint32_t>(batch.size()));
    std::uintptr_t address = 0;
    if (!checkedAddress(rows, static_cast<std::uintptr_t>(start) * 8, address) ||
        !readSelfMemory(nullptr, address, batch.data(), size * sizeof(std::uintptr_t))) return false;
    for (std::uint32_t index = 0; index < size; ++index) {
      if (batch[index] != record) continue;
      std::uintptr_t nextRecord = 0;
      std::int32_t nextQuantity = 0;
      return readMainWalletOnce(moduleBase, firstPath.player, secondPath, secondInv, secondWallet, nextRows, nextCount) &&
             equalPath(firstPath, secondPath) && secondInv == firstInv && secondWallet == wallet &&
             nextRows == rows && nextCount == count &&
             readField(address, static_cast<std::uintptr_t>(index) * 8, nextRecord) && nextRecord == record &&
             readField(record, 0x40, nextQuantity) && nextQuantity == quantity;
    }
    start += size;
  }
  return false;
}

}  // namespace dying_light::runtime
