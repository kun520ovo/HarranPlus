#include "equipment_hooks.hpp"
#include "hook_common.hpp"
#include "night_probe.hpp"
#include "../policy/policy_core.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>

namespace dying_light::runtime {
namespace {
using namespace hook_common;
static_assert(sizeof(std::uintptr_t) == 8, "verified equipment binding is Win64 only");
using EquipmentUpdate = void (__fastcall*)(void*, float);
using UvRefresh = void (__fastcall*)(void*);
using DescriptorFloat = float (__fastcall*)(void*);
using CurrentUvItem = void* (__fastcall*)(void*);
using PackedIdLookup = void* (__fastcall*)(const std::uint32_t*);
constexpr std::uintptr_t kUpdateRva = addresses::game::equipment::kUpdateRva;
constexpr std::uintptr_t kRefreshRva = addresses::game::equipment::kRefreshRva;
constexpr std::uintptr_t kRefreshCallerRva = addresses::game::equipment::kRefreshCallerRva;
constexpr std::uintptr_t kRefreshReturnRva = addresses::game::equipment::kRefreshReturnRva;
constexpr std::uintptr_t kControllerVptr = addresses::game::equipment::kControllerVptrRva;
constexpr std::uintptr_t kRawDescVptr = addresses::game::equipment::kRawDescVptrRva;
constexpr std::uintptr_t kProxyVptr = addresses::game::player::kProxyVtableRva;
constexpr std::uintptr_t kCurrentItemRva = addresses::game::player::kCurrentItemRva;
constexpr std::uintptr_t kLookupRva = addresses::game::player::kPackedIdLookupRva;
constexpr std::uintptr_t kPlayerEquipment = addresses::game::player::kEquipmentOffset;
constexpr std::uintptr_t kNormalDesc = 0x148, kPackedId = 0x144;
constexpr std::uintptr_t kItemProxy = 0x58, kProxyRaw = 0x8, kUvState = 0x50;

enum class FieldKind { Brightness, Range, Angle };
struct GetterSpec { std::uintptr_t rva, slot, field, proxyRva; FieldKind kind; };
constexpr GetterSpec kScaled[] = {
  {0x733910, 0xba8, 0x1bc, 0x7493f0, FieldKind::Brightness},
  {0x733920, 0xbb0, 0x1c0, 0x7493e0, FieldKind::Brightness},
  {0x10fde0, 0xbc0, 0x1c8, 0x7493c0, FieldKind::Angle},
  {0x10fdf0, 0xbc8, 0x1cc, 0x7493b0, FieldKind::Angle},
  {0x733940, 0xbd0, 0x1d0, 0x7493a0, FieldKind::Range},
  {0x733950, 0xbd8, 0x1d4, 0x749390, FieldKind::Range},
  {0x733960, 0xbe0, 0x1d8, 0x749380, FieldKind::Angle},
  {0x733970, 0xbe8, 0x1dc, 0x749370, FieldKind::Angle},
  {0x733980, 0xbf0, 0x1e0, 0x749360, FieldKind::Range},
  {0x114eb0, 0xbf8, 0x1e4, 0x749350, FieldKind::Range},
};
constexpr GetterSpec kDurations[] = {
  {0x14f6f0, 0xc08, 0x1f0, 0x749330, FieldKind::Angle},
  {0x7339b0, 0xc10, 0x1f4, 0x749320, FieldKind::Angle},
  {0x84c90,  0xc20, 0x1fc, 0x749300, FieldKind::Angle},
};
constexpr std::size_t kScaledCount = sizeof(kScaled) / sizeof(kScaled[0]);
constexpr std::size_t kTargetCount = 2 + kScaledCount;
constexpr std::uint8_t kUpdateBytes[] = {0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x80,0x79,0x24,0x00};
constexpr std::uint8_t kRefreshBytes[] = {0x48,0x89,0x5c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0xc0,0x00,0x00,0x00};
constexpr std::uint8_t kUvUpdateBytes[] = {0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x83,0xb9,0x50,0x01,0x00,0x00,0x00};
constexpr std::uint8_t kVisualBytes[] = {0x48,0x8b,0xc4,0x55,0x53,0x48,0x8d,0x68,0x98,0x48,0x81,0xec,0x58,0x01,0x00,0x00};
constexpr std::uint8_t kConeBytes[] = {0x48,0x8b,0xc4,0x55,0x48,0x81,0xec,0x30,0x01,0x00,0x00,0x0f,0x29,0x70,0xb8};
constexpr std::uint8_t kCurrentItemBytes[] = {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x58,0x2b,0x00,0x00,0x48,0x8b,0xd1,0x48,0x85,0xdb,0x75,0x26,0x8b,0x81,0x50,0x2b,0x00,0x00,0x3b,0x81,0x30,0x2b,0x00,0x00,0x73,0x11,0x48,0x8d,0x0c,0x40,0x48,0x8b,0x82,0x28,0x2b,0x00,0x00,0x48,0x8b,0x1c,0xc8,0xeb,0x02,0x33,0xdb,0x48,0x85,0xdb,0x74,0x1c,0x48,0x8b,0x53,0x58,0x48};
constexpr std::uint8_t kLookupBytes[] = {0x40,0x53,0x48,0x83,0xec,0x20,0x8b,0x01,0x48,0x8b,0xd9,0x39,0x05,0x3b,0xe3,0x4a,0x01,0x74,0x5c,0xe8,0xc8,0xab,0xff,0xff,0x44,0x8b,0x0b,0x45,0x33,0xc0,0x41,0x8b,0xc9,0x41,0x8b,0xd0,0xc1,0xf9,0x10,0x48,0x8b,0x40,0x68,0x83,0xe9,0x02,0x48,0x85,0xc0,0x74,0x3c,0x39,0x48,0xe0,0x7d,0x06,0x48,0x8b,0x40,0x10,0xeb,0x06,0x48,0x8b};
constexpr std::uint8_t kOwnerGetterBytes[] = {0x48,0x8b,0x41,0x08,0xc3};
constexpr std::uint8_t kRefreshCall[] = {0xe8,0x0a,0x27,0x00,0x00};
constexpr std::uint8_t kTickCall[] = {0xe8,0x8b,0xfc,0xf6,0xff};
constexpr std::uint8_t kConeCall[] = {0xe8,0x1e,0x18,0x00,0x00};
constexpr std::uint8_t kRawTypeBytes[] = {0x8b,0x41,0x78,0xc1,0xe0,0x0c,0xc1,0xf8,0x14,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc};
constexpr std::uint8_t kProxyTypeBytes[] = {0x48,0x8b,0x49,0x08,0x48,0x8b,0x01,0x48,0xff,0xa0,0xc0,0x01,0x00,0x00,0xcc,0xcc};
constexpr std::uint8_t kConfigureBytes[] = {
  0xf3,0x0f,0x10,0x25,0x3c,0xa8,0xc9,0x00,0x0f,0x57,0xed,0x0f,0x2f,0xd5,0xf3,0x0f,
  0x10,0x05,0xda,0x9e,0xc9,0x00,0xf3,0x0f,0x11,0x49,0x08,0x76,0x09,0x0f,0x28,0xc8,
  0xf3,0x0f,0x5e,0xca,0xeb,0x03,0x0f,0x28,0xcc,0x0f,0x2f,0xdd,0xf3,0x0f,0x11,0x49,
  0x0c,0x76,0x09,0x0f,0x28,0xc8,0xf3,0x0f,0x5e,0xcb,0xeb,0x03,0x0f,0x28,0xcc,0xf3,
  0x0f,0x10,0x54,0x24,0x30,0x0f,0x2f,0xd5,0xf3,0x0f,0x11,0x49,0x10,0x76,0x06,0xf3,
  0x0f,0x5e,0xc2,0xeb,0x03,0x0f,0x28,0xc4,0x0f,0xb6,0x44,0x24,0x48,0xf3,0x0f,0x10,
  0x4c,0x24,0x38,0xf3,0x0f,0x11,0x41,0x1c,0xf3,0x0f,0x10,0x44,0x24,0x28,0xf3,0x0f,
  0x11,0x41,0x14,0xf3,0x0f,0x10,0x44,0x24,0x40,0x88,0x41,0x19,0x0f,0xb6,0x44,0x24
};
constexpr std::uint8_t kOneBytes[] = {0x00,0x00,0x80,0x3f};
constexpr std::uint8_t kFallbackBytes[] = {0xff,0xff,0x7f,0x7f};
constexpr ByteSite kGuardSites[] = {
  {kUpdateRva, kUpdateBytes, sizeof(kUpdateBytes)}, {kRefreshRva, kRefreshBytes, sizeof(kRefreshBytes)},
  {0xd1d220, kUvUpdateBytes, sizeof(kUvUpdateBytes)}, {0xd1db00, kVisualBytes, sizeof(kVisualBytes)},
  {0xd1fdb0, kConeBytes, sizeof(kConeBytes)}, {kCurrentItemRva, kCurrentItemBytes, sizeof(kCurrentItemBytes)},
  {kLookupRva, kLookupBytes, sizeof(kLookupBytes)}, {0x144470, kOwnerGetterBytes, sizeof(kOwnerGetterBytes)},
  {kRefreshCallerRva, kRefreshCall, sizeof(kRefreshCall)}, {0xd1d3c0, kTickCall, sizeof(kTickCall)},
  {0xd1e58d, kConeCall, sizeof(kConeCall)}, {0xc8d160, kConfigureBytes, sizeof(kConfigureBytes)},
  {0x1927050, kOneBytes, sizeof(kOneBytes)}, {0x19279a4, kFallbackBytes, sizeof(kFallbackBytes)},
  {0x70c220, kRawTypeBytes, sizeof(kRawTypeBytes)}, {0x74ab60, kProxyTypeBytes, sizeof(kProxyTypeBytes)},
};
constexpr SlotSite kGuardSlots[] = {
  {kControllerVptr, 0x00, 0xd1c390}, {kControllerVptr, 0x20, 0x144470}, {kControllerVptr, 0x80, kUpdateRva},
  {kRawDescVptr, 0x00, 0x84840}, {kProxyVptr, 0x00, 0x7476c0},
  {kRawDescVptr, 0x1c0, 0x70c220}, {kProxyVptr, 0x1c0, 0x74ab60},
};

OwnedHook g_owned[kTargetCount]{};
std::atomic<void*> g_original[kTargetCount]{};
std::atomic<std::uintptr_t> g_base{0}, g_self{0};
std::atomic<EquipmentHookState> g_state{EquipmentHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requestedActive{true}, g_stopRequested{false};
std::atomic<bool> g_startedOnce{false}, g_selfPinned{false}, g_ratesTouched{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_normalOverrides{0}, g_uvOverrides{0};
std::atomic<std::uint64_t> g_uvSyncs{0}, g_uvRestores{0}, g_rejects{0}, g_unknownPhase{0};
std::atomic_flag g_lifecycleBusy = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT;
thread_local std::uint32_t g_callDepth = 0;

struct EquipmentFrame {
  std::uintptr_t player = 0, controller = 0, normalDesc = 0, uvItem = 0, uvProxy = 0, uvDesc = 0;
  std::uint32_t packedId = 0;
  PhaseSample phase;
  bool insideUpdate = false;
};
thread_local EquipmentFrame g_frame;
struct CallScope : CallGuard { CallScope() noexcept : CallGuard(g_callLock, g_inFlight, g_callDepth) {} };
struct FrameScope {
  EquipmentFrame saved;
  FrameScope() noexcept : saved(g_frame) { g_frame = EquipmentFrame{}; }
  ~FrameScope() { g_frame = saved; }
};

bool active() noexcept {
  return isGroupActive(g_active, g_requestedActive, g_stopRequested, g_state);
}
bool scalarSlots(std::uintptr_t base, const GetterSpec& spec) noexcept {
  return slotMatch(base, kRawDescVptr, spec.slot, spec.rva) &&
         slotMatch(base, kProxyVptr, spec.slot, spec.proxyRva);
}
bool getterBytesMatch(std::uintptr_t base, const GetterSpec& spec) noexcept {
  const auto f = static_cast<std::uint32_t>(spec.field), s = static_cast<std::uint32_t>(spec.slot);
  const std::uint8_t raw[16] = {
    0xf3, 0x0f, 0x10, 0x81, static_cast<std::uint8_t>(f), static_cast<std::uint8_t>(f >> 8),
    static_cast<std::uint8_t>(f >> 16), static_cast<std::uint8_t>(f >> 24),
    0xc3, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc
  };
  const std::uint8_t proxy[16] = {
    0x48, 0x8b, 0x49, 0x08, 0x48, 0x8b, 0x01, 0x48, 0xff, 0xa0,
    static_cast<std::uint8_t>(s), static_cast<std::uint8_t>(s >> 8),
    static_cast<std::uint8_t>(s >> 16), static_cast<std::uint8_t>(s >> 24), 0xcc, 0xcc
  };
  return scalarSlots(base, spec) && bytesMatch(base, spec.rva, raw) && bytesMatch(base, spec.proxyRva, proxy);
}
bool allGuards(std::uintptr_t base) noexcept {
  if (!bytesMatchAll(base, kGuardSites) || !slotMatchAll(base, kGuardSlots) ||
      !matchesNativeGuard(base, NativeGuardSite::LocalPlayerAnchor)) return false;
  for (const auto& spec : kScaled) if (!getterBytesMatch(base, spec)) return false;
  for (const auto& spec : kDurations) if (!getterBytesMatch(base, spec)) return false;
  for (std::size_t i = 0; i < kScaledCount; ++i)
    for (std::size_t j = 0; j < i; ++j)
      if (kScaled[i].rva == kScaled[j].rva) return false;
  return true;
}
bool queryCurrentItem(CurrentUvItem fn, std::uintptr_t player, std::uintptr_t* item) noexcept {
  void* raw = nullptr;
  const bool ok = sehCall(fn, &raw, reinterpret_cast<void*>(player));
  *item = ok ? reinterpret_cast<std::uintptr_t>(raw) : 0;
  return ok;
}
bool queryCanonical(PackedIdLookup fn, std::uintptr_t idAddress, std::uintptr_t* rawOut) noexcept {
  void* raw = nullptr;
  const bool ok = sehCall(fn, &raw, reinterpret_cast<const std::uint32_t*>(idAddress));
  *rawOut = ok ? reinterpret_cast<std::uintptr_t>(raw) : 0;
  return ok;
}
bool freshController(std::uintptr_t base, std::uintptr_t controller,
                     std::uintptr_t expectedPlayer, std::uintptr_t* playerOut = nullptr) noexcept {
  const auto player = freshLocalPlayer(base);
  std::uintptr_t current = 0, owner = 0;
  if (!player || (expectedPlayer != 0 && *player != expectedPlayer) || !controller ||
      !readField(*player, kPlayerEquipment, current) || current != controller ||
      !vptrMatch(controller, base, kControllerVptr) || !readField(controller, 8, owner) || owner != *player) return false;
  if (playerOut) *playerOut = *player;
  return true;
}
bool readUvIdentity(std::uintptr_t base, const EquipmentFrame& frame, EquipmentFrame& result) noexcept {
  std::uintptr_t itemFn = 0, lookupFn = 0, idAddress = 0, canonical = 0;
  if (!freshController(base, frame.controller, frame.player) ||
      !checkedAddress(base, kCurrentItemRva, itemFn) || !checkedAddress(base, kLookupRva, lookupFn) ||
      !checkedAddress(frame.controller, kPackedId, idAddress) || !readField(frame.controller, kPackedId, result.packedId) ||
      !queryCurrentItem(reinterpret_cast<CurrentUvItem>(itemFn), frame.player, &result.uvItem) || !result.uvItem ||
      !checkedAddress(result.uvItem, kItemProxy, result.uvProxy) || !vptrMatch(result.uvProxy, base, kProxyVptr) ||
      !readField(result.uvProxy, kProxyRaw, result.uvDesc) || !result.uvDesc ||
      !vptrMatch(result.uvDesc, base, kRawDescVptr)) return false;
  return queryCanonical(reinterpret_cast<PackedIdLookup>(lookupFn), idAddress, &canonical) && canonical == result.uvDesc;
}
bool sameUv(std::uintptr_t base, const EquipmentFrame& frame) noexcept {
  if (frame.uvDesc == 0) return false;
  EquipmentFrame current;
  return readUvIdentity(base, frame, current) && current.uvItem == frame.uvItem &&
         current.uvProxy == frame.uvProxy && current.uvDesc == frame.uvDesc && current.packedId == frame.packedId;
}
void refreshDescriptors(std::uintptr_t base, EquipmentFrame& frame) noexcept {
  frame.normalDesc = frame.uvItem = frame.uvProxy = frame.uvDesc = 0; frame.packedId = 0;
  if (!freshController(base, frame.controller, frame.player)) return;
  std::uintptr_t normal = 0;
  if (readField(frame.controller, kNormalDesc, normal) && normal && vptrMatch(normal, base, kRawDescVptr))
    frame.normalDesc = normal;
  EquipmentFrame uv;
  if (readUvIdentity(base, frame, uv)) {
    frame.uvItem = uv.uvItem; frame.uvProxy = uv.uvProxy; frame.uvDesc = uv.uvDesc; frame.packedId = uv.packedId;
  }
}
PhaseSample currentPhase(std::uintptr_t base) noexcept {
  return sampleWorldPhase(NightBinding{base}, readSelfMemory, nullptr);
}
bool sameKnownPhase(std::uintptr_t base, const EquipmentFrame& frame) noexcept {
  if (!frame.phase.isReadable || frame.phase.phase == policy::WorldPhase::Unknown) return false;
  const auto current = currentPhase(base);
  return current.isReadable && current.rawPhase == frame.phase.rawPhase &&
         current.phase == frame.phase.phase && current.worldObject == frame.phase.worldObject;
}
bool sameNight(std::uintptr_t base, const EquipmentFrame& frame) noexcept {
  return frame.phase.phase == policy::WorldPhase::Night && sameKnownPhase(base, frame);
}
float inverseDuration(float duration) noexcept {
  return duration > 0.0f ? 1.0f / duration : std::numeric_limits<float>::max();
}
struct UvRates { float pair[2]; float fullyDrained; };
static_assert(sizeof(UvRates::pair) == 8, "two adjacent verified rates fit one bounded write");
bool sameRates(const UvRates& a, const UvRates& b) noexcept {
  return std::memcmp(a.pair, b.pair, sizeof(a.pair)) == 0 &&
         std::memcmp(&a.fullyDrained, &b.fullyDrained, sizeof(float)) == 0;
}
bool pristineUvRates(std::uintptr_t, const EquipmentFrame& frame, bool night, UvRates& output) noexcept {
  float duration[3]{};
  for (std::size_t i = 0; i < 3; ++i) {
    if (!readField(frame.uvDesc, kDurations[i].field, duration[i]) ||
        !std::isfinite(duration[i])) return false;
  }
  if (night) {
    duration[0] *= static_cast<float>(policy::FixedRules::nightUvDurationMultiplier);
    duration[1] /= static_cast<float>(policy::FixedRules::nightUvRechargeMultiplier);
    duration[2] /= static_cast<float>(policy::FixedRules::nightUvRecoveryMultiplier);
  }
  for (const auto value : duration) if (!std::isfinite(value)) return false;
  output.pair[0] = inverseDuration(duration[0]);
  output.pair[1] = inverseDuration(duration[1]);
  output.fullyDrained = inverseDuration(duration[2]);
  return std::isfinite(output.pair[0]) && std::isfinite(output.pair[1]) && std::isfinite(output.fullyDrained);
}
bool rateAddresses(const EquipmentFrame& frame, std::uintptr_t& pair, std::uintptr_t& full) noexcept {
  std::uintptr_t state = 0;
  return checkedAddress(frame.controller, kUvState, state) &&
         checkedAddress(state, 0x0c, pair) && checkedAddress(state, 0x1c, full);
}
bool writeRateSet(std::uintptr_t base, const EquipmentFrame& frame, const UvRates& rates) noexcept {
  std::uintptr_t pair = 0, full = 0; UvRates previous{};
  if (!rateAddresses(frame, pair, full) || !sameUv(base, frame) ||
      !readSelfMemory(nullptr, pair, previous.pair, sizeof(previous.pair)) ||
      !readSelfMemory(nullptr, full, &previous.fullyDrained, sizeof(previous.fullyDrained))) return false;
  if (sameRates(previous, rates)) return true;
  if (!writeSelfMemory(pair, rates.pair, sizeof(rates.pair))) return false;
  g_ratesTouched.store(true, std::memory_order_release);
  if (!writeSelfMemory(full, &rates.fullyDrained, sizeof(float))) {
    writeSelfMemory(pair, previous.pair, sizeof(previous.pair));
    return false;
  }
  return true;
}
bool synchronizeUvRates(std::uintptr_t base, const EquipmentFrame& frame, bool forceOriginal = false) noexcept {
  if (frame.uvDesc == 0 || !sameUv(base, frame)) return true;
  bool night = !forceOriginal && active() && sameNight(base, frame);
  UvRates rates{}, before{}; std::uintptr_t pair = 0, full = 0;
  if (!pristineUvRates(base, frame, night, rates) || !rateAddresses(frame, pair, full) ||
      !readSelfMemory(nullptr, pair, before.pair, sizeof(before.pair)) ||
      !readSelfMemory(nullptr, full, &before.fullyDrained, sizeof(float))) {
    g_rejects.fetch_add(1, std::memory_order_relaxed); return false;
  }
  if (sameRates(before, rates)) return true;
  if (!writeRateSet(base, frame, rates)) { g_rejects.fetch_add(1, std::memory_order_relaxed); return false; }
  if (night && (!active() || !sameNight(base, frame))) {
    UvRates originals{};
    if (sameUv(base, frame) && pristineUvRates(base, frame, false, originals) && writeRateSet(base, frame, originals)) {
      g_uvRestores.fetch_add(1, std::memory_order_relaxed); return true;
    }
    g_rejects.fetch_add(1, std::memory_order_relaxed); return false;
  }
  (night ? g_uvSyncs : g_uvRestores).fetch_add(1, std::memory_order_relaxed);
  return true;
}
std::uintptr_t targetRva(std::size_t index) noexcept {
  return index == 0 ? kUpdateRva : index == 1 ? kRefreshRva : kScaled[index - 2].rva;
}
template<class Function>
Function original(std::size_t index) noexcept {
  const auto saved = g_original[index].load(std::memory_order_acquire);
  return reinterpret_cast<Function>(saved ? saved : reinterpret_cast<void*>(g_base.load(std::memory_order_acquire) + targetRva(index)));
}
float multiplier(const GetterSpec& spec, bool uv) noexcept {
  switch (spec.kind) {
    case FieldKind::Brightness: return static_cast<float>(uv ? policy::FixedRules::nightUvBrightnessMultiplier : policy::FixedRules::nightLightBrightnessMultiplier);
    case FieldKind::Range: return static_cast<float>(uv ? policy::FixedRules::nightUvRangeMultiplier : policy::FixedRules::nightLightRangeMultiplier);
    case FieldKind::Angle: return static_cast<float>(uv ? policy::FixedRules::nightUvBeamMultiplier : policy::FixedRules::nightLightBeamMultiplier);
  }
  return 1.0f;
}
template<std::size_t I>
__declspec(noinline) float __fastcall hookScalar(void* descriptor) noexcept {
  CallScope scope;
  const float baseline = original<DescriptorFloat>(I + 2)(descriptor);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (!active() || !g_frame.insideUpdate || !std::isfinite(baseline) || baseline < 0.0f) return baseline;
  const auto base = g_base.load(std::memory_order_acquire);
  const auto raw = reinterpret_cast<std::uintptr_t>(descriptor);
  const bool normal = raw != 0 && raw == g_frame.normalDesc, uv = raw != 0 && raw == g_frame.uvDesc;
  if (normal == uv || (uv ? !sameNight(base, g_frame) : !sameKnownPhase(base, g_frame))) return baseline;
  std::uintptr_t normalAgain = 0; float field = 0.0f;
  if (!freshController(base, g_frame.controller, g_frame.player) || !vptrMatch(raw, base, kRawDescVptr) ||
      !readField(raw, kScaled[I].field, field) ||
      std::memcmp(&field, &baseline, sizeof(float)) != 0 ||
      (normal && (!readField(g_frame.controller, kNormalDesc, normalAgain) || normalAgain != raw)) ||
      (uv && !sameUv(base, g_frame)) || !active()) {
    g_rejects.fetch_add(1, std::memory_order_relaxed); return baseline;
  }
  const float factor = multiplier(kScaled[I], uv);
  if (factor == 1.0f) return baseline;
  const float result = baseline * factor;
  if (!std::isfinite(result)) return baseline;
  (uv ? g_uvOverrides : g_normalOverrides).fetch_add(1, std::memory_order_relaxed);
  return result;
}
__declspec(noinline) void __fastcall hookUpdate(void* controllerObject, float deltaSeconds) noexcept {
  CallScope scope; FrameScope frameScope;
  const auto base = g_base.load(std::memory_order_acquire);
  const auto controller = reinterpret_cast<std::uintptr_t>(controllerObject);
  if (g_state.load(std::memory_order_acquire) == EquipmentHookState::Running &&
      std::isfinite(deltaSeconds) && deltaSeconds >= 0.0f &&
      freshController(base, controller, 0, &g_frame.player)) {
    g_frame.controller = controller; g_frame.phase = currentPhase(base); g_frame.insideUpdate = true;
    if (!g_frame.phase.isReadable || g_frame.phase.phase == policy::WorldPhase::Unknown)
      g_unknownPhase.fetch_add(1, std::memory_order_relaxed);
    refreshDescriptors(base, g_frame);
    synchronizeUvRates(base, g_frame);
  }
  original<EquipmentUpdate>(0)(controllerObject, deltaSeconds);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (g_frame.insideUpdate && freshController(base, controller, g_frame.player)) {
    refreshDescriptors(base, g_frame);
    synchronizeUvRates(base, g_frame);
  }
}
__declspec(noinline) void __fastcall hookUvRefresh(void* controllerObject) noexcept {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope scope;
  original<UvRefresh>(1)(controllerObject);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  const auto base = g_base.load(std::memory_order_acquire);
  const auto controller = reinterpret_cast<std::uintptr_t>(controllerObject);
  if (!g_frame.insideUpdate || g_frame.controller != controller ||
      caller != base + kRefreshReturnRva ||
      !freshController(base, controller, g_frame.player)) return;
  refreshDescriptors(base, g_frame);
  synchronizeUvRates(base, g_frame);
}
bool restoreFreshUvRates() noexcept {
  if (!g_ratesTouched.load(std::memory_order_acquire)) return true;
  const auto base = g_base.load(std::memory_order_acquire);
  const auto player = freshLocalPlayer(base);
  EquipmentFrame frame;
  if (!player || !readField(*player, kPlayerEquipment, frame.controller) ||
      !freshController(base, frame.controller, *player)) return true;
  frame.player = *player;
  refreshDescriptors(base, frame);
  return synchronizeUvRates(base, frame, true);
}
bool removeOwn() noexcept {
  return removeGroupOwned(g_owned, g_original, kTargetCount, g_callLock, g_inFlight, g_lastStatus,
                          g_ownedCount, g_enabledCount, false, false, true, restoreFreshUvRates);
}
}  // namespace

bool startEquipmentHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(g_lifecycleBusy);
  if (g_stopRequested.load(std::memory_order_acquire)) return false;
  bool started = false;
  if (!g_startedOnce.compare_exchange_strong(started, true, std::memory_order_acq_rel)) {
    return g_state.load(std::memory_order_acquire) == EquipmentHookState::Running &&
           g_base.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(game) &&
           g_self.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(self);
  }
  g_state.store(EquipmentHookState::Starting, std::memory_order_release);
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  g_base.store(base, std::memory_order_release);
  g_self.store(reinterpret_cast<std::uintptr_t>(self), std::memory_order_release);
  std::uintptr_t address = 0;
  if (!game || !self || !allGuards(base) || !checkedAddress(base, kUpdateRva, address) ||
      !pinModule(game, address, true) || !pinModule(self, reinterpret_cast<std::uintptr_t>(&startEquipmentHooks))) {
    g_rejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(EquipmentHookState::Failed, std::memory_order_release); return false;
  }
  g_selfPinned.store(true, std::memory_order_release);
  if (!initGroupMinHook("equipment", g_lastStatus)) {
    g_state.store(EquipmentHookState::Failed, std::memory_order_release); return false;
  }
  void* targets[kTargetCount]{};
  for (std::size_t i = 0; i < kTargetCount; ++i)
    if (checkedAddress(base, targetRva(i), address)) targets[i] = reinterpret_cast<void*>(address);
  void* detours[kTargetCount] = {
    reinterpret_cast<void*>(&hookUpdate), reinterpret_cast<void*>(&hookUvRefresh),
    reinterpret_cast<void*>(&hookScalar<0>), reinterpret_cast<void*>(&hookScalar<1>),
    reinterpret_cast<void*>(&hookScalar<2>), reinterpret_cast<void*>(&hookScalar<3>),
    reinterpret_cast<void*>(&hookScalar<4>), reinterpret_cast<void*>(&hookScalar<5>),
    reinterpret_cast<void*>(&hookScalar<6>), reinterpret_cast<void*>(&hookScalar<7>),
    reinterpret_cast<void*>(&hookScalar<8>), reinterpret_cast<void*>(&hookScalar<9>),
  };
  const bool complete = installOwned("equipment", g_owned, g_original, targets, detours, kTargetCount,
                                     g_lastStatus, g_ownedCount, g_enabledCount);
  if (!complete || g_stopRequested.load(std::memory_order_acquire)) {
    const auto failure = g_lastStatus.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release); removeOwn();
    g_lastStatus.store(failure, std::memory_order_relaxed);
    g_state.store(EquipmentHookState::Failed, std::memory_order_release); return false;
  }
  g_state.store(EquipmentHookState::Running, std::memory_order_release);
  g_active.store(g_requestedActive.load(std::memory_order_acquire), std::memory_order_release);
  return true;
}
bool stopEquipmentHooks() noexcept {
  const bool stopped = stopGroupLifecycle(g_stopRequested, g_requestedActive, g_active,
                                          g_lifecycleBusy, g_state, removeOwn);
  if (stopped) g_ratesTouched.store(false, std::memory_order_release);
  return stopped;
}
void setEquipmentHooksActive(bool enabled) noexcept {
  setGroupActive(enabled, g_stopRequested, g_requestedActive, g_active, g_state);
}
EquipmentHookDiagnostics equipmentHookDiagnostics() noexcept {
  EquipmentHookDiagnostics r;
  fillCommonDiagnostics(r, g_state, active(), g_selfPinned, g_ownedCount, g_enabledCount,
                        g_inFlight, g_lastStatus, g_originalCalls.load(std::memory_order_relaxed));
  r.normalGetterOverrides = g_normalOverrides.load(std::memory_order_relaxed);
  r.uvGetterOverrides = g_uvOverrides.load(std::memory_order_relaxed);
  r.uvRateSynchronizations = g_uvSyncs.load(std::memory_order_relaxed);
  r.uvRateRestorations = g_uvRestores.load(std::memory_order_relaxed);
  r.guardRejects = g_rejects.load(std::memory_order_relaxed);
  r.unknownPhaseSkips = g_unknownPhase.load(std::memory_order_relaxed);
  return r;
}
}  // namespace dying_light::runtime
