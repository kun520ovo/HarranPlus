// Exercise the production update -> original context builder -> consumer ->
// radius scan -> capacity -> receipt chain in a private world. No game is run.
#define main existing_pickup_fixture_main
#include "../loot/implementation/parent/pickup_parent_tests.cpp"
#undef main

namespace scheduler_fixture {
using namespace fixture;
std::uintptr_t movement = 0, moveCtrl = 0, cinematic = 0, lockpick = 0;
bool enumerateBody = false;
std::uint32_t action = 1;
std::size_t selectedClass = 1;
float targetDistance = 0.0f;
bool expireDuringGate = false;

bool __fastcall findRadius(void* level, NativeVector* output, const float* position,
                          float radius, const void* selector, bool flag, const int* kind) {
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level);
  CHECK(position && radius == 10.0f && !selector && !flag && !kind);
  output->count = output->capacity = enumerateBody ? 1 : 0;
  output->buffer = 0;
  if (enumerateBody) {
    auto* value = static_cast<std::uintptr_t*>(std::malloc(sizeof(std::uintptr_t)));
    CHECK(value); *value = world->target + 0x18;
    output->buffer = reinterpret_cast<std::uintptr_t>(value);
  }
  return true;
}
std::uint32_t __fastcall query(void* target, const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(target) == world->target);
  CHECK(nativeContextGate(context, g_budget.identity));
  if (expireDuringGate) g_budget.started -= kPickupWorkTime;
  return action;
}
bool __fastcall gate(void* target, std::uint32_t requested, const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(target) == world->target && requested == 1);
  CHECK(nativeContextGate(context, g_budget.identity));
  return true;
}
void __fastcall consumer(void* actor, void* target, const void* context) {
  CHECK(nativeContextGate(context, g_budget.identity));
  if (selectedClass != 1) {
    ++world->fixtureConsumers;
    hookAddCore(actor, reinterpret_cast<void*>(world->mainPayload), selectedClass == 0 ? 11 : 2,
                false, 0, nullptr);
    return;
  }
  // The existing receipt stub expects its fixture's context address. Its body
  // only simulates the generator/add callbacks; the production transaction
  // still holds and verifies the real builder's synchronous stack context.
  fixtureConsumer(actor, target, world->context.data());
}
void __fastcall slowConsumer(void* actor, void* target, const void* context) {
  Sleep(10);
  consumer(actor, target, context);
}
std::uintptr_t __fastcall add(void* actor, void* payload, std::uint32_t origin,
                             bool inherited, std::uint32_t group, void* context) {
  CHECK(origin == (selectedClass == 0 ? 11u : 2u));
  return fixtureAdd(actor, payload, 2, inherited, group, context);
}
float* __fastcall targetPosition(void* object, float* position) {
  CHECK(reinterpret_cast<std::uintptr_t>(object) == world->target + 0x18);
  position[0] = targetDistance; position[1] = position[2] = 0.0f;
  return position;
}
void selectClass(World& current, std::size_t index) {
  selectedClass = index;
  const auto& cls = kClasses[index];
  current.field(current.target, 0, current.game.base + cls.primary);
  current.field(current.target, 0x18, current.game.base + cls.control);
  current.field(current.target, 0x28, current.game.base + cls.igs);
  current.field(current.target,0x58,current.game.base+cls.shared);
  current.field(current.target, 0x50, std::uint8_t{1});
  current.mainPayload = current.target + cls.payload;
  if(cls.payload)current.sitem(current.mainPayload, current.descriptors[0], 100);
}
void executable(Memory& memory, std::uintptr_t rva, const void* bytes, std::size_t size) {
  memory.copy(rva, bytes, size);
  DWORD old = 0;
  CHECK(VirtualProtect(memory.bytes + (rva & ~std::uintptr_t{4095}), 4096,
                       PAGE_EXECUTE_READWRITE, &old));
  CHECK(FlushInstructionCache(GetCurrentProcess(), memory.bytes + rva, size));
}
void prepare(World& current) {
  enumerateBody = false; action = 1; selectedClass = 1; targetDistance = 0.0f; seen = Seen{};
  movement = current.player;
  moveCtrl = current.allocate(0x100);
  current.field(moveCtrl, 0, current.game.base + GameLayout::movementVtableRva);
  current.field(moveCtrl, 8, current.player);
  current.field(moveCtrl, 0x10, std::uint8_t{1});
  current.field(current.player, 0xba0, moveCtrl);
  cinematic = current.allocate(0x40);
  current.field(cinematic, 0, current.game.base + kCinematicCtrlVptr);
  current.field(cinematic, 8, current.player);
  current.field(cinematic, 0x10, std::uint8_t{0});
  current.field(current.player, kCinematicCtrlOffset, cinematic);
  lockpick = current.allocate(0x40);
  current.field(lockpick, 0, current.game.base + kLockpickCtrlVptr);
  current.field(lockpick, 8, current.player);
  current.field(lockpick, 0x10, std::uint8_t{0});
  current.field(current.player, kLockpickCtrlOffset, lockpick);
  current.game.put(GameLayout::movementVtableRva + 0x20, current.game.base + 0x144470);
  current.game.put(kCinematicCtrlVptr + 0x20, current.game.base + 0x144470);
  current.game.put(kLockpickCtrlVptr + 0x20, current.game.base + 0x144470);
  executable(current.game, 0x144470, kOwnerGetterBytes, sizeof(kOwnerGetterBytes));
  for (const auto& cls : kClasses) {
    current.game.jump(cls.query, reinterpret_cast<std::uintptr_t>(&query));
    current.game.jump(cls.gate, reinterpret_cast<std::uintptr_t>(&gate));
  }
  current.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&findRadius));
  current.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&targetPosition));
  g_original[kUpdateHookIndex].store(reinterpret_cast<void*>(&recordingUpdate));
  g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&add));
  g_consumerOverride.store(&consumer);
  g_useContextTemplate = NativeUseContext{};
  g_engineFree = &std::free;
  g_contextBound.store(true); g_enumerationBound.store(true);
  g_payloadBound.store(true); g_receiptBound.store(true);
  g_budget = TickBudget{}; g_insideTick = false; g_gameThread.store(0);
  resetTargetHistory();
}
void tick(float seconds = 0.125f) { hookUpdate(reinterpret_cast<void*>(movement), seconds); }
DWORD WINAPI otherThread(void*) { tick(0.5f); return 0; }
DWORD WINAPI smallThread(void*) {
  tick(); tick(); tick(); tick();
  CHECK(g_dispatch == nullptr && !g_insideTick && g_callDepth == 0);
  return 0;
}
void runThread(LPTHREAD_START_ROUTINE routine, std::size_t stack = 0) {
  HANDLE thread = CreateThread(nullptr, stack, routine, nullptr,
                              stack ? STACK_SIZE_PARAM_IS_A_RESERVATION : 0, nullptr);
  CHECK(thread); CHECK(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
  DWORD code = 1; CHECK(GetExitCodeThread(thread, &code) && code == 0); CloseHandle(thread);
}
}

#ifndef DSH_SCHEDULER_NO_MAIN
int main() {
  using namespace scheduler_fixture;
  SetUnhandledExceptionFilter(fixture::exceptionReport);
  CHECK(GetModuleHandleW(L"gamedll_x64_rwdi.dll") == nullptr);
  run("readable range cache respects rollover and invalidation", [] {
    using namespace pickup_reads;
    Pages pages;
    for (unsigned index = 1; index <= pages.ranges.size() + 1; ++index) {
      const std::uintptr_t address = 0x10000u + index * 0x1000u;
      rememberRange(pages.ranges, pages.replace, pages.lastRange, {address, address + 0x1000u});
    }
    CHECK(!cachedRange(pages.ranges, pages.replace, pages.lastRange, 0x11000, 1));
    CHECK(cachedRange(pages.ranges, pages.replace, pages.lastRange, 0x12000, 8));
    CHECK(!cachedRange(pages.ranges, pages.replace, pages.lastRange, 0x12fff, 2));
    pages.clear();
    CHECK(!contains(pages.lastRange, 0x12000, 1));
    CHECK(!cachedRange(pages.ranges, pages.replace, pages.lastRange, 0x12000, 1));
    rememberRange(pages.ranges, pages.replace, pages.lastRange, {0x22000, 0x23000});
    CHECK(!cachedRange(pages.ranges, pages.replace, pages.lastRange, 0x12000, 1));
  });
  run("pickup reads observe changes and reject revoked, guarded and cross-page data", [] {
    auto* region = static_cast<unsigned char*>(VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(region != nullptr);
    const auto address = reinterpret_cast<std::uintptr_t>(region);
    DWORD prior = 0;
    {
      pickup_reads::Scope scope;
      unsigned char value = 0;
      region[0] = 41;
      CHECK(readSelfMemory(nullptr, address, &value, 1) && value == 41);
      region[0] = 42;
      CHECK(readSelfMemory(nullptr, address, &value, 1) && value == 42);
      CHECK(VirtualProtect(region, 4096, PAGE_NOACCESS, &prior));
      CHECK(!readSelfMemory(nullptr, address, &value, 1));
      CHECK(VirtualProtect(region, 4096, PAGE_READWRITE | PAGE_GUARD, &prior));
      CHECK(!readSelfMemory(nullptr, address, &value, 1));
      MEMORY_BASIC_INFORMATION info{};
      CHECK(VirtualQuery(region, &info, sizeof(info)) && (info.Protect & PAGE_GUARD));
      CHECK(VirtualProtect(region, 4096, PAGE_READWRITE, &prior));
      CHECK(VirtualProtect(region + 4096, 4096, PAGE_NOACCESS, &prior));
      unsigned short pair = 0;
      CHECK(!readSelfMemory(nullptr, address + 4095, &pair, sizeof(pair)));
    }
    CHECK(!pickup_reads::activePages && VirtualFree(region, 0, MEM_RELEASE));
  });
  run("stationary movement keeps scanning without interaction updates", [] {
    World current; prepare(current);
    const auto scans = g_scans.load(), borrowed = g_borrowed.load();
    for (unsigned i = 0; i < 32; ++i) tick();
    CHECK(g_scans.load() == scans + 32);
    CHECK(g_borrowed.load() == borrowed + 32);
    CHECK(seen.update == 32 && current.fixtureConsumers == 0);
    CHECK(!g_insideTick && !g_dispatch && g_callDepth == 0);
  });
  run("swimming scans while MoveController is inactive; cutscene/lockpick pause; dead stops", [] {
    World current; prepare(current); enumerateBody = true;
    current.field(moveCtrl, 0x10, std::uint8_t{0});
    const auto success = g_success.load(), scans = g_scans.load();
    tick(); tick();
    CHECK(g_scans.load() == scans + 2 && g_success.load() == success + 1 && current.fixtureConsumers == 1);
    const auto gen = g_budget.identity.generation;
    const auto skipIdx = static_cast<std::size_t>(TickSkip::MovementInactive);
    for (auto ctrl : {cinematic, lockpick}) {
      const auto beforeScans = g_scans.load(), beforeSkips = g_tickSkips[skipIdx].load();
      current.field(ctrl, 0x10, std::uint8_t{1});
      tick();
      CHECK(g_scans.load() == beforeScans && g_tickSkips[skipIdx].load() == beforeSkips + 1);
      CHECK(g_budget.identity.generation == gen && g_budget.identity.player == current.player);
      current.field(ctrl, 0x10, std::uint8_t{0});
      tick();
      CHECK(g_scans.load() == beforeScans + 1 && g_budget.identity.generation == gen);
    }
    current.field(cinematic, 0x10, std::uint8_t{1});
    current.field(current.player, 0x125c, 0.0f);
    tick();
    CHECK(g_budget.identity.player == 0);
  });
  run("expired gate defers without exhausting attempts or reporting a submission", [] {
    World current; prepare(current); enumerateBody = true;
    const auto before = pickupHookDiagnostics();
    expireDuringGate = true;
    for (unsigned attempt = 0; attempt < kMaximumAttempts + 1; ++attempt) tick();
    expireDuringGate = false;
    const auto deferred = pickupHookDiagnostics();
    CHECK(!current.fixtureConsumers && deferred.submitted == before.submitted);
    CHECK(deferred.timeDeferrals == before.timeDeferrals + kMaximumAttempts + 1);
    CHECK(deferred.fullCapacitySkips == before.fullCapacitySkips);
    tick(); tick();
    CHECK(current.fixtureConsumers == 1 && g_success.load() == before.successfulReceipts + 1);
  });
  run("a late native return completes its receipt and cannot be submitted twice", [] {
    World current; prepare(current); enumerateBody = true;
    g_consumerOverride.store(&slowConsumer);
    const auto before = pickupHookDiagnostics();
    tick(); tick();
    const auto after = pickupHookDiagnostics();
    CHECK(after.overBudgetUpdates > before.overBudgetUpdates);
    CHECK(after.successfulReceipts == before.successfulReceipts + 1 && after.submitted == before.submitted + 1);
    CHECK(current.fixtureConsumers == 1 && after.unconfirmedSubmits == before.unconfirmedSubmits);
  });
  run("idle body runs full native-context bonus and main receipt exactly once", [] {
    World current; prepare(current); enumerateBody = true;
    const auto submits = g_submitted.load(), success = g_success.load(), duplicates = g_duplicates.load();
    tick(); tick(); tick(); tick();
    CHECK(g_submitted.load() == submits + 1 && g_success.load() == success + 1);
    CHECK(current.fixtureConsumers == 1 && current.fixtureGenerators == 1 && current.fixtureAdds == 2);
    CHECK(current.field<std::int32_t>(current.money, 0x40) == 750);
    CHECK(g_duplicates.load() == duplicates + 3 && !g_transaction);
  });
  for(std::uint32_t rawPhase:{0u,1u,2u,3u,4u,5u,6u,7u,8u}) {
    run("all native daytime and nighttime phases admit pickup except initialization",[rawPhase]{
      World current;prepare(current);enumerateBody=true;
      std::uintptr_t phaseObject=0;CHECK(readField(current.game.base,NightBinding{}.globalPointerRva,phaseObject));
      current.field(phaseObject,NightBinding{}.phaseOffset,rawPhase);
      const auto success=g_success.load();tick();tick();tick();tick();
      const auto expected=rawPhase<8?1u:0u;
      CHECK(g_success.load()==success+expected&&current.fixtureConsumers==expected);
      CHECK(current.field<std::int32_t>(current.money,0x40)==(expected?750:500));
    });
  }
  for (std::size_t index : {std::size_t{0}, std::size_t{2}}) {
    run(index == 0 ? "ordinary drop reaches receipt through scheduled scan" :
                    "ordinary container reaches receipt through scheduled scan", [index] {
      World current; prepare(current); selectClass(current, index); enumerateBody = true;
      const auto success = g_success.load(); tick(); tick(); tick(); tick();
      CHECK(g_success.load() == success + 1 && current.fixtureConsumers == 1);
      CHECK(current.fixtureGenerators == 0 && current.fixtureAdds == 1);
      CHECK(current.field<std::int32_t>(current.money, 0x40) == 600);
    });
  }
  for (const auto blockedSource : {true, false}) {
    run("nonordinary or disabled open box is not collected", [blockedSource] {
      World current;
      prepare(current);
      selectClass(current, 2);
      enumerateBody = true;
      if (blockedSource) current.field(current.target, 0x240, 1);
      else current.field(current.target, 0x50, std::uint8_t{0});
      tick(); tick();
      CHECK(!current.fixtureConsumers && !g_historyCount);
      current.field(current.target, 0x240, 0);
      current.field(current.target, 0x50, std::uint8_t{1});
      tick(); tick();
      CHECK(current.fixtureConsumers == 1);
    });
  }
  for (int reason = 0; reason < 5; ++reason) {
    run("candidate state reward delegate ownership and class rejects have no receipt", [reason] {
      World current; prepare(current); enumerateBody = true;
      if (reason == 0) current.field(current.target, 0x338, std::int32_t{0});
      if (reason == 1) current.field(current.target, 0x4f0, std::uint32_t{123});
      if (reason == 2) current.field(current.target, 0x528, std::uintptr_t{1});
      if (reason == 3) {
        current.field(current.target, 0x1c8, std::uintptr_t{1});
        current.field(current.target, 0x1d0, current.player + 16);
      }
      if (reason == 4) current.field(current.target, 0, current.game.base + 0x12345);
      const auto submitted = g_submitted.load(), filtered = g_filter.load();
      tick(); tick();
      CHECK(g_submitted.load() == submitted && g_filter.load() == filtered + 2);
      CHECK(current.fixtureConsumers == 0 && current.fixtureGenerators == 0);
    });
  }
  for (float distance : {9.999f, 10.0f, 10.001f, std::numeric_limits<float>::quiet_NaN()}) {
    run("radius boundary is checked again before submitting", [distance] {
      World current; prepare(current); enumerateBody = true; targetDistance = distance;
      const auto success = g_success.load(); tick(); tick();
      const auto expected = std::isfinite(distance) && distance <= 10.0f ? 1u : 0u;
      CHECK(g_success.load() == success + expected && current.fixtureConsumers == expected);
    });
  }
  run("nonlocal movement cannot consume or erase local scan", [] {
    World current; prepare(current);
    auto remote = current.allocate(0x100);
    current.field(remote, 0, current.game.base + GameLayout::playerVtableRva);
    const auto scans = g_scans.load(); tick();
    const auto generation = g_budget.identity.generation;
    for (unsigned i = 0; i < 32; ++i) hookUpdate(reinterpret_cast<void*>(remote), 0.125f);
    CHECK(g_scans.load() == scans + 1 && g_budget.identity.generation == generation);
    tick(); CHECK(g_scans.load() == scans + 2);
  });
  run("pause unknown phase and stale owner suspend until a next valid update", [] {
    World current; prepare(current); const auto scans = g_scans.load();
    tick(); tick(0.0f); CHECK(g_budget.identity.player == 0 && g_scans.load() == scans + 1);
    tick(); CHECK(g_scans.load() == scans + 2);
    std::uintptr_t phase = 0; CHECK(readField(current.game.base, NightBinding{}.globalPointerRva, phase));
    current.field(phase, NightBinding{}.phaseOffset, std::uint32_t{8}); tick(0.5f);
    CHECK(g_budget.identity.player == 0 && g_scans.load() == scans + 2);
    current.field(phase, NightBinding{}.phaseOffset, std::uint32_t{6});
    tick(); CHECK(g_scans.load() == scans + 3);
    current.field(current.controller, 8, current.player + 16); tick(0.5f);
    CHECK(g_budget.identity.player == 0 && g_scans.load() == scans + 3);
  });
  run("unreadable local anchor does not let remote callbacks invalidate local budget", [] {
    World current; prepare(current);
    auto remote = current.allocate(0x100);
    current.field(remote, 0, current.game.base + GameLayout::playerVtableRva);
    tick();
    const auto root = current.game.get<std::uintptr_t>(GameLayout::localRootRva);
    const auto generation = g_budget.identity.generation;
    const auto changes = g_generations.load(), scans = g_scans.load();
    current.game.put(GameLayout::localRootRva, std::uintptr_t{0});
    hookUpdate(reinterpret_cast<void*>(remote), 0.125f);
    hookUpdate(reinterpret_cast<void*>(0x1234), 0.125f);
    CHECK(g_budget.identity.generation == generation);
    CHECK(g_generations.load() == changes && g_scans.load() == scans);
    current.game.put(GameLayout::localRootRva, root);
    tick(); CHECK(g_scans.load() == scans + 1);
    current.game.put(GameLayout::localRootRva, std::uintptr_t{0});
    tick(); CHECK(g_budget.identity.player == 0 && g_generations.load() == changes + 1);
    tick(); CHECK(g_generations.load() == changes + 1 && g_scans.load() == scans + 1);
    current.game.put(GameLayout::localRootRva, root);
    tick(); CHECK(g_scans.load() == scans + 2);
    tick(); CHECK(g_scans.load() == scans + 3);
  });
  run("non-take actions never submit and native refusal backs off without spam", [] {
    World current; prepare(current); enumerateBody = true;
    const auto submits = g_submitted.load(), skips = g_capacitySkips.load();
    action = 23; // CantTakeInventoryFull
    tick(); tick(); CHECK(g_submitted.load() == submits && current.fixtureConsumers == 0);
    action = 2; // non-Take action
    tick(); tick(); CHECK(g_submitted.load() == submits && current.fixtureConsumers == 0);
    // If Query==1 passes yet native Consumer refuses, back off after 1 attempt until inventory changes.
    action = 1; current.refuseAdd = true;
    tick(); tick(); tick();
    CHECK(current.fixtureConsumers == 1 && g_capacitySkips.load() >= skips + 3);
    current.refuseAdd = false;
    current.field(current.money, 0x40, std::int32_t{499});
    tick(); tick();
    CHECK(current.fixtureConsumers == 2 && current.field<std::int32_t>(current.money, 0x40) == 749);
  });
  run("nested and stopped callbacks stay transparent while serial workers share cadence", [] {
    World current; prepare(current); const auto scans = g_scans.load();
    nestedUpdate = true; tick(); CHECK(seen.update == 2 && g_scans.load() == scans + 1);
    const auto generation = g_budget.identity.generation;
    runThread(otherThread); CHECK(seen.update == 3 && g_scans.load() == scans + 2);
    CHECK(g_budget.identity.generation == generation && g_gameThread.load() == 0);
    tick(); CHECK(g_scans.load() == scans + 3);
    setPickupHooksActive(false); tick(0.5f); CHECK(seen.update == 5 && g_scans.load() == scans + 3);
    CHECK(!g_dispatch && g_inFlight.load() == 0 && g_callDepth == 0);
  });
  run("complete scheduled body receipt on 64KiB thread stack", [] {
    World current; prepare(current); enumerateBody = true;
    const auto success = g_success.load(); runThread(smallThread, 65536);
    CHECK(g_success.load() == success + 1 && current.fixtureConsumers == 1);
    CHECK(current.field<std::int32_t>(current.money, 0x40) == 750);
  });
  CHECK(GetModuleHandleW(L"gamedll_x64_rwdi.dll") == nullptr);
  std::printf("RESULT scheduler cases_passed=%u assertions_passed=%u real_game_calls=0\n",
              cases, assertions.load());
  return 0;
}
#endif
