#include "volatile_grab_hooks.hpp"
#include "hook_common.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

extern "C" {
void* DyingLightVolatileGrabCompareContinue = nullptr;
void DyingLightVolatileGrabCompareStub();
float DyingLightVolatileGrabThreshold(void*, float, float) noexcept;
}

namespace dying_light::runtime {
namespace {
using namespace hook_common;
using PairEntry = bool (__fastcall*)(void*, bool, void*, int);
using Eligibility = bool (__fastcall*)(void*, void*, int);
using GrabClockFn = std::uint64_t (*)() noexcept;
constexpr std::uintptr_t kPair = addresses::game::volatile_grab::kPairEntryRva;
constexpr std::uintptr_t kEligibility = addresses::game::volatile_grab::kEligibilityRva;
constexpr std::uintptr_t kCompare = addresses::game::volatile_grab::kCompareRva;
constexpr std::uintptr_t kCompareContinue = addresses::game::volatile_grab::kCompareContinueRva;
constexpr std::uintptr_t kVolatileVptr = addresses::game::volatile_grab::kVolatileVptrRva;
constexpr std::uintptr_t kPrimeVptr = addresses::game::volatile_grab::kPrimeVptrRva;
constexpr std::uint32_t kEnemyGrabAllowPercent = 15u;
constexpr std::uint64_t kEnemyGrabDenyCooldownMs = 8000ull;
constexpr std::uint64_t kAllowWindowMs = 1200ull, kPostGrabGraceMs = 10000ull;
constexpr std::size_t kLatchCapacity = 64, kTargetCount = 3;
constexpr std::uint8_t kPairBytes[] = {0x48,0x89,0x5c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x41,0x8b,0xd9};
constexpr std::uint8_t kEligibilityBytes[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18};
constexpr std::uint8_t kCompareBytes[] = {0x0f,0x2f,0xf0,0x0f,0x28,0x74,0x24,0x20,0x77,0x0d,0xb0,0x01};
constexpr ByteSite kSpecs[] = {
  {kPair, kPairBytes, sizeof(kPairBytes)},
  {kEligibility, kEligibilityBytes, sizeof(kEligibilityBytes)},
  {kCompare, kCompareBytes, sizeof(kCompareBytes)},
};
OwnedHook g_owned[kTargetCount]{};
std::atomic<void*> g_original[kTargetCount]{};
std::atomic<std::uintptr_t> g_base{0};
std::atomic<VolatileGrabHookState> g_state{VolatileGrabHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requested{true}, g_stopping{false}, g_pinned{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_calls{0};
std::atomic<std::int32_t> g_status{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0}, g_rejects{0}, g_decisions{0}, g_allowed{0}, g_blocked{0};
std::atomic<std::uint64_t> g_nativeAccepted{0}, g_nativeDenied{0}, g_otherLocalRequests{0}, g_otherLocalNativeAccepted{0};
std::atomic<std::uint64_t> g_otherDecisions{0}, g_otherAllowed{0}, g_otherBlocked{0}, g_cooldownBlocked{0};
std::atomic<std::uint64_t> g_sharedComparisons{0}, g_sharedPassed{0}, g_sharedDenied{0}, g_volatileComparisons{0}, g_lastSharedPair{0};
std::atomic<std::uint64_t> g_generation{0}, g_sequence{0};
std::atomic_flag g_lifecycle = ATOMIC_FLAG_INIT;
SRWLOCK g_callLock = SRWLOCK_INIT, g_throttleLock = SRWLOCK_INIT;
struct AttackerLatch { std::uintptr_t actor = 0; std::uint64_t expireMs = 0; bool allowed = false, valid = false; };
std::array<AttackerLatch, kLatchCapacity> g_latches{};
std::uint64_t g_lastGrabActiveMs = 0;
std::uint64_t g_pauseStartMs = 0;
bool g_throttlePaused = false;
std::uint64_t defaultGrabClockMs() noexcept { return GetTickCount64(); }
std::atomic<GrabClockFn> g_grabClock{&defaultGrabClockMs};
thread_local std::uint32_t g_depth = 0;
struct Context { void* player = nullptr; std::uint64_t generation = 0; };
thread_local Context g_context;

struct CallScope : CallGuard { CallScope() noexcept : CallGuard(g_callLock, g_calls, g_depth) {} };
struct ContextScope {
  Context saved;
  explicit ContextScope(void* player) noexcept : saved(g_context) { g_context = {player, g_generation.load()}; }
  ~ContextScope() { g_context = saved; }
};

template<class T> bool read(void* p, std::size_t offset, T& out) noexcept {
  return readField(reinterpret_cast<std::uintptr_t>(p), offset, out);
}
bool enabled() noexcept { return g_active.load() && !g_stopping.load() && g_state.load() == VolatileGrabHookState::Running; }
std::uint64_t nowGrabMs() noexcept {
  const auto fn = g_grabClock.load(std::memory_order_acquire);
  return fn ? fn() : defaultGrabClockMs();
}
void clearThrottleState() noexcept {
  ExclusiveLock lock(g_throttleLock);
  g_latches.fill(AttackerLatch{}); g_lastGrabActiveMs = 0;
  g_throttlePaused = false;
}
void updateThrottlePause(GenerationChange change) noexcept {
  const auto now = nowGrabMs();
  ExclusiveLock lock(g_throttleLock);
  if (change.reason == GenerationReason::Pause) {
    if (!g_throttlePaused) g_pauseStartMs = now >= change.gapMs ? now - change.gapMs : now;
    g_throttlePaused = true;
  } else if (g_throttlePaused) {
    const auto elapsed = now > g_pauseStartMs ? now - g_pauseStartMs : 0;
    if (g_lastGrabActiveMs && g_lastGrabActiveMs <= g_pauseStartMs) g_lastGrabActiveMs += elapsed;
    for (auto& latch : g_latches) {
      if (latch.valid && latch.expireMs > g_pauseStartMs) latch.expireMs += elapsed;
    }
    g_throttlePaused = false;
  }
}
void recordGrabActive(std::uint64_t nowMs) noexcept {
  ExclusiveLock lock(g_throttleLock);
  if (g_throttlePaused) nowMs = g_pauseStartMs;
  if (nowMs > g_lastGrabActiveMs) g_lastGrabActiveMs = nowMs;
}
void setAttackerLatchLocked(std::uintptr_t actor, std::uint64_t nowMs, std::uint64_t expireMs, bool allowed) noexcept {
  if (!actor) return;
  std::size_t victim = 0; std::uint64_t earliest = UINT64_MAX;
  for (std::size_t i = 0; i < g_latches.size(); ++i) {
    if (g_latches[i].valid && g_latches[i].actor == actor) { g_latches[i] = {actor, expireMs, allowed, true}; return; }
    if (!g_latches[i].valid || g_latches[i].expireMs <= nowMs) { victim = i; earliest = 0; }
    else if (earliest != 0 && g_latches[i].expireMs < earliest) { earliest = g_latches[i].expireMs; victim = i; }
  }
  g_latches[victim] = {actor, expireMs, allowed, true};
}
void recordGrabAccepted(void* actor, std::uint64_t nowMs) noexcept {
  ExclusiveLock lock(g_throttleLock);
  if (g_throttlePaused) nowMs = g_pauseStartMs;
  if (nowMs > g_lastGrabActiveMs) g_lastGrabActiveMs = nowMs;
  setAttackerLatchLocked(reinterpret_cast<std::uintptr_t>(actor), nowMs, nowMs + kEnemyGrabDenyCooldownMs, false);
}
bool isEnemyGrabKind(int kind) noexcept { return (kind >= -1 && kind <= 6) || (kind >= 17 && kind <= 22); }
bool moduleMatches(void* actor, std::size_t slot, std::uintptr_t expectedVptr) noexcept {
  void* module = nullptr; void* owner = nullptr; std::uintptr_t vptr = 0; float disabled = 1;
  return read(actor, slot, module) && module && read(module, 0, vptr) &&
         vptr == g_base.load() + expectedVptr && read(module, 0x40, owner) && owner == actor &&
         read(module, 0x4c, disabled) && disabled == 0.0f;
}
bool ordinaryVolatile(void* actor) noexcept {
  return moduleMatches(actor, 0xd80, kVolatileVptr) || moduleMatches(actor, 0xd40, kPrimeVptr);
}
bool inspectLocalPlayerGrabState(void* player, bool& grabActive) noexcept {
  grabActive = false;
  std::uintptr_t vptr = 0; void* state = nullptr; std::uint8_t active = 1;
  const auto base = g_base.load();
  const auto local = freshLocalPlayer(base);
  if (!local || *local != reinterpret_cast<std::uintptr_t>(player) ||
      !read(player, 0, vptr) ||
      (vptr != base + addresses::game::player::kVtableRva && vptr != base + addresses::game::player::kVtableAltRva) ||
      !read(player, 0xbb8, state) || !state || !read(state, 0x10, active)) return false;
  grabActive = active != 0;
  return true;
}
bool newPlayerGrab(void* player) noexcept {
  bool grabActive = false;
  if (!inspectLocalPlayerGrabState(player, grabActive)) return false;
  if (grabActive) { recordGrabActive(nowGrabMs()); return false; }
  return true;
}
bool nextAllow(std::uint32_t allowPercent) noexcept {
  std::uint64_t z = g_sequence.fetch_add(0x9e3779b97f4a7c15ull) + 0x9e3779b97f4a7c15ull;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return ((z ^ (z >> 31)) % 100ull) < allowPercent;
}
enum class GateVerdict { AllowFresh, AllowCached, DenyFresh, DenyCooldown };
bool verdictAllowed(GateVerdict v) noexcept { return v == GateVerdict::AllowFresh || v == GateVerdict::AllowCached; }
GateVerdict evaluateAttackerGate(void* actor, std::uint64_t nowMs, bool rollOnMiss) noexcept {
  const auto key = reinterpret_cast<std::uintptr_t>(actor);
  ExclusiveLock lock(g_throttleLock);
  if (g_throttlePaused) nowMs = g_pauseStartMs;
  if (g_lastGrabActiveMs != 0 && nowMs >= g_lastGrabActiveMs && (nowMs - g_lastGrabActiveMs) < kPostGrabGraceMs)
    return GateVerdict::DenyCooldown;
  if (key != 0) {
    for (const auto& entry : g_latches)
      if (entry.valid && entry.actor == key && nowMs < entry.expireMs)
        return entry.allowed ? GateVerdict::AllowCached : GateVerdict::DenyCooldown;
  }
  if (!rollOnMiss) return GateVerdict::AllowCached;
  const bool allow = nextAllow(kEnemyGrabAllowPercent);
  const auto duration = allow ? kAllowWindowMs : kEnemyGrabDenyCooldownMs;
  setAttackerLatchLocked(key, nowMs, nowMs + duration, allow);
  return allow ? GateVerdict::AllowFresh : GateVerdict::DenyFresh;
}
bool applyGrabVerdict(GateVerdict verdict, std::atomic<std::uint64_t>& decisions,
                      std::atomic<std::uint64_t>& allowed, std::atomic<std::uint64_t>& blocked) noexcept {
  if (!verdictAllowed(verdict)) {
    if (verdict == GateVerdict::DenyFresh) {
      decisions.fetch_add(1, std::memory_order_relaxed);
      blocked.fetch_add(1, std::memory_order_relaxed);
    } else {
      g_cooldownBlocked.fetch_add(1, std::memory_order_relaxed);
    }
    return false;
  }
  if (verdict == GateVerdict::AllowFresh) {
    decisions.fetch_add(1, std::memory_order_relaxed);
    allowed.fetch_add(1, std::memory_order_relaxed);
  }
  return true;
}
template<class F> F originalFn(std::size_t index) noexcept {
  const auto saved = g_original[index].load(std::memory_order_acquire);
  return reinterpret_cast<F>(saved ? saved : reinterpret_cast<void*>(g_base.load() + kSpecs[index].rva));
}
bool __fastcall pairDetour(void* actor, bool begin, void* target, int kind) {
  CallScope call;
  auto original = originalFn<PairEntry>(0);
  if (!enabled()) { g_rejects.fetch_add(1); g_originalCalls.fetch_add(1); return original(actor, begin, target, kind); }
  const auto nowMs = nowGrabMs();
  if (!begin) {
    bool grabActive = false;
    if (inspectLocalPlayerGrabState(target, grabActive) && grabActive) recordGrabActive(nowMs);
    g_rejects.fetch_add(1); g_originalCalls.fetch_add(1); return original(actor, begin, target, kind);
  }
  if (!isEnemyGrabKind(kind) || !newPlayerGrab(target)) {
    g_rejects.fetch_add(1); g_originalCalls.fetch_add(1); return original(actor, begin, target, kind);
  }
  if (ordinaryVolatile(actor)) {
    if (!applyGrabVerdict(evaluateAttackerGate(actor, nowMs, true), g_decisions, g_allowed, g_blocked)) return false;
    ContextScope context(target); g_originalCalls.fetch_add(1);
    const auto result = original(actor, begin, target, kind);
    if (result) { g_nativeAccepted.fetch_add(1, std::memory_order_relaxed); recordGrabAccepted(actor, nowMs); }
    else g_nativeDenied.fetch_add(1, std::memory_order_relaxed);
    return result;
  }
  g_otherLocalRequests.fetch_add(1, std::memory_order_relaxed);
  if (!applyGrabVerdict(evaluateAttackerGate(actor, nowMs, true), g_otherDecisions, g_otherAllowed, g_otherBlocked))
    return false;
  ContextScope context(target);
  g_rejects.fetch_add(1); g_originalCalls.fetch_add(1);
  const auto result = original(actor, begin, target, kind);
  if (result) { g_otherLocalNativeAccepted.fetch_add(1, std::memory_order_relaxed); recordGrabAccepted(actor, nowMs); }
  return result;
}
bool __fastcall eligibilityDetour(void* player, void* actor, int kind) {
  CallScope call;
  auto original = originalFn<Eligibility>(1);
  bool compensate = false;
  if (enabled() && isEnemyGrabKind(kind) && newPlayerGrab(player) && actor != nullptr) {
    const auto nowMs = nowGrabMs();
    if (!verdictAllowed(evaluateAttackerGate(actor, nowMs, false))) {
      g_cooldownBlocked.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    compensate = true;
  }
  ContextScope context(compensate ? player : nullptr);
  g_originalCalls.fetch_add(1);
  return original(player, actor, kind);
}
bool guards(std::uintptr_t base) noexcept {
  constexpr SlotSite slots[] = {
    {0x1702c80, 0x2e8, kPair}, {0x1702c80, 0x308, kEligibility}, {kVolatileVptr, 0x900, 0x2f7d40}
  };
  return bytesMatchAll(base, kSpecs) && slotMatchAll(base, slots);
}
}  // namespace

bool startVolatileGrabHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycle.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(g_lifecycle);
  if (g_stopping.load(std::memory_order_acquire)) return false;
  if (g_state.load() == VolatileGrabHookState::Running) return true;
  if (g_state.load() != VolatileGrabHookState::NeverStarted) return false;
  g_state.store(VolatileGrabHookState::Starting); g_base.store(reinterpret_cast<std::uintptr_t>(game));
  clearThrottleState();
  if (!game || !self || !guards(g_base.load()) ||
      !pinModule(self, reinterpret_cast<std::uintptr_t>(&startVolatileGrabHooks))) {
    g_state.store(VolatileGrabHookState::Failed); return false;
  }
  g_pinned.store(true);
  LARGE_INTEGER clock{}; QueryPerformanceCounter(&clock); g_sequence.store(static_cast<std::uint64_t>(clock.QuadPart));
  if (!initGroupMinHook("volatile_grab", g_status)) { g_state.store(VolatileGrabHookState::Failed); return false; }
  void* targets[] = {reinterpret_cast<void*>(g_base.load() + kPair), reinterpret_cast<void*>(g_base.load() + kEligibility),
                     reinterpret_cast<void*>(g_base.load() + kCompare)};
  void* detours[] = {reinterpret_cast<void*>(&pairDetour), reinterpret_cast<void*>(&eligibilityDetour),
                     reinterpret_cast<void*>(&DyingLightVolatileGrabCompareStub)};
  DyingLightVolatileGrabCompareContinue = reinterpret_cast<void*>(g_base.load() + kCompareContinue);
  const bool complete = installOwned("volatile_grab", g_owned, g_original, targets, detours, kTargetCount,
                                     g_status, g_ownedCount, g_enabledCount);
  if (!complete || g_stopping.load(std::memory_order_acquire)) {
    const auto failure = g_status.load(std::memory_order_relaxed);
    g_active.store(false, std::memory_order_release);
    removeGroupOwned(g_owned, g_original, kTargetCount, g_callLock, g_calls,
                     g_status, g_ownedCount, g_enabledCount);
    g_status.store(failure, std::memory_order_relaxed);
    g_state.store(VolatileGrabHookState::Failed); return false;
  }
  g_state.store(VolatileGrabHookState::Running); g_active.store(g_requested.load());
  return true;
}
bool stopVolatileGrabHooks() noexcept {
  g_generation.fetch_add(1);
  clearThrottleState();
  return stopGroupLifecycle(g_stopping, g_requested, g_active, g_lifecycle, g_state, []() noexcept {
    return removeGroupOwned(g_owned, g_original, kTargetCount, g_callLock, g_calls,
                            g_status, g_ownedCount, g_enabledCount);
  });
}
void setVolatileGrabHooksActive(bool active) noexcept {
  g_requested.store(active); g_generation.fetch_add(1); clearThrottleState();
  g_active.store(active && !g_stopping.load() && g_state.load() == VolatileGrabHookState::Running);
}
bool resetVolatileGrabHookGeneration(std::uint64_t generation, GenerationChange change) noexcept {
  if (g_state.load() == VolatileGrabHookState::Stopping) return false;
  g_generation.store(generation);
  if (change.reason == GenerationReason::Session) clearThrottleState();
  else updateThrottlePause(change);
  return true;
}
VolatileGrabHookDiagnostics volatileGrabHookDiagnostics() noexcept {
  VolatileGrabHookDiagnostics d;
  fillCommonDiagnostics(d, g_state, enabled(), g_pinned, g_ownedCount, g_enabledCount,
                        g_calls, g_status, g_originalCalls.load());
  d.guardRejects = g_rejects.load();
  d.decisions = g_decisions.load(); d.allowed = g_allowed.load(); d.blocked = g_blocked.load();
  d.nativeAccepted = g_nativeAccepted.load(); d.nativeDenied = g_nativeDenied.load();
  d.otherLocalRequests = g_otherLocalRequests.load(); d.otherLocalNativeAccepted = g_otherLocalNativeAccepted.load();
  d.otherDecisions = g_otherDecisions.load(); d.otherAllowed = g_otherAllowed.load();
  d.otherBlocked = g_otherBlocked.load(); d.cooldownBlocked = g_cooldownBlocked.load();
  d.sharedComparisons = g_sharedComparisons.load(); d.sharedPassed = g_sharedPassed.load();
  d.sharedDenied = g_sharedDenied.load(); d.volatileComparisons = g_volatileComparisons.load();
  const auto pair = g_lastSharedPair.load(std::memory_order_relaxed);
  const auto chance = static_cast<std::uint32_t>(pair), sample = static_cast<std::uint32_t>(pair >> 32);
  std::memcpy(&d.lastSharedChance, &chance, sizeof(chance)); std::memcpy(&d.lastSharedSample, &sample, sizeof(sample));
  return d;
}
}  // namespace dying_light::runtime

extern "C" float DyingLightVolatileGrabThreshold(void* player, float threshold, float sample) noexcept {
  using namespace dying_light::runtime;
  CallScope call;
  const bool compensated = enabled() && g_context.player == player && g_context.generation == g_generation.load() &&
      std::isfinite(threshold) && threshold >= -0.5f && threshold <= 1.0f;
  const float adjusted = compensated ? (threshold >= 0.5f ? 1.0f : threshold + 0.5f) : threshold;
  if (enabled() && std::isfinite(sample) && sample >= 0 && sample < 1 && std::isfinite(adjusted)) {
    const auto local = freshLocalPlayer(g_base.load());
    if (local && *local == reinterpret_cast<std::uintptr_t>(player)) {
      if (compensated) g_volatileComparisons.fetch_add(1, std::memory_order_relaxed);
      else {
        g_sharedComparisons.fetch_add(1, std::memory_order_relaxed);
        (sample <= adjusted ? g_sharedPassed : g_sharedDenied).fetch_add(1, std::memory_order_relaxed);
        std::uint32_t chanceBits = 0, sampleBits = 0;
        std::memcpy(&chanceBits, &adjusted, sizeof(chanceBits)); std::memcpy(&sampleBits, &sample, sizeof(sampleBits));
        g_lastSharedPair.store(static_cast<std::uint64_t>(sampleBits) << 32 | chanceBits, std::memory_order_relaxed);
      }
    }
  }
  return adjusted;
}
