// Real Win32 workers exercise the production hook and native builder in the
// private scheduler world. Events choose the interleaving; no game is attached.
#ifndef DSH_PICKUP_SOURCE
#define DSH_CADENCE_CURRENT_RUNTIME
#endif
#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"

namespace cadence_fixture {
using namespace scheduler_fixture;
constexpr std::size_t kWorkers = 7;
constexpr DWORD kWaitMs = 10000;

struct Event {
  HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  Event() { CHECK(handle != nullptr); }
  ~Event() { CloseHandle(handle); }
  Event(const Event&) = delete;
  Event& operator=(const Event&) = delete;
  void signal() { CHECK(SetEvent(handle) != FALSE); }
  void wait() { CHECK(WaitForSingleObject(handle, kWaitMs) == WAIT_OBJECT_0); }
};

enum class Job { Tick, Validate, Stop };
struct Worker {
  Event go, done;
  HANDLE thread = nullptr;
  DWORD id = 0;
  Job job = Job::Tick;
  float delta = 0.0f;
  std::uintptr_t updateObject = 0;
  bool pending = false, snapshot = true, valid = false, clean = false;
  unsigned originals = 0;
  std::uintptr_t originalObject = 0;
  std::uint32_t originalDelta = 0;
  DWORD ownerAtOriginal = 0, ownerAfter = 0;
  TickBudget budget;
  Lease lease;
};
thread_local Worker* callingWorker = nullptr;

struct HeldCall {
  Event entered, resume;
  Lease lease;
  TickBudget budget;
  DWORD owner = 0;
};
HeldCall* heldConsumer = nullptr;
HeldCall* heldOriginal = nullptr;
bool cursorVector = false;
constexpr std::uint32_t kVectorCount = 31;

void checkBudget(const TickBudget& actual, const TickBudget& expected) {
  CHECK(actual.identity.player == expected.identity.player);
  CHECK(actual.identity.controller == expected.identity.controller);
  CHECK(actual.identity.level == expected.identity.level);
  CHECK(actual.identity.world == expected.identity.world);
  CHECK(actual.identity.phase == expected.identity.phase);
  CHECK(actual.identity.thread == expected.identity.thread);
  CHECK(actual.identity.generation == expected.identity.generation);
  CHECK(actual.started == expected.started && actual.roundRobin == expected.roundRobin);
  CHECK(actual.lastTick == expected.lastTick && actual.hasPosition == expected.hasPosition);
  CHECK(actual.lastPosition == expected.lastPosition);
}

void __fastcall workerOriginal(void* object, float delta) {
  CHECK(callingWorker != nullptr);
  auto& worker = *callingWorker;
  CHECK(GetCurrentThreadId() == worker.id);
  ++worker.originals;
  worker.originalObject = reinterpret_cast<std::uintptr_t>(object);
  std::memcpy(&worker.originalDelta, &delta, sizeof(delta));
  worker.ownerAtOriginal = g_gameThread.load();
  if (heldOriginal && heldOriginal->owner == worker.id) {
    heldOriginal->entered.signal();
    heldOriginal->resume.wait();
  }
}

void __fastcall workerConsumer(void* actor, void* target, const void* context) {
  CHECK(g_transaction != nullptr);
  const auto lease = g_transaction->lease;
  CHECK(validateLease(lease) && lease.thread == GetCurrentThreadId());
  CHECK(g_gameThread.load() == GetCurrentThreadId());
  auto stale = lease;
  ++stale.generation;
  CHECK(!validateLease(stale));
  if (heldConsumer) {
    heldConsumer->lease = lease;
    heldConsumer->budget = g_budget;
    heldConsumer->owner = GetCurrentThreadId();
    heldConsumer->entered.signal();
    heldConsumer->resume.wait();
    // A rejected overlapping tick must not mutate budget/history or release us.
    CHECK(g_gameThread.load() == heldConsumer->owner && validateLease(lease));
    checkBudget(g_budget, heldConsumer->budget);
  }
  scheduler_fixture::consumer(actor, target, context);
}

bool __fastcall workerRadius(void* level, NativeVector* output, const float* position,
                            float radius, const void* selector, bool flag, const int* kind) {
  CHECK(g_dispatch != nullptr && validateLease(g_dispatch->lease));
  CHECK(g_dispatch->lease.thread == GetCurrentThreadId());
  CHECK(g_gameThread.load() == GetCurrentThreadId());
  if (!cursorVector)
    return scheduler_fixture::findRadius(level, output, position, radius, selector, flag, kind);
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level);
  CHECK(position && radius == 10.0f && !selector && !flag && !kind);
  // Invalid controls consume the real candidate traversal budget without
  // needing 31 separately registered inventory objects or issuing receipts.
  auto* controls = static_cast<std::uintptr_t*>(std::calloc(kVectorCount, sizeof(std::uintptr_t)));
  CHECK(controls != nullptr);
  output->buffer = reinterpret_cast<std::uintptr_t>(controls);
  output->count = output->capacity = kVectorCount;
  return true;
}

DWORD WINAPI workerMain(void* argument) {
  auto& worker = *static_cast<Worker*>(argument);
  callingWorker = &worker;
  for (;;) {
    worker.go.wait();
    if (worker.job == Job::Stop) break;
    if (worker.job == Job::Validate) {
      // Set only the TLS nesting marker: even with it set, another scope's
      // otherwise valid lease must fail its thread/owner checks.
      TickScope scope;
      worker.valid = validateLease(worker.lease);
    } else {
      hookUpdate(reinterpret_cast<void*>(worker.updateObject), worker.delta);
      // Never read a non-atomic budget after a contended tick while its owner
      // may still be running. Serial jobs snapshot only after hookUpdate returns.
      if (worker.snapshot) worker.budget = g_budget;
    }
    worker.ownerAfter = g_gameThread.load();
    worker.clean = !g_insideTick && !g_dispatch && !g_transaction && g_callDepth == 0;
    worker.done.signal();
  }
  callingWorker = nullptr;
  return 0;
}

struct Workers {
  std::array<Worker, kWorkers> values;
  unsigned deferredScans = 0;
  Workers() {
    for (std::size_t i = 0; i < kWorkers; ++i) {
      auto& worker = values[i];
      worker.thread = CreateThread(nullptr, 0, workerMain, &worker, 0, &worker.id);
      CHECK(worker.thread && worker.id && worker.id != GetCurrentThreadId());
      for (std::size_t j = 0; j < i; ++j) CHECK(worker.id != values[j].id);
    }
  }
  ~Workers() {
    for (auto& worker : values) {
      CHECK(!worker.pending);
      worker.job = Job::Stop;
      worker.go.signal();
    }
    for (auto& worker : values) {
      CHECK(WaitForSingleObject(worker.thread, kWaitMs) == WAIT_OBJECT_0);
      DWORD code = 1;
      CHECK(GetExitCodeThread(worker.thread, &code) && code == 0);
      CloseHandle(worker.thread);
    }
  }
  void start(std::size_t index, float delta, bool snapshot = true, std::uintptr_t object = movement) {
    auto& worker = values[index];
    CHECK(!worker.pending);
    worker.job = Job::Tick; worker.delta = delta; worker.snapshot = snapshot; worker.updateObject = object;
    worker.pending = true; worker.go.signal();
  }
  Worker& wait(std::size_t index) {
    auto& worker = values[index];
    CHECK(worker.pending);
    worker.done.wait(); worker.pending = false;
    CHECK(worker.clean);
    return worker;
  }
  Worker& step(std::size_t index, float delta) {
    const auto before = values[index].originals;
    start(index, delta);
    auto& worker = wait(index);
    std::uint32_t bits = 0; std::memcpy(&bits, &delta, sizeof(delta));
    CHECK(worker.originals == before + 1 && worker.originalObject == movement);
    CHECK(worker.originalDelta == bits);
    CHECK(worker.ownerAtOriginal == 0 && worker.ownerAfter == 0);
    CHECK(g_gameThread.load() == 0 && g_inFlight.load() == 0);
    return worker;
  }
  void checkDeferral(const PickupHookDiagnostics& before) {
    const auto after = pickupHookDiagnostics();
    CHECK(after.scans == before.scans + 1 && after.timeDeferrals == before.timeDeferrals + 1);
    CHECK(after.submitted == before.submitted && after.successfulReceipts == before.successfulReceipts);
    CHECK(after.duplicateSkips == before.duplicateSkips && after.unconfirmedSubmits == before.unconfirmedSubmits);
    CHECK(after.fullCapacitySkips == before.fullCapacitySkips);
    CHECK(!g_inFlight.load() && !g_gameThread.load());
    ++deferredScans;
  }
  Worker& stepLoot(std::size_t index, float delta) {
    for (unsigned attempt = 0; ; ++attempt) {
      const auto before = pickupHookDiagnostics();
      auto& worker = step(index, delta);
      if (g_submitted.load() != before.submitted || g_duplicates.load() != before.duplicateSkips) return worker;
      checkDeferral(before);
      CHECK(attempt < kMaximumAttempts);
    }
  }
  void startHeld(HeldCall& hold) {
    auto& worker = values[0];
    const HANDLE events[] = {hold.entered.handle, worker.done.handle};
    for (unsigned attempt = 0; ; ++attempt) {
      const auto before = pickupHookDiagnostics();
      start(0, 0.375f);
      const auto state = WaitForMultipleObjects(2, events, FALSE, kWaitMs);
      if (state == WAIT_OBJECT_0) return;
      CHECK(state == WAIT_OBJECT_0 + 1 && worker.pending && worker.clean);
      worker.pending = false;
      checkDeferral(before);
      CHECK(attempt < kMaximumAttempts);
    }
  }
  bool validateOn(std::size_t index, const Lease& lease) {
    auto& worker = values[index];
    CHECK(!worker.pending);
    worker.job = Job::Validate; worker.lease = lease; worker.pending = true;
    worker.go.signal();
    return wait(index).valid;
  }
};

void prepareWorkers(World& current) {
  prepare(current);
#ifdef DSH_CADENCE_CURRENT_RUNTIME
  // Each fixture starts a new world. Historical pickup sources predate these tokens.
  g_publishedBudgetGeneration.store(0);
  g_lastContendedPause.store(0);
#endif
  nestedUpdate = false;
  heldConsumer = nullptr; heldOriginal = nullptr; cursorVector = false;
  g_original[kUpdateHookIndex].store(reinterpret_cast<void*>(&workerOriginal));
  g_consumerOverride.store(&workerConsumer);
  current.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&workerRadius));
}

void stableCadence() {
  World current; prepareWorkers(current); Workers workers;
  const auto scans = g_scans.load(), borrowed = g_borrowed.load();
  const auto generations = g_generations.load();
  std::uint64_t generation = 0;
  // Seven live workers, 64 ticks each (7 seconds of 1/64s stationary frames).
  // Adaptive two-speed cadence throttles stationary idle scans to ~20 Hz (0.05s)
  // instead of scanning all 448 frames, while keeping 1 stable generation.
  for (unsigned i = 0; i < 448; ++i) {
    const auto& budget = workers.step(i % kWorkers, 1.0f / 64).budget;
    if (i == 0) { generation = budget.identity.generation; CHECK(generation != 0); }
    CHECK(budget.identity.generation == generation && g_generations.load() == generations + 1);
    CHECK(budget.identity.player == current.player && budget.identity.controller == current.controller);
    CHECK(budget.identity.level == current.level && budget.identity.world == current.lease.world);
    CHECK(budget.identity.phase == current.lease.phase);
  }
  const auto ranScans = g_scans.load() - scans;
  CHECK(ranScans >= 100 && ranScans <= 160); // ~20 Hz over 7.0s (savings >= 64%)
  CHECK(g_borrowed.load() == borrowed + ranScans);
  for (const auto& worker : workers.values) CHECK(worker.originals == 64);
  CHECK(current.fixtureConsumers == 0);
}

void oneReceipt() {
  World current; prepareWorkers(current); enumerateBody = true; Workers workers;
  const auto scans = g_scans.load(), submits = g_submitted.load(), success = g_success.load();
  const auto duplicates = g_duplicates.load(), generations = g_generations.load();
  std::uint64_t generation = 0;
  for (unsigned i = 0; i < 28; ++i) {
    const auto& budget = workers.stepLoot(i % kWorkers, 0.125f).budget;
    if (!i) generation = budget.identity.generation;
    CHECK(budget.identity.generation == generation && g_generations.load() == generations + 1);
  }
  CHECK(g_scans.load() == scans + 28 + workers.deferredScans);
  CHECK(g_submitted.load() == submits + 1 && g_success.load() == success + 1);
  CHECK(g_duplicates.load() == duplicates + 27);
  CHECK(current.fixtureConsumers == 1 && current.fixtureGenerators == 1 && current.fixtureAdds == 2);
  CHECK(current.field<std::int32_t>(current.money, 0x40) == 750);
}

void deferredHandoff() {
  World current; prepareWorkers(current); enumerateBody = true; Workers workers;
  const auto before = pickupHookDiagnostics();
  expireDuringGate = true;
  const auto first = workers.step(0, 0.125f).budget;
  expireDuringGate = false;
  workers.checkDeferral(before);
  CHECK(!current.fixtureConsumers && !current.fixtureGenerators && !current.fixtureAdds);
  const auto next = workers.stepLoot(1, 0.125f).budget;
  CHECK(first.identity.generation == next.identity.generation && first.identity.thread != next.identity.thread);
  CHECK(g_success.load() == before.successfulReceipts + 1);
  workers.stepLoot(2, 0.125f);
  CHECK(g_scans.load() == before.scans + workers.deferredScans + 2);
  CHECK(g_submitted.load() == before.submitted + 1 && g_duplicates.load() == before.duplicateSkips + 1);
  CHECK(current.fixtureConsumers == 1 && current.fixtureGenerators == 1 && current.fixtureAdds == 2);
  CHECK(current.field<std::int32_t>(current.money, 0x40) == 750);
}

void retainedCursor() {
  World current; prepareWorkers(current); cursorVector = true; Workers workers;
  const auto scans = g_scans.load(), candidates = g_candidates.load();
  std::uint64_t generation = 0;
  for (unsigned i = 0; i < 28; ++i) {
    const auto& budget = workers.step(i % kWorkers, 0.125f).budget;
    if (!i) generation = budget.identity.generation;
    const auto rounds = i + 1;
    CHECK(budget.identity.generation == generation);
    const auto visited = g_candidates.load() - candidates;
    CHECK(visited >= rounds && visited <= rounds * kVectorCount);
    CHECK(budget.roundRobin == visited % kVectorCount);
    CHECK(g_scans.load() == scans + rounds);
  }
  CHECK(current.fixtureConsumers == 0);
}

enum class CompetingTick { LocalInvalid, LocalPositive, Remote };

void consumerContention(CompetingTick kind, float delta) {
  World current; prepareWorkers(current); enumerateBody = true; Workers workers;
  const bool resetExpected = kind == CompetingTick::LocalInvalid;
  const auto remote = current.allocate(0x100);
  current.field(remote, 0, current.game.base + GameLayout::playerVtableRva);
  const auto competingObject = kind == CompetingTick::Remote ? remote : movement;
  HeldCall hold; heldConsumer = &hold;
  const auto scans = g_scans.load(), success = g_success.load(), submitted = g_submitted.load();
  const auto duplicates = g_duplicates.load(), unknown = g_unconfirmed.load();
#ifdef DSH_CADENCE_CURRENT_RUNTIME
  const auto resets = pickupHookDiagnostics().deferredPauseResets;
#endif
  // One receipt is already in progress on the update owner.
  workers.startHeld(hold);
  CHECK(hold.owner == workers.values[0].id && g_gameThread.load() == hold.owner);
  CHECK(g_scans.load() == scans + 1 + workers.deferredScans && g_submitted.load() == submitted + 1);
  CHECK(!workers.validateOn(1, hold.lease));
  // Two independent workers contend for the same generation. Neither may
  // disturb the consumer, and repeated pause signals must coalesce.
  for (std::size_t index : {1u, 2u}) {
    const auto before = workers.values[index].originals;
    workers.start(index, delta, false, competingObject);
    const auto& other = workers.wait(index);
    std::uint32_t bits = 0; std::memcpy(&bits, &delta, sizeof(delta));
    CHECK(other.originals == before + 1 && other.originalObject == competingObject && other.originalDelta == bits);
    CHECK(other.ownerAtOriginal == hold.owner && other.ownerAfter == hold.owner);
    CHECK(g_gameThread.load() == hold.owner && g_scans.load() == scans + 1 + workers.deferredScans);
    CHECK(g_submitted.load() == submitted + 1 && g_success.load() == success);
    CHECK(WaitForSingleObject(workers.values[0].done.handle, 0) == WAIT_TIMEOUT);
  }
#ifdef DSH_CADENCE_CURRENT_RUNTIME
  CHECK(g_publishedBudgetGeneration.load() == hold.lease.generation);
  CHECK((g_lastContendedPause.load() == hold.lease.generation) == resetExpected);
  CHECK(pickupHookDiagnostics().deferredPauseResets == resets);
#endif
  hold.resume.signal();
  const auto& first = workers.wait(0);
  CHECK(first.ownerAfter == 0 && g_gameThread.load() == 0 && g_inFlight.load() == 0);
  heldConsumer = nullptr;
  CHECK(g_success.load() == success + 1);
  CHECK(!workers.validateOn(0, hold.lease)); // the original scope has ended
  // A remote callback cannot scan or clear the local generation.
  workers.start(1, 0.125f, true, remote);
  const auto& afterRemote = workers.wait(1).budget;
  CHECK(afterRemote.identity.generation == hold.lease.generation);
  const auto& next = workers.stepLoot(3, 0.125f).budget;
  std::printf("CONTENTION remote=%u competing_delta=%g old_gen=%llu next_gen=%llu scans=%llu confirmed=%llu\n",
      kind == CompetingTick::Remote, delta, hold.lease.generation, next.identity.generation,
      g_scans.load() - scans, g_success.load() - success);
  std::fflush(stdout);
  CHECK(next.identity.generation != 0 && (next.identity.generation != hold.lease.generation) == resetExpected);
  CHECK(g_scans.load() == scans + 2 + workers.deferredScans);
  const auto& later = workers.stepLoot(4, 0.125f).budget;
  CHECK(later.identity.generation == next.identity.generation);
  CHECK(g_scans.load() == scans + 3 + workers.deferredScans && g_duplicates.load() == duplicates + 2);
  CHECK(g_submitted.load() == submitted + 1 && g_success.load() == success + 1 && g_unconfirmed.load() == unknown);
  CHECK(current.fixtureConsumers == 1 && current.fixtureGenerators == 1 && current.fixtureAdds == 2);
  CHECK(current.field<std::int32_t>(current.money, 0x40) == 750);
#ifdef DSH_CADENCE_CURRENT_RUNTIME
  CHECK(pickupHookDiagnostics().deferredPauseResets == resets + (resetExpected ? 1u : 0u));
#endif
}

void originalContention() {
  World current; prepareWorkers(current); Workers workers;
  HeldCall hold; hold.owner = workers.values[0].id; heldOriginal = &hold;
  const auto scans = g_scans.load();
  workers.start(0, 0.125f);
  hold.entered.wait();
  CHECK(g_gameThread.load() == 0);
  // Worker 1 can scan while worker 0 is still inside its original movement call.
  workers.start(1, 0.125f);
  const auto& other = workers.wait(1);
  CHECK(other.originals == 1 && other.ownerAtOriginal == 0 && other.ownerAfter == 0);
  CHECK(g_scans.load() == scans + 1);
  CHECK(WaitForSingleObject(workers.values[0].done.handle, 0) == WAIT_TIMEOUT);
  hold.resume.signal();
  const auto& first = workers.wait(0);
  heldOriginal = nullptr;
  CHECK(first.originals == 1 && first.ownerAtOriginal == 0 && first.ownerAfter == 0);
  CHECK(first.budget.identity.generation == other.budget.identity.generation);
  CHECK(g_scans.load() == scans + 2);
  CHECK(g_gameThread.load() == 0 && g_inFlight.load() == 0);
}

void pauseAndResume() {
  World current; prepareWorkers(current); Workers workers;
  const auto scans = g_scans.load();
  const auto generation = workers.step(0, 0.125f).budget.identity.generation;
  const auto& paused = workers.step(1, 0.0f).budget;
  CHECK(paused.identity.player == 0 && paused.roundRobin == 0);
  CHECK(g_scans.load() == scans + 1);
  const auto resumed = workers.step(2, 0.125f).budget.identity.generation;
  CHECK(resumed != generation && g_scans.load() == scans + 2);
  workers.step(3, 0.125f); CHECK(g_scans.load() == scans + 3);
  // An admissible large delta gets one scan, never three catch-up scans.
  workers.step(4, 0.75f); CHECK(g_scans.load() == scans + 4);
  workers.step(5, 0.125f); CHECK(g_scans.load() == scans + 5);
  workers.step(6, 0.125f); CHECK(g_scans.load() == scans + 6);
  const float invalid[] = {2.0f, -0.125f, std::numeric_limits<float>::infinity(),
                           std::numeric_limits<float>::quiet_NaN()};
  for (unsigned i = 0; i < std::size(invalid); ++i) {
    const auto before = g_scans.load();
    workers.step(i % kWorkers, 0.125f);
    const auto& budget = workers.step((i + 1) % kWorkers, invalid[i]).budget;
    CHECK(budget.identity.player == 0 && g_scans.load() == before + 1);
    workers.step((i + 2) % kWorkers, 0.125f); CHECK(g_scans.load() == before + 2);
    workers.step((i + 3) % kWorkers, 0.125f); CHECK(g_scans.load() == before + 3);
  }
}

void invalidIdentity() {
  World current; prepareWorkers(current); Workers workers;
  const auto scans = g_scans.load();
  const auto generation = workers.step(0, 0.125f).budget.identity.generation;
  current.field(current.controller, 8, current.player + 16);
  const auto& invalid = workers.step(1, 0.125f).budget;
  CHECK(invalid.identity.player == 0 && g_scans.load() == scans + 1);
  current.field(current.controller, 8, current.player);
  CHECK(workers.step(2, 0.125f).budget.identity.generation != generation);
  CHECK(g_scans.load() == scans + 2);
  workers.step(3, 0.125f); CHECK(g_scans.load() == scans + 3);
}

void deferredContext() {
  World current; prepareWorkers(current); enumerateBody = true; Workers workers;
  const auto scans = g_scans.load(), success = g_success.load(), submitted = g_submitted.load();
  current.field(current.controller, 0x68, std::uint32_t{1});
  const auto& resumed = workers.stepLoot(0, 0.125f).budget;
  CHECK(resumed.identity.generation != 0 && g_scans.load() == scans + 1 + workers.deferredScans);
  CHECK(g_success.load() == success + 1 && g_submitted.load() == submitted + 1);
}
} // namespace cadence_fixture

int main(int argc, char** argv) {
  using namespace cadence_fixture;
  SetUnhandledExceptionFilter(fixture::exceptionReport);
  CHECK(GetModuleHandleW(L"gamedll_x64_rwdi.dll") == nullptr);
  const struct { const char* id; const char* name; void (*body)(); } tests[] = {
    {"cadence", "seven persistent workers each scan on every valid update", stableCadence},
    {"receipt", "worker rotation preserves generation and produces one receipt", oneReceipt},
    {"deferred-handoff", "a deferred scan hands off one receipt to another worker", deferredHandoff},
    {"round-robin", "worker rotation preserves the real candidate cursor", retainedCursor},
    {"consumer-contention", "local pause during a receipt resets the next valid local update", [] { consumerContention(CompetingTick::LocalInvalid, 0.0f); }},
    {"consumer-invalid", "invalid local deltas defer one reset without replaying the receipt", [] {
      for (float delta : {-0.125f, 2.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
        consumerContention(CompetingTick::LocalInvalid, delta);
    }},
    {"consumer-positive", "positive competing local ticks preserve credit", [] { consumerContention(CompetingTick::LocalPositive, 0.125f); }},
    {"consumer-remote", "a competing remote pause preserves local credit", [] { consumerContention(CompetingTick::Remote, 0.0f); }},
    {"original-contention", "original movement returns before tick ownership", originalContention},
    {"pause", "pause and invalid delta reset budget without catch-up on another worker", pauseAndResume},
    {"identity", "invalid identity clears accumulated delta across workers", invalidIdentity},
    {"context", "temporary native context rejection retains one due scan", deferredContext},
  };
  if (argc > 2) { std::fprintf(stderr, "Usage: cadence.exe [case-id]\n"); return 2; }
  for (const auto& test : tests)
    if (argc == 1 || std::strcmp(argv[1], test.id) == 0) run(test.name, test.body);
  if (cases == 0) { std::fprintf(stderr, "Unknown cadence case: %s\n", argv[1]); return 2; }
  CHECK(GetModuleHandleW(L"gamedll_x64_rwdi.dll") == nullptr);
  std::printf("RESULT cadence cases_passed=%u assertions_passed=%u workers=7 real_game_calls=0\n",
              cases, assertions.load());
  return 0;
}
