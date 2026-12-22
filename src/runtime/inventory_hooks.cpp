#include "inventory_hooks.hpp"
#include "hook_common.hpp"
#include "night_probe.hpp"
#include "version_guard.hpp"
#include <array>
#include <atomic>
#include <cmath>

namespace dying_light::runtime {
namespace inventory_detail {
float ordinaryOpeningRate(float baseline, bool eligible) noexcept {
  if (!eligible || !std::isfinite(baseline) || baseline <= 0.0f) return baseline;
  const float result = baseline * 3.0f;
  return std::isfinite(result) ? result : baseline;
}
}  // namespace inventory_detail
namespace {
using namespace hook_common;
static_assert(sizeof(std::uintptr_t) == 8, "verified inventory binding is Win64 only");
using ContainerAction = std::uint64_t (__fastcall*)(void*, std::int32_t, const void*);
using ContainerState = void (__fastcall*)(void*, std::uint8_t);
using ContainerVisual = void (__fastcall*)(void*, std::int32_t, std::int32_t, std::uint8_t, std::uint8_t);
using AnimPlay = std::int32_t (__fastcall*)(void*, std::int32_t, const std::uint32_t*,
                                            std::int32_t, float, float, float);
using GetAnimBind = void* (__fastcall*)(void*);
constexpr std::uintptr_t kActionRva = addresses::game::containers::kActionRva;
constexpr std::uintptr_t kStateRva = addresses::game::containers::kStateRva;
constexpr std::uintptr_t kPlayRva = addresses::engine::kAnimPlayRva;
constexpr std::uintptr_t kComplexActionRva = addresses::game::containers::kComplexActionRva;
constexpr std::uintptr_t kVisualRva = addresses::game::containers::kVisualRva;
constexpr std::uintptr_t kContainerVptrRva = addresses::game::containers::kContainerVptrRva;
constexpr std::uintptr_t kContainerControlVptr = addresses::game::containers::kContainerControlVptr;
constexpr std::uintptr_t kContainerIgsVptr = addresses::game::containers::kContainerIgsVptr;
constexpr std::uintptr_t kComplexVptrRva = addresses::game::containers::kComplexVptrRva;
constexpr std::uintptr_t kComplexControlVptr = addresses::game::containers::kComplexControlVptr;
constexpr std::uintptr_t kComplexIgsVptr = addresses::game::containers::kComplexIgsVptr;
constexpr std::uintptr_t kComplexAreaVptrRva = addresses::game::containers::kComplexAreaVptrRva;
constexpr std::uintptr_t kComplexAreaControlVptr = addresses::game::containers::kComplexAreaControlVptr;
constexpr std::uintptr_t kComplexAreaIgsVptr = addresses::game::containers::kComplexAreaIgsVptr;
constexpr std::uintptr_t kAnimVptrRva = addresses::engine::kAnimVptrRva;
constexpr std::uintptr_t kGetAnimBindRva = addresses::engine::kGetAnimBindRva;
constexpr std::uintptr_t kGetAnimImportRva = addresses::game::player::kGetAnimImportRva;
constexpr std::uintptr_t kOpenPlayReturnRva = addresses::game::containers::kOpenPlayReturnRva;
constexpr std::uintptr_t kVisualPlayCallRva = addresses::game::containers::kVisualPlayCallRva;
constexpr std::uintptr_t kVisualPlayReturnRva = addresses::game::containers::kVisualPlayReturnRva;
constexpr std::uint8_t kContainerActionBytes[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x56,0x57,0x41,0x54};
constexpr std::uint8_t kContainerStateBytes[] = {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00};
constexpr std::uint8_t kComplexActionBytes[] = {0x41,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x49,0x8b,0xc0,0x4c,0x8b,0xf1,0x83};
constexpr std::uint8_t kVisualBytes[] = {0x48,0x89,0x5c,0x24,0x20,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x01,0x45};
constexpr std::uint8_t kAnimPlayBytes[] = {0x48,0x83,0xec,0x48,0x41,0x8b,0x00,0x4c,0x8d,0x44,0x24,0x70,0xf3,0x0f,0x10,0x05,0x68,0x31,0x7f,0x00};
constexpr std::uint8_t kOpenPlayCall[] = {0x41,0xff,0x92,0xd8,0x00,0x00,0x00};
constexpr std::uint8_t kGetAnimBytes[] = {0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x74,0x0a,0x48,0x8b,0x01,0x48,0xff,0xa0,0x38,0x07,0x00,0x00,0x33,0xc0,0xc3};
constexpr std::uint8_t kRateStore[] = {0xf3,0x41,0x0f,0x10,0x01,0xf3,0x0f,0x11,0x41,0x2c};
constexpr std::uint8_t kRateConsumer[] = {0xf3,0x0f,0x59,0x49,0x2c,0xf3,0x0f,0x59,0x48,0x18,0xf3,0x0f,0x58,0x49,0x28};
struct HookSpec { bool engine; std::uintptr_t rva; const std::uint8_t* bytes; std::size_t size; };
constexpr HookSpec kSpecs[] = {
  {false, kActionRva, kContainerActionBytes, sizeof(kContainerActionBytes)},
  {false, kStateRva, kContainerStateBytes, sizeof(kContainerStateBytes)},
  {true, kPlayRva, kAnimPlayBytes, sizeof(kAnimPlayBytes)},
  {false, kComplexActionRva, kComplexActionBytes, sizeof(kComplexActionBytes)},
  {false, kVisualRva, kVisualBytes, sizeof(kVisualBytes)}
};
constexpr std::size_t kTargetCount = sizeof(kSpecs) / sizeof(kSpecs[0]);
std::array<OwnedHook, kTargetCount> g_owned{};
std::array<std::atomic<void*>, kTargetCount> g_original{};
std::atomic<std::uintptr_t> g_base{0}, g_engine{0}, g_self{0};
std::atomic<InventoryHookState> g_state{InventoryHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requested{true}, g_stop{false}, g_startedOnce{false};
std::atomic<bool> g_pinned{false}, g_engineIdentity{false}, g_openBound{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_openScopes{0}, g_animationOverrides{0}, g_rejects{0}, g_unknown{0};
std::atomic_flag g_lifecycleBusy = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT;
thread_local std::uint32_t g_depth = 0;

struct CallScope : CallGuard { CallScope() noexcept : CallGuard(g_callLock, g_inFlight, g_depth, true) {} };

bool active() noexcept {
  return g_openBound.load(std::memory_order_acquire) &&
         isGroupActive(g_active, g_requested, g_stop, g_state);
}
template<class Function>
Function original(std::size_t index) noexcept {
  if (const auto saved = g_original[index].load(std::memory_order_acquire)) return reinterpret_cast<Function>(saved);
  const auto base = kSpecs[index].engine ? g_engine.load(std::memory_order_acquire) : g_base.load(std::memory_order_acquire);
  return reinterpret_cast<Function>(base + kSpecs[index].rva);
}
struct WorldLease { std::uintptr_t player = 0, world = 0; policy::WorldPhase phase = policy::WorldPhase::Unknown; };
bool currentLease(WorldLease& out) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  const auto player = freshLocalPlayer(base);
  const auto world = sampleWorldPhase(NightBinding{base}, readSelfMemory, nullptr);
  if (!world.isReadable || world.phase == policy::WorldPhase::Unknown) {
    g_unknown.fetch_add(1, std::memory_order_relaxed); return false;
  }
  if (!player) return false;
  out = {*player, world.worldObject, world.phase};
  return true;
}
bool sameLease(const WorldLease& saved) noexcept {
  WorldLease now;
  return active() && currentLease(now) && now.player == saved.player &&
         now.world == saved.world && now.phase == saved.phase;
}
struct OpenLease { WorldLease lease; std::uintptr_t container = 0, bind = 0; std::uint32_t anim = 0; };
thread_local OpenLease g_actionLease, g_animationLease, g_visualLease;
struct LocalScope {
  OpenLease& target; OpenLease saved;
  LocalScope(OpenLease& value, const OpenLease& replacement) noexcept : target(value), saved(value) { target = replacement; }
  ~LocalScope() { target = saved; }
};
bool ordinaryContainer(std::uintptr_t object, std::int32_t expectedState) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::int32_t state = 0, forced = 0; std::uintptr_t delegated = 0;
  return vptrMatch(object, base, kContainerVptrRva) && vptrMatch(object + 0x18, base, kContainerControlVptr) &&
         vptrMatch(object + 0x28, base, kContainerIgsVptr) &&
         readField(object, 0x338, state) && state == expectedState &&
         readField(object, 0x528, delegated) && delegated == 0 &&
         readField(object, 0x4f0, forced) && forced == -1;
}
bool ordinaryComplexContainer(std::uintptr_t object, std::int32_t expectedState) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  const bool standard = vptrMatch(object, base, kComplexVptrRva) &&
                        vptrMatch(object + 0x18, base, kComplexControlVptr) &&
                        vptrMatch(object + 0x28, base, kComplexIgsVptr);
  const bool area = !standard && vptrMatch(object, base, kComplexAreaVptrRva) &&
                    vptrMatch(object + 0x18, base, kComplexAreaControlVptr) &&
                    vptrMatch(object + 0x28, base, kComplexAreaIgsVptr);
  std::int32_t state = 0;
  return (standard || area) && readField(object, 0x338, state) && state == expectedState;
}
bool ordinaryOpenableContainer(std::uintptr_t object, std::int32_t expectedState) noexcept {
  return ordinaryContainer(object, expectedState) || ordinaryComplexContainer(object, expectedState);
}
bool localOpenContext(std::uintptr_t object, std::int32_t action, const void* context,
                      bool complex, OpenLease& out) noexcept {
  const auto match = [object, complex]() noexcept {
    return complex ? ordinaryComplexContainer(object, 2) : ordinaryContainer(object, 2);
  };
  if (action != 6 || !active() || !match() || !currentLease(out.lease)) return false;
  std::uintptr_t actor = 0; std::uint32_t mode = 0; std::uint8_t flags = 0;
  const auto address = reinterpret_cast<std::uintptr_t>(context);
  if (!address || !readField(address, 0, actor) || actor != out.lease.player ||
      !readField(address, 8, mode) || mode != 0 || !readField(address, 0x14, flags) || (flags & 4) != 0) return false;
  out.container = object;
  return true;
}
bool containerBind(const OpenLease& lease, std::uintptr_t& bind) noexcept {
  std::uintptr_t model = 0, vtable = 0, getter = 0;
  const auto engine = g_engine.load(std::memory_order_acquire);
  if (!sameLease(lease.lease) || !ordinaryOpenableContainer(lease.container, 1) ||
      !readField(lease.container, 8, model) || !model || !readField(model, 0, vtable) || !vtable ||
      !readField(vtable, 0x738, getter) || getter < engine + 0x1000 || getter >= engine + 0x7e3d91) return false;
  void* observed = nullptr;
  if (!sehCall(reinterpret_cast<GetAnimBind>(engine + kGetAnimBindRva), &observed,
               reinterpret_cast<void*>(lease.container)) || !observed) return false;
  bind = reinterpret_cast<std::uintptr_t>(observed);
  return vptrMatch(bind, engine, kAnimVptrRva) && sameLease(lease.lease) &&
         ordinaryOpenableContainer(lease.container, 1);
}
__declspec(noinline) std::uint64_t __fastcall hookContainerAction(void* object, std::int32_t action, const void* context) {
  CallScope scope;
  OpenLease local;
  if (localOpenContext(reinterpret_cast<std::uintptr_t>(object), action, context, false, local))
    g_openScopes.fetch_add(1, std::memory_order_relaxed);
  LocalScope scoped(g_actionLease, local);
  const auto result = original<ContainerAction>(0)(object, action, context);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  return result;
}
__declspec(noinline) std::uint64_t __fastcall hookComplexAction(void* object, std::int32_t action, const void* context) {
  CallScope scope;
  OpenLease local;
  if (localOpenContext(reinterpret_cast<std::uintptr_t>(object), action, context, true, local))
    g_openScopes.fetch_add(1, std::memory_order_relaxed);
  LocalScope scoped(g_actionLease, local);
  const auto result = original<ContainerAction>(3)(object, action, context);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  return result;
}
__declspec(noinline) void __fastcall hookContainerState(void* object, std::uint8_t silent) {
  CallScope scope;
  OpenLease local;
  const auto container = reinterpret_cast<std::uintptr_t>(object);
  if (active() && g_actionLease.container == container && sameLease(g_actionLease.lease) && ordinaryContainer(container, 1)) {
    local = g_actionLease;
    if (!readField(container, 0x4c4, local.anim) || !containerBind(local, local.bind)) local = OpenLease{};
  }
  LocalScope scoped(g_animationLease, local);
  original<ContainerState>(1)(object, silent);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
}
__declspec(noinline) void __fastcall hookContainerVisual(void* object, std::int32_t visualState,
    std::int32_t subState, std::uint8_t silent, std::uint8_t force) {
  CallScope scope;
  OpenLease local;
  const auto container = reinterpret_cast<std::uintptr_t>(object);
  if (silent == 0 && active() && g_actionLease.container == container &&
      sameLease(g_actionLease.lease) && ordinaryOpenableContainer(container, 1)) {
    local = g_actionLease;
    if (!containerBind(local, local.bind)) local = OpenLease{};
  }
  LocalScope scoped(g_visualLease, local);
  original<ContainerVisual>(4)(object, visualState, subState, silent, force);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
}
__declspec(noinline) std::int32_t __fastcall hookAnimPlay(void* bind, std::int32_t layer,
    const std::uint32_t* animation, std::int32_t loop, float blend, float speed, float start) {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope scope;
  const auto base = g_base.load(std::memory_order_acquire);
  const auto bindAddr = reinterpret_cast<std::uintptr_t>(bind);
  std::uint32_t requested = 0, current = 0;
  bool eligible = false;
  if (active() && layer == -1 && loop == 1 && blend == -1.0f && speed == 1.0f &&
      animation != nullptr && readSelfMemory(nullptr, reinterpret_cast<std::uintptr_t>(animation), &requested, sizeof(requested))) {
    if (caller == base + kOpenPlayReturnRva) {
      const auto lease = g_animationLease;
      eligible = lease.container != 0 && lease.container == g_actionLease.container &&
                 bindAddr == lease.bind && start == 0.0f &&
                 readField(lease.container, 0x4c4, current) && requested == current && requested == lease.anim &&
                 sameLease(lease.lease) && ordinaryContainer(lease.container, 1);
    } else if (caller == base + kVisualPlayReturnRva) {
      const auto lease = g_visualLease;
      eligible = lease.container != 0 && lease.container == g_actionLease.container &&
                 bindAddr == lease.bind && std::isfinite(start) && start >= 0.0f &&
                 sameLease(lease.lease) &&
                 ordinaryOpenableContainer(lease.container, 1);
    }
  }
  const float rate = inventory_detail::ordinaryOpeningRate(speed, eligible);
  if (rate != speed) g_animationOverrides.fetch_add(1, std::memory_order_relaxed);
  const auto result = original<AnimPlay>(2)(bind, layer, animation, loop, blend, rate, start);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  return result;
}
bool openingDependencyGuards(std::uintptr_t base, std::uintptr_t engine) noexcept {
  std::uintptr_t imported = 0;
  const auto exported = GetProcAddress(reinterpret_cast<HMODULE>(engine), "?GetAnimBind@IModelObject@@QEAAPEAVIAnimBind@@XZ");
  constexpr ByteSite engineSites[] = {
    {kGetAnimBindRva, kGetAnimBytes, sizeof(kGetAnimBytes)},
    {0xdef59, kRateStore, sizeof(kRateStore)},
    {0xdf2a0, kRateConsumer, sizeof(kRateConsumer)},
  };
  return slotMatch(base, kContainerVptrRva, 0x460, kActionRva) &&
         slotMatch(base, kContainerVptrRva, 0x610, 0xa78e00) &&
         slotMatch(base, kComplexVptrRva, 0x460, kComplexActionRva) &&
         slotMatch(base, kComplexVptrRva, 0x610, 0xa6dbf0) &&
         slotMatch(base, kComplexAreaVptrRva, 0x460, kComplexActionRva) &&
         slotMatch(base, kComplexAreaVptrRva, 0x610, 0xa6dbf0) &&
         slotMatch(engine, kAnimVptrRva, 0xd8, kPlayRva) &&
         bytesMatch(base, 0xa78f14, kOpenPlayCall) &&
         bytesMatch(base, kVisualPlayCallRva, kOpenPlayCall) &&
         bytesMatchAll(engine, engineSites) &&
         readField(base, kGetAnimImportRva, imported) && imported == engine + kGetAnimBindRva &&
         reinterpret_cast<std::uintptr_t>(exported) == imported;
}
bool removeOwn() noexcept {
  if (!disableOwned(g_owned.data(), kTargetCount, g_lastStatus, g_ownedCount, g_enabledCount) ||
      !TryAcquireSRWLockExclusive(&g_callLock)) return false;
  const bool complete = g_inFlight.load(std::memory_order_acquire) == 0 &&
      removeCreated(g_owned.data(), g_original.data(), kTargetCount, g_lastStatus, g_ownedCount, g_enabledCount);
  ReleaseSRWLockExclusive(&g_callLock);
  return complete;
}
}  // namespace

bool startInventoryHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(g_lifecycleBusy);
  if (g_stop.load(std::memory_order_acquire)) return false;
  bool started = false;
  if (!g_startedOnce.compare_exchange_strong(started, true, std::memory_order_acq_rel)) {
    return g_state.load(std::memory_order_acquire) == InventoryHookState::Running &&
           g_base.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(game) &&
           g_self.load(std::memory_order_acquire) == reinterpret_cast<std::uintptr_t>(self);
  }
  g_state.store(InventoryHookState::Starting, std::memory_order_release);
  const auto engineModule = GetModuleHandleW(L"engine_x64_rwdi.dll");
  const auto base = reinterpret_cast<std::uintptr_t>(game), engine = reinterpret_cast<std::uintptr_t>(engineModule);
  g_base.store(base, std::memory_order_release); g_engine.store(engine, std::memory_order_release);
  g_self.store(reinterpret_cast<std::uintptr_t>(self), std::memory_order_release);
  if (!game || !self || !validateGameIdentity(game)) {
    g_rejects.fetch_add(1, std::memory_order_relaxed);
    g_state.store(InventoryHookState::Failed, std::memory_order_release); return false;
  }
  const bool engineValid = engineModule && validateEngineIdentity(engineModule);
  g_engineIdentity.store(engineValid, std::memory_order_release);
  bool opening = engineValid && openingDependencyGuards(base, engine);
  for (std::size_t i = 0; i < kTargetCount && opening; ++i)
    opening = bytesMatch(kSpecs[i].engine ? engine : base, kSpecs[i].rva, kSpecs[i].bytes, kSpecs[i].size);
  if (!opening) {
    g_rejects.fetch_add(1u, std::memory_order_relaxed);
    g_state.store(InventoryHookState::Running, std::memory_order_release); return true;
  }
  if (!pinModule(game, base + kActionRva, true) || !pinModule(engineModule, engine + kPlayRva, true) ||
      !pinModule(self, reinterpret_cast<std::uintptr_t>(&startInventoryHooks))) {
    g_state.store(InventoryHookState::Failed, std::memory_order_release); return false;
  }
  g_pinned.store(true, std::memory_order_release);
  if (!initGroupMinHook("inventory", g_lastStatus)) {
    g_state.store(InventoryHookState::Failed, std::memory_order_release); return false;
  }
  void* targets[] = {reinterpret_cast<void*>(base + kActionRva), reinterpret_cast<void*>(base + kStateRva),
                     reinterpret_cast<void*>(engine + kPlayRva), reinterpret_cast<void*>(base + kComplexActionRva),
                     reinterpret_cast<void*>(base + kVisualRva)};
  void* detours[] = {reinterpret_cast<void*>(&hookContainerAction), reinterpret_cast<void*>(&hookContainerState),
                     reinterpret_cast<void*>(&hookAnimPlay), reinterpret_cast<void*>(&hookComplexAction),
                     reinterpret_cast<void*>(&hookContainerVisual)};
  const bool complete = installOwned("inventory", g_owned.data(), g_original.data(), targets, detours,
                                     kTargetCount, g_lastStatus, g_ownedCount, g_enabledCount);
  if (!complete || g_stop.load(std::memory_order_acquire)) {
    const auto failure = g_lastStatus.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release); removeOwn();
    g_lastStatus.store(failure, std::memory_order_relaxed);
    g_state.store(InventoryHookState::Failed, std::memory_order_release); return false;
  }
  g_openBound.store(true, std::memory_order_release);
  g_state.store(InventoryHookState::Running, std::memory_order_release);
  g_active.store(g_requested.load(std::memory_order_acquire), std::memory_order_release);
  return true;
}
bool stopInventoryHooks() noexcept {
  g_stop.store(true, std::memory_order_release); g_requested.store(false, std::memory_order_release);
  g_active.store(false, std::memory_order_release);
  if (g_lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(g_lifecycleBusy);
  g_state.store(InventoryHookState::Stopping, std::memory_order_release);
  if (!removeOwn()) return false;
  g_openBound.store(false, std::memory_order_release);
  g_state.store(InventoryHookState::Stopped, std::memory_order_release); return true;
}
void setInventoryHooksActive(bool value) noexcept {
  if (g_stop.load(std::memory_order_acquire)) return;
  setGroupActive(value, g_stop, g_requested, g_active, g_state);
}
InventoryHookDiagnostics inventoryHookDiagnostics() noexcept {
  InventoryHookDiagnostics d;
  fillCommonDiagnostics(d, g_state, active(), g_pinned, g_ownedCount, g_enabledCount,
                        g_inFlight, g_lastStatus, g_originalCalls.load());
  d.engineIdentity = g_engineIdentity.load();
  d.openingAnimationBound = g_openBound.load(); d.openingAnimationActive = d.active;
  d.ordinaryOpenScopes = g_openScopes.load();
  d.animationOverrides = g_animationOverrides.load(); d.guardRejects = g_rejects.load();
  d.unknownWorldSkips = g_unknown.load();
  return d;
}
}  // namespace dying_light::runtime
