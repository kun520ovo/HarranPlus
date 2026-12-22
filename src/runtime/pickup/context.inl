// Pickup hook targets (2 hooks: PlayerDI::UpdateControllers + AddCore), direct 40B NativeUseContext,
// adaptive two-speed cadence scheduler, and session lease management.
static_assert(sizeof(std::uintptr_t) == 8, "verified pickup binding is Win64 only");
using ControllerUpdate = void (__fastcall*)(void*, float);
using NativeConsumer = void (__fastcall*)(void*, void*, const void*);
using AddCore = std::uintptr_t (__fastcall*)(void*, void*, std::uint32_t, bool,
                                           std::uint32_t, void*);

constexpr std::uintptr_t kUpdateRva = addresses::game::pickup::kPlayerControllersUpdateRva;
constexpr std::uintptr_t kUpdateCallRva = addresses::game::pickup::kPlayerControllersCallRva;
constexpr std::uintptr_t kUpdateLoopRva = addresses::game::pickup::kPlayerControllersLoopRva;
constexpr std::uintptr_t kBuilderRva = addresses::game::pickup::kContextBuilderRva;
constexpr std::uintptr_t kConsumerRva = addresses::game::pickup::kConsumerRva;
constexpr std::uintptr_t kAddCoreRva = addresses::game::pickup::kAddCoreRva;
constexpr std::uintptr_t kGetLevelRva = addresses::engine::kGetLevelRva;
constexpr std::uintptr_t kControllerVptr = addresses::game::pickup::kInteractionCtrlVptrRva;
constexpr std::uintptr_t kCinematicCtrlVptr = addresses::game::pickup::kCinematicCtrlVptrRva;
constexpr std::uintptr_t kLockpickCtrlVptr = addresses::game::pickup::kLockpickCtrlVptrRva;
constexpr std::uintptr_t kControllerOffset = addresses::game::player::kInteractionOffset;
constexpr std::uintptr_t kCinematicCtrlOffset = 0xbc8;
constexpr std::uintptr_t kLockpickCtrlOffset = 0xc78;

// Startup-verified .rdata constants used by 0xd2d7a0 (InteractionController::BuildAndConsume)
// to populate the 40-byte POD UseContext directly on stack without hijacking 0xb9b930.
constexpr std::uintptr_t kUseMinDistRva = 0x1926bf4;
constexpr std::uintptr_t kUseMaxDistRva = 0x19273d0;
constexpr std::uintptr_t kUseConeRva    = 0x1928640;

struct NativeUseContext {
  std::uintptr_t player = 0;         // +0x00
  std::uint32_t  mode = 0;           // +0x08 (0 = primary interact)
  float          minDist = 0.1f;     // +0x0c (0x1926bf4)
  float          maxDist = 2.6f;     // +0x10 (0x19273d0)
  std::uint8_t   flags = 0;          // +0x14 (bit 2 == 0, clean zero)
  std::uint8_t   pad[3]{};           // +0x15..0x17
  float          cone[4] = {1.57079637f, 1.57079637f, 1.0f, 1.0f}; // +0x18..0x27 (0x1928640)
};
static_assert(sizeof(NativeUseContext) == 40 && offsetof(NativeUseContext, cone) == 0x18,
              "NativeUseContext must match native 40B stack layout");

struct PickupClock {
  using rep = std::int64_t;
  using period = std::nano;
  using duration = std::chrono::nanoseconds;
  using time_point = std::chrono::time_point<PickupClock>;
  [[maybe_unused]] static constexpr bool is_steady = true;
  static time_point now() noexcept {
    static std::atomic<std::int64_t> frequency{0};
    std::int64_t freq = frequency.load(std::memory_order_relaxed);
    if (freq == 0) {
      LARGE_INTEGER f{};
      freq = QueryPerformanceFrequency(&f) && f.QuadPart > 0 ? f.QuadPart : 10000000LL;
      frequency.store(freq, std::memory_order_relaxed);
    }
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    const std::int64_t whole = counter.QuadPart / freq;
    const std::int64_t rem = counter.QuadPart % freq;
    const std::int64_t frac = freq <= 1000000000LL
        ? (rem * 1000000000LL) / freq
        : static_cast<std::int64_t>(static_cast<double>(rem) * (1000000000.0 / static_cast<double>(freq)));
    return time_point(duration(whole * 1000000000LL + frac));
  }
};

constexpr auto kPickupWorkTime = std::chrono::microseconds(pickupWorkBudgetUs);
constexpr auto kPickupDispatchWindow = kPickupWorkTime - kPickupWorkTime / 8;
constexpr float kRadius = 10.0f;
constexpr float kBoxReleaseRadiusSq = 13.0f * 13.0f; // Hysteresis release radius for active boxes
constexpr float kMoveWakeDistSq = 0.35f * 0.35f;   // Wake fast scan mode when player moves >= 0.35m
constexpr float kIdleScanIntervalSec = 0.05f;      // Stationary idle patrol interval (20 Hz)
constexpr std::uint32_t kMaximumAttempts = 3;
constexpr std::uint32_t kMaximumObjects = 1024;
constexpr std::size_t   kHistoryCapacity = 2048;
constexpr std::size_t   kMaxActiveBoxes = 128;
constexpr std::size_t   kScanCapacity = 512;

constexpr std::uint8_t kUpdateBytes[] = {
  0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,
  0x57,0x48,0x83,0xec,0x40,0x80,0x79,0x50,0x00
};
constexpr std::uint8_t kUpdateCallBytes[] = {0xe8,0x18,0x98,0x03,0x00};
constexpr std::uint8_t kUpdateLoopBytes[] = {
  0x48,0x8b,0x85,0xb0,0x00,0x00,0x00,0x0f,0x28,0xcf,0x48,0x8b,0x0c,0xf8,0x48,0x8b,
  0x01,0xff,0x90,0x80,0x00,0x00,0x00,0x48,0xff,0xc7,0x48,0x83,0xff,0x2b,0x7c,0xdb
};
constexpr std::uint8_t kBuilderBytes[] = {
  0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x01,0x48,0x8b,0xf9,
  0x8b,0x59,0x68,0xff,0x50,0x20,0xf3,0x0f,0x10,0x05,0x36,0x94,0xbf,0x00,0x80,0x64,
  0x24,0x34,0xf0,0x48,0x83,0x7f,0x48,0x00,0xf3,0x0f,0x10,0x0d,0x00,0x9c,0xbf,0x00,
  0xf3,0x0f,0x11,0x44,0x24,0x2c,0x0f,0x28,0x05,0x63,0xae,0xbf,0x00,0x0f,0x11,0x44,
  0x24,0x38,0x48,0x89,0x44,0x24,0x20,0xf3,0x0f,0x11,0x4c,0x24,0x30,0x89,0x5c,0x24,
  0x28,0x74,0x06,0x48,0x8b,0x5f,0x50,0xeb,0x02,0x33,0xdb,0x48,0x8b,0x07,0x48,0x8b,
  0xcf,0xff,0x50,0x20,0x4c,0x8d,0x44,0x24,0x20,0x48,0x8b,0xd3,0x48,0x8b,0xc8,0xe8,
  0x1c,0xe1,0xe6,0xff,0x48,0x8b,0x5c,0x24,0x60,0x48,0x83,0xc4,0x50,0x5f,0xc3
};
static_assert(sizeof(kBuilderBytes) == 127, "full native builder proof for 40B NativeUseContext");
constexpr std::uint8_t kConsumerBytes[] = {
  0x48,0x85,0xd2,0x0f,0x84,0x02,0x02,0x00,0x00,0x55,0x56,0x57,0x48,0x83,0xec,0x40
};
constexpr std::uint8_t kAddCoreBytes[] = {
  0x44,0x88,0x4c,0x24,0x20,0x44,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10
};
constexpr std::uint8_t kOwnerGetterBytes[] = {0x48,0x8b,0x41,0x08,0xc3};
constexpr std::uint8_t kGetLevelBytes[] = {
  0x48,0x8b,0x41,0x20,0x48,0x8b,0x40,0x48,0x48,0x85,0xc0,0x74,0x08,0x48,0x8b,0x80,
  0xa8,0x00,0x00,0x00,0xc3,0xc3
};

using hook_common::OwnedHook;
using hook_common::ByteSite;
using hook_common::SlotSite;
using hook_common::readField;
using hook_common::bytesMatch;
using hook_common::bytesMatchAll;
using hook_common::vptrMatch;
using hook_common::slotMatch;
using hook_common::slotMatchAll;

constexpr std::size_t kTargetCount = 2;
constexpr std::size_t kUpdateHookIndex = 0;
constexpr std::size_t kAddCoreHookIndex = 1;
constexpr std::array<std::uintptr_t, kTargetCount> kTargetRvas = {
  kUpdateRva, kAddCoreRva
};
std::array<OwnedHook, kTargetCount> g_owned{};
std::array<std::atomic<void*>, kTargetCount> g_original{};
// Production keeps g_consumerOverride == nullptr and calls gamedll+0xb9b930 directly.
// Offline test harnesses may install a private consumer stub here without hooking 0xb9b930.
std::atomic<NativeConsumer> g_consumerOverride{nullptr};
NativeUseContext g_useContextTemplate{};

std::atomic<std::uintptr_t> g_base{0}, g_self{0}, g_engine{0};
std::atomic<PickupHookState> g_state{PickupHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requestedActive{true}, g_stopRequested{false};
std::atomic<bool> g_startedOnce{false}, g_selfPinned{false}, g_gamePinned{false}, g_enginePinned{false};
std::atomic<bool> g_engineIdentity{false}, g_contextBound{false}, g_enumerationBound{false};
std::atomic<bool> g_payloadBound{false}, g_receiptBound{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0}, g_gameThread{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_tickCalls{0};
std::atomic<std::uint64_t> g_borrowed{0}, g_scans{0}, g_candidates{0};
std::atomic<std::uint64_t> g_submitted{0}, g_success{0}, g_rejects{0}, g_contextSkips{0};
std::atomic<std::uint64_t> g_stale{0}, g_filter{0}, g_capacitySkips{0}, g_duplicates{0};
std::atomic<std::uint64_t> g_retrySkips{0}, g_unconfirmed{0}, g_generations{0};
std::atomic<std::uint64_t> g_timeDeferrals{0}, g_maxWorkUs{0}, g_maxUpdateReceipts{0};
std::atomic<std::uint64_t> g_overBudgetUpdates{0};
std::atomic<std::uint32_t> g_lastUnconfirmedId{0};

enum class TickSkip : std::size_t {
  Nested, MovementIdentity, NoPlayer, NonLocal, Inactive, Delta, MovementInactive,
  Interaction, World, Controller, Health, Level, LeaseChanged, Busy, Count
};
std::array<std::atomic<std::uint64_t>, static_cast<std::size_t>(TickSkip::Count)> g_tickSkips{};
std::atomic<std::uint64_t> g_acceptedTicks{0}, g_acceptedDeltaUs{0}, g_skippedDeltaUs{0};
std::atomic<std::uint64_t> g_threadHandoffs{0}, g_dueRetries{0};
std::atomic<std::uint64_t> g_nativeUpdateOverlaps{0};
std::atomic<std::uint64_t> g_publishedBudgetGeneration{0}, g_lastContendedPause{0};
std::atomic<std::uint64_t> g_deferredPauseResets{0};
std::atomic<std::uint64_t> g_positionSkips{0}, g_enumerationSkips{0}, g_teleportSkips{0};
std::atomic<std::uint64_t> g_distanceSkips{0}, g_coordinateSkips{0};
std::atomic<std::uint64_t> g_scanIntervalLastMs{0}, g_scanIntervalMaxMs{0};

std::array<std::atomic<std::uint64_t>, 10> g_recognized{};
std::atomic<std::uint64_t> g_boxOpenRequests{0}, g_boxesOpened{0}, g_boxOpenSkips{0};
std::atomic<std::uint64_t> g_searchRequests{0}, g_searchCompletions{0}, g_searchGateSkips{0};
std::atomic<std::uint64_t> g_classSkips{0}, g_stateSkips{0}, g_payloadSkips{0}, g_actionSkips{0};
std::atomic<std::uint64_t> g_generationSerial{1};
std::atomic<PickupGenerationObserver> g_generationObserver{nullptr};
std::atomic_flag g_lifecycleBusy = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT;
thread_local std::uint32_t g_callDepth = 0;
thread_local bool g_insideTick = false;

struct CallScope { hook_common::CallGuard guard{g_callLock, g_inFlight, g_callDepth, true}; };
struct TickScope {
  bool old = g_insideTick;
  TickScope() noexcept { g_insideTick = true; }
  ~TickScope() { g_insideTick = old; }
};

bool active() noexcept {
  return hook_common::isGroupActive(g_active, g_requestedActive, g_stopRequested, g_state);
}
template<class Function>
Function original(std::size_t index) noexcept {
  const auto trampoline = g_original[index].load(std::memory_order_acquire);
  if (trampoline != nullptr) return reinterpret_cast<Function>(trampoline);
  return reinterpret_cast<Function>(g_base.load(std::memory_order_acquire) + kTargetRvas[index]);
}
template<class Function>
Function gameFunction(std::uintptr_t rva) noexcept {
  return reinterpret_cast<Function>(g_base.load(std::memory_order_acquire) + rva);
}
void dispatchConsumer(std::uintptr_t player, std::uintptr_t target, const void* nativeContext) noexcept {
  auto* const fn = g_consumerOverride.load(std::memory_order_acquire);
  if (fn != nullptr) fn(reinterpret_cast<void*>(player), reinterpret_cast<void*>(target), nativeContext);
  else gameFunction<NativeConsumer>(kConsumerRva)(reinterpret_cast<void*>(player), reinterpret_cast<void*>(target), nativeContext);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
}

struct Lease {
  std::uintptr_t player = 0, controller = 0, level = 0;
  std::uint64_t generation = 0;
  DWORD thread = 0;
  std::uintptr_t world = 0;
  policy::WorldPhase phase = policy::WorldPhase::Unknown;
};
struct TickBudget {
  Lease identity;
  Lease pausedIdentity;
  PickupClock::time_point started{};
  std::uint32_t roundRobin = 0;
  std::uint32_t nextBoxProbe = 0;
  std::uint16_t resumeBoxSlot = 0;
  std::uint16_t resumeBoxToken = 0;
  ULONGLONG lastTick = 0;
  ULONGLONG lastScan = 0;
  std::uint64_t lastInvEpoch = 0;
  std::array<float, 3> lastPosition{};
  float idleAccumSec = 0.0f;
  bool hasPosition = false;
  bool pendingWork = false;
};
TickBudget g_budget;
std::atomic_flag g_tickBusy = ATOMIC_FLAG_INIT;
struct TickOwnerScope {
  bool held = !g_tickBusy.test_and_set(std::memory_order_acquire);
  TickOwnerScope() noexcept {
    if (held) g_gameThread.store(GetCurrentThreadId(), std::memory_order_release);
  }
  ~TickOwnerScope() {
    if (held) {
      g_gameThread.store(0, std::memory_order_release);
      g_tickBusy.clear(std::memory_order_release);
    }
  }
};
void skipTick(TickSkip reason, float delta) noexcept {
  g_tickSkips[static_cast<std::size_t>(reason)].fetch_add(1, std::memory_order_relaxed);
  if (std::isfinite(delta) && delta > 0.0f && delta <= 1.0f)
    g_skippedDeltaUs.fetch_add(static_cast<std::uint64_t>(delta * 1000000.0), std::memory_order_relaxed);
}

bool enumerationGuards(std::uintptr_t base, std::uintptr_t engine) noexcept;
bool payloadGuards(std::uintptr_t base) noexcept;
std::size_t activeBoxCount() noexcept;
bool readPlayerPositionRaw(std::uintptr_t player, std::array<float, 3>& position) noexcept;
__declspec(noinline) bool autoLoot(const void* nativeContext, const Lease& lease,
                                   const std::array<float, 3>* preReadPos = nullptr) noexcept;
std::uintptr_t observeNativeAdd(AddCore call, void* actor, void* payload, std::uint32_t origin,
                                bool inheritedFlag, std::uint32_t group, void* addContext) noexcept;

double distSq3(const std::array<float, 3>& a, const std::array<float, 3>& b) noexcept {
  const double dx = static_cast<double>(a[0]) - b[0];
  const double dy = static_cast<double>(a[1]) - b[1];
  const double dz = static_cast<double>(a[2]) - b[2];
  return dx * dx + dy * dy + dz * dz;
}
bool readPair(std::uintptr_t root, std::uintptr_t offset, std::uintptr_t& first, std::uintptr_t& second) noexcept {
  std::array<std::uint8_t, 16> raw{};
  if (!pickup_reads::readBlock(root + offset, raw)) return false;
  first = pickup_reads::fieldAt<std::uintptr_t>(raw, 0);
  second = pickup_reads::fieldAt<std::uintptr_t>(raw, 8);
  return true;
}
void fnvMix(std::uint64_t& hash, std::uint64_t value) noexcept {
  hash ^= value;
  hash *= 1099511628211ull;
}

bool freshController(std::uintptr_t base, std::uintptr_t controller, std::uintptr_t player) noexcept {
  std::uintptr_t owned = 0, owner = 0;
  return readField(player, kControllerOffset, owned) && owned == controller &&
         vptrMatch(controller, base, kControllerVptr) &&
         readField(controller, 8, owner) && owner == player;
}
std::uintptr_t currentLevel(std::uintptr_t base, std::uintptr_t player) noexcept {
  std::uintptr_t igs = 0, owner = 0, handle = 0, level = 0;
  return vptrMatch(player + 0x28, base, 0x1702250) && vptrMatch(player + 0x18, base, 0x17029e0) &&
         checkedAddress(player, 0x28, igs) && readField(igs, 0x20, owner) && owner != 0 &&
         readField(owner, 0x48, handle) && handle != 0 &&
         readField(handle, 0xa8, level) && level != 0 ? level : 0;
}
bool sampleLiveLease(std::uintptr_t base, std::uintptr_t controller, Lease& out, TickSkip* failure = nullptr) noexcept {
  const auto fail = [failure](TickSkip reason) { if (failure) *failure = reason; return false; };
  const auto world = sampleWorldPhase(NightBinding{base}, readSelfMemory, nullptr);
  if (!world.isReadable || world.phase == policy::WorldPhase::Unknown) return fail(TickSkip::World);
  const auto player = freshLocalPlayer(base);
  if (!player) return fail(TickSkip::NoPlayer);
  if (!freshController(base, controller, *player)) return fail(TickSkip::Controller);
  float health = 0.0f;
  if (!readField(*player, 0x125c, health) || !std::isfinite(health) || health <= 0.0f) return fail(TickSkip::Health);
  const auto level = currentLevel(base, *player);
  if (level == 0) return fail(TickSkip::Level);
  out.player = *player; out.controller = controller; out.level = level;
  out.thread = GetCurrentThreadId(); out.world = world.worldObject; out.phase = world.phase;
  return true;
}
bool makeLease(std::uintptr_t controller, Lease& lease, TickSkip* failure = nullptr) noexcept {
  return sampleLiveLease(g_base.load(std::memory_order_acquire), controller, lease, failure);
}
bool sameSession(const Lease& a, const Lease& b) noexcept {
  return a.player == b.player && a.controller == b.controller && a.level == b.level && a.world == b.world;
}
bool sameLifetime(const Lease& a, const Lease& b) noexcept { return sameSession(a, b) && a.phase == b.phase; }
bool sameIdentity(const Lease& a, const Lease& b) noexcept { return a.thread == b.thread && sameLifetime(a, b); }
bool validateLease(const Lease& lease) noexcept {
  if (!active() || !g_insideTick || GetCurrentThreadId() != lease.thread ||
      g_gameThread.load(std::memory_order_acquire) != lease.thread ||
      g_budget.identity.generation != lease.generation || !sameIdentity(lease, g_budget.identity)) return false;
  Lease live{};
  return sampleLiveLease(g_base.load(std::memory_order_acquire), lease.controller, live) && sameLifetime(live, lease);
}
std::uint64_t advanceGeneration(GenerationChange change = {}) noexcept {
  const auto next = g_generationSerial.fetch_add(1, std::memory_order_relaxed) + 1;
  g_generations.fetch_add(1, std::memory_order_relaxed);
  if (!resetHookGeneration(next, change.reason)) {
    g_rejects.fetch_add(1, std::memory_order_relaxed); return 0;
  }
  const auto observer = g_generationObserver.load(std::memory_order_acquire);
  if (observer) observer(next, change);
  return next;
}
void invalidateTick(GenerationReason reason = GenerationReason::Session, std::uint64_t gapMs = 0) noexcept {
  g_publishedBudgetGeneration.store(0, std::memory_order_release);
  const auto previous = g_budget.identity.player ? g_budget.identity : g_budget.pausedIdentity;
  if (previous.player && (g_budget.identity.player || reason != GenerationReason::Pause)) {
    advanceGeneration({reason, gapMs});
  }
  g_budget = TickBudget{};
  if (reason == GenerationReason::Pause) g_budget.pausedIdentity = previous;
  pickup_reads::invalidate();
}
void markContendedPause(std::uint64_t generation) noexcept {
  auto previous = g_lastContendedPause.load(std::memory_order_relaxed);
  while (previous < generation && !g_lastContendedPause.compare_exchange_weak(
      previous, generation, std::memory_order_release, std::memory_order_relaxed)) {}
}
bool pausePending(const Lease& lease) noexcept {
  return lease.generation != 0 && g_lastContendedPause.load(std::memory_order_acquire) == lease.generation;
}
void synchronizeHistory(const Lease& lease) noexcept;
bool nativeContextGate(const void* context, const Lease& lease) noexcept {
  std::uintptr_t actor = 0;
  std::uint32_t mode = std::numeric_limits<std::uint32_t>::max();
  std::uint8_t flags = 0;
  const auto address = reinterpret_cast<std::uintptr_t>(context);
  return context != nullptr && readField(address, 0, actor) && actor == lease.player &&
         readField(address, 8, mode) && mode == 0 && readField(address, 0x14, flags) &&
         (flags & 4) == 0 && validateLease(lease);
}

// Active direct-dispatch deadline tracker (replaces the old BorrowRequest / hookConsumer hijack).
struct ActiveDispatch {
  Lease lease;
  bool deferred = false;
};
thread_local ActiveDispatch* g_dispatch = nullptr;
bool deferDispatch() noexcept {
  if (!g_dispatch) return false;
  if (PickupClock::now() - g_budget.started >= kPickupDispatchWindow) g_dispatch->deferred = true;
  return g_dispatch->deferred;
}
struct DispatchScope {
  ActiveDispatch* old = g_dispatch;
  explicit DispatchScope(ActiveDispatch& state) noexcept { g_dispatch = &state; }
  ~DispatchScope() { g_dispatch = old; }
};

bool directDispatchLoot(const Lease& lease, const std::array<float, 3>& playerPos) noexcept {
  if (g_dispatch != nullptr || !g_contextBound.load(std::memory_order_acquire)) {
    g_contextSkips.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  NativeUseContext ctx = g_useContextTemplate;
  ctx.player = lease.player;
  ctx.mode = 0;
  ctx.flags = 0;
  g_borrowed.fetch_add(1, std::memory_order_relaxed);
  ActiveDispatch dispatch{lease, false};
  DispatchScope scope(dispatch);
  return autoLoot(&ctx, lease, &playerPos);
}

__declspec(noinline) std::uintptr_t __fastcall hookAddCore(
    void* actor, void* payload, std::uint32_t origin, bool inheritedFlag,
    std::uint32_t group, void* addContext) noexcept {
  CallScope scope;
  return observeNativeAdd(original<AddCore>(kAddCoreHookIndex), actor, payload, origin, inheritedFlag, group, addContext);
}

bool checkTeleportReset(const std::array<float, 3>& playerPos, bool* markHasMore = nullptr) noexcept {
  if (!g_budget.hasPosition || distSq3(playerPos, g_budget.lastPosition) <= 625.0) return false;
  // Decoupled teleport guard: reset pickup spatial state without forcing a global generation reset.
  g_teleportSkips.fetch_add(1, std::memory_order_relaxed);
  g_budget.hasPosition = false;
  g_budget.roundRobin = 0;
  if (markHasMore) *markHasMore = true;
  else g_budget.pendingWork = true;
  return true;
}

__declspec(noinline) void updatePickup(void* playerObject, float deltaSeconds) noexcept {
  CallScope callScope;
  g_tickCalls.fetch_add(1, std::memory_order_relaxed);
  const bool nested = g_insideTick;
  TickScope tick;
  const auto previousOwner = g_gameThread.load(std::memory_order_acquire);
  if (previousOwner && previousOwner != GetCurrentThreadId())
    g_nativeUpdateOverlaps.fetch_add(1, std::memory_order_relaxed);
  original<ControllerUpdate>(kUpdateHookIndex)(playerObject, deltaSeconds);
  const auto started = PickupClock::now();
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (nested) { skipTick(TickSkip::Nested, deltaSeconds); return; }
  if (g_stopRequested.load(std::memory_order_acquire)) {
    skipTick(TickSkip::Inactive, deltaSeconds);
    return;
  }
  const auto base = g_base.load(std::memory_order_acquire);
  const auto owner = reinterpret_cast<std::uintptr_t>(playerObject);
  std::uintptr_t interaction = 0;
  if (!owner || !vptrMatch(owner, base, GameLayout::playerVtableRva)) {
    skipTick(TickSkip::MovementIdentity, deltaSeconds); return;
  }
  const auto player = freshLocalPlayer(base);
  if (player && owner != *player) { skipTick(TickSkip::NonLocal, deltaSeconds); return; }
  const bool validDelta = std::isfinite(deltaSeconds) && deltaSeconds > 0.0f && deltaSeconds <= 1.0f;
  const auto pauseGeneration = player && !validDelta ? g_publishedBudgetGeneration.load(std::memory_order_acquire) : 0;
  TickOwnerScope ownerScope;
  if (!ownerScope.held) {
    if (pauseGeneration) markContendedPause(pauseGeneration);
    skipTick(TickSkip::Busy, deltaSeconds); return;
  }
  if (!player) {
    if (owner == g_budget.identity.player || owner == g_budget.pausedIdentity.player) invalidateTick();
    skipTick(TickSkip::NoPlayer, deltaSeconds);
    return;
  }
  if (pausePending(g_budget.identity)) {
    g_deferredPauseResets.fetch_add(1, std::memory_order_relaxed);
    invalidateTick(GenerationReason::Pause);
  }
  if (!active()) {
    skipTick(TickSkip::Inactive, deltaSeconds); invalidateTick(); return;
  }
  if (!validDelta) {
    skipTick(TickSkip::Delta, deltaSeconds);
    invalidateTick(deltaSeconds == 0.0f ? GenerationReason::Pause : GenerationReason::Session);
    return;
  }
  const auto controllerActive = [base](std::uintptr_t p, std::uintptr_t off, std::uintptr_t vptrRva) noexcept {
    std::uintptr_t ctrl = 0;
    std::uint8_t on = 0;
    return readField(p, off, ctrl) && ctrl != 0 && vptrMatch(ctrl, base, vptrRva) &&
           readField(ctrl, 0x10, on) && on != 0;
  };
  // Pause auto-pickup only during cutscenes and lockpicking minigames; all active
  // locomotion controllers (Move, Swim, Ladder, ZipLine, Rope, Vehicle, etc.) run freely.
  if (controllerActive(*player, kCinematicCtrlOffset, kCinematicCtrlVptr) ||
      controllerActive(*player, kLockpickCtrlOffset, kLockpickCtrlVptr)) {
    skipTick(TickSkip::MovementInactive, deltaSeconds);
    g_stale.fetch_add(1, std::memory_order_relaxed);
    float health = 0.0f;
    if (readField(*player, 0x125c, health) && health <= 0.0f) invalidateTick();
    else if (g_budget.identity.player == *player) g_budget.lastTick = GetTickCount64();
    return;
  }
  Lease lease;
  if (!readField(*player, kControllerOffset, interaction) || !interaction) {
    skipTick(TickSkip::Interaction, deltaSeconds);
    g_stale.fetch_add(1, std::memory_order_relaxed); invalidateTick(); return;
  }
  TickSkip leaseFailure = TickSkip::LeaseChanged;
  if (!makeLease(interaction, lease, &leaseFailure) || lease.player != owner) {
    skipTick(leaseFailure, deltaSeconds);
    g_stale.fetch_add(1, std::memory_order_relaxed); invalidateTick(); return;
  }
  const auto now = GetTickCount64();
  if (g_budget.lastTick != 0 && now > g_budget.lastTick && now - g_budget.lastTick > 1000)
    invalidateTick(GenerationReason::Pause, now - g_budget.lastTick);
  if (!sameLifetime(g_budget.identity, lease)) {
    const bool resuming = g_budget.pausedIdentity.player != 0;
    const auto& previous = resuming ? g_budget.pausedIdentity : g_budget.identity;
    auto reason = GenerationReason::Session;
    if (sameSession(previous, lease)) {
      reason = previous.phase != lease.phase ? GenerationReason::PhaseChange : GenerationReason::Resume;
    }
    synchronizeHistory(lease);
    const auto generation = advanceGeneration(reason);
    g_budget = TickBudget{};
    if (generation == 0) {
      g_publishedBudgetGeneration.store(0, std::memory_order_release);
      return;
    }
    lease.generation = generation;
    g_budget.identity = lease;
    g_budget.pendingWork = true;
    g_publishedBudgetGeneration.store(generation, std::memory_order_release);
  } else {
    lease.generation = g_budget.identity.generation;
    if (g_budget.identity.thread != lease.thread) g_threadHandoffs.fetch_add(1, std::memory_order_relaxed);
    g_budget.identity = lease;
  }
  g_budget.lastTick = now;
  g_acceptedTicks.fetch_add(1, std::memory_order_relaxed);
  g_acceptedDeltaUs.fetch_add(static_cast<std::uint64_t>(deltaSeconds * 1000000.0), std::memory_order_relaxed);
  pickup_reads::Scope readScope;
  g_budget.started = started;
  g_budget.idleAccumSec += deltaSeconds;

  std::array<float, 3> playerPos{};
  if (!readPlayerPositionRaw(lease.player, playerPos)) {
    g_positionSkips.fetch_add(1, std::memory_order_relaxed);
    g_stale.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (checkTeleportReset(playerPos)) return;
  const double movedSq = g_budget.hasPosition ? distSq3(playerPos, g_budget.lastPosition) : 0.0;
  const auto curInvEpoch = inventoryMutationEpoch();
  const bool shouldScan = !g_budget.hasPosition || movedSq >= kMoveWakeDistSq ||
                          g_budget.pendingWork || activeBoxCount() > 0 ||
                          curInvEpoch != g_budget.lastInvEpoch ||
                          g_budget.idleAccumSec >= kIdleScanIntervalSec;
  if (!shouldScan) return;

  g_budget.idleAccumSec = 0.0f;
  g_budget.lastInvEpoch = curInvEpoch;
  if (!directDispatchLoot(lease, playerPos)) {
    g_budget.pendingWork = true;
    g_dueRetries.fetch_add(1, std::memory_order_relaxed);
  }
}

__declspec(noinline) void __fastcall hookUpdate(void* playerObject, float deltaSeconds) noexcept {
  updatePickup(playerObject, deltaSeconds);
}

void* detour(std::size_t index) noexcept {
  void* const table[kTargetCount] = {
    reinterpret_cast<void*>(&hookUpdate),
    reinterpret_cast<void*>(&hookAddCore)
  };
  return index < kTargetCount ? table[index] : nullptr;
}
[[maybe_unused]] void updateCounts() noexcept {
  hook_common::updateCounts(g_owned.data(), kTargetCount, g_ownedCount, g_enabledCount);
}
bool removeOwn() noexcept {
  return hook_common::removeGroupOwned(
      g_owned.data(), g_original.data(), kTargetCount, g_callLock, g_inFlight,
      g_lastStatus, g_ownedCount, g_enabledCount, false, true, false);
}
bool contextGuards(std::uintptr_t base) noexcept {
  constexpr ByteSite sites[] = {
    {kUpdateRva, kUpdateBytes, sizeof(kUpdateBytes)},
    {kUpdateCallRva, kUpdateCallBytes, sizeof(kUpdateCallBytes)},
    {kUpdateLoopRva, kUpdateLoopBytes, sizeof(kUpdateLoopBytes)},
    {kBuilderRva, kBuilderBytes, sizeof(kBuilderBytes)},
    {kConsumerRva, kConsumerBytes, sizeof(kConsumerBytes)},
    {kAddCoreRva, kAddCoreBytes, sizeof(kAddCoreBytes)},
    {addresses::game::player::kOwnerGetterRva, kOwnerGetterBytes, sizeof(kOwnerGetterBytes)}
  };
  constexpr SlotSite slots[] = {
    {kControllerVptr, 0x20, addresses::game::player::kOwnerGetterRva},
    {kCinematicCtrlVptr, 0x20, addresses::game::player::kOwnerGetterRva},
    {kLockpickCtrlVptr, 0x20, addresses::game::player::kOwnerGetterRva}
  };
  if (!bytesMatchAll(base, sites) || !slotMatchAll(base, slots)) return false;
  NativeUseContext tpl{};
  if (!readField(base, kUseMinDistRva, tpl.minDist) || !std::isfinite(tpl.minDist) ||
      !readField(base, kUseMaxDistRva, tpl.maxDist) || !std::isfinite(tpl.maxDist) ||
      !readSelfMemory(nullptr, base + kUseConeRva, tpl.cone, sizeof(tpl.cone))) return false;
  for (float v : tpl.cone) if (!std::isfinite(v)) return false;
  g_useContextTemplate = tpl;
  return true;
}
