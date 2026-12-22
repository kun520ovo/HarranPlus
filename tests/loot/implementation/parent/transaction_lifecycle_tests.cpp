#define main existing_pickup_fixture_main
#include "pickup_parent_tests.cpp"
#undef main

namespace {
std::uint64_t observedGeneration = 0;
void observeGeneration(std::uint64_t value, GenerationChange change) noexcept {
  CHECK(change.reason == GenerationReason::Session && !change.gapMs);
  observedGeneration = value;
}
void* __fastcall findNothing(void*, std::uint64_t, std::uint8_t) { return nullptr; }
float* __fastcall samplePosition(void* control, float* out) {
  float x = 0.0f;
  std::memcpy(&x, static_cast<const unsigned char*>(control) + 0x70, sizeof(x));
  out[0] = x; out[1] = 0.0f; out[2] = 0.0f;
  return out;
}
void __fastcall changeWorldDuringPickup(void*, void*, const void*) {
  auto next = fixture::world->lease;
  next.world = fixture::world->allocate(0x100);
  synchronizeHistory(next);
}
}

int main() {
  using namespace fixture;
  World current;
  const auto movement = current.player;
  TargetIdentity identity{current.target, &kClasses[1], 42, 0x20000u};
  resetTargetHistory();
  synchronizeHistory(current.lease);
  run("changing worlds never unlinks a previous world's live observer", [&] {
    auto* previous = targetHistory(identity, current.lease);
    CHECK(previous);
    previous->state = EntityState::Done;
    rememberBox(*previous, candidateRef(current.target), false);
    const auto head = current.field<std::uintptr_t>(current.target, 0x60);
    CHECK(head == reinterpret_cast<std::uintptr_t>(&previous->observer));
    auto next = current.lease;
    next.world = current.allocate(0x100);
    synchronizeHistory(next);
    CHECK(current.field<std::uintptr_t>(current.target, 0x60) == head);
    CHECK(pickup_identity::attached(previous->observer, current.target));
    CHECK(!g_activeBoxCount && !previous->activeBoxToken);
    synchronizeHistory(current.lease);
    CHECK(targetHistory(identity, current.lease, false) == previous && previous->done());
    pickup_identity::detach(current.game.base, previous->observer);
    previous->observer.next = current.target;
    g_historyCursor = historyBucket(identity);
    reclaimHistory(current.lease);
    CHECK(g_historyCount == 1 && previous->occupied() && !targetHistory(identity, current.lease));
    previous->observer.next = 0;
    g_historyCursor = historyBucket(identity);
    reclaimHistory(current.lease);
    CHECK(!g_historyCount);
  });
  run("world change inside a pickup releases the slot without replaying an unknown receipt", [&] {
    TargetPayload payload;
    CHECK(readTargetPayload(identity, payload));
    const auto consumer = g_consumerOverride.exchange(&changeWorldDuringPickup);
    const auto result = submitTracked(identity, current.context.data(), current.lease, payload);
    g_consumerOverride.store(consumer);
    CHECK(result.status == ReceiptStatus::SubmittedUnknown);
    synchronizeHistory(current.lease);
    auto* entry = targetHistory(identity, current.lease, false);
    CHECK(entry && !entry->inFlight() && entry->quarantined());
    CHECK(submitTracked(identity, current.context.data(), current.lease, payload).status == ReceiptStatus::NotSubmitted);
    pickup_identity::detach(current.game.base, entry->observer);
    g_historyCursor = historyBucket(identity);
    reclaimHistory(current.lease);
    CHECK(!g_historyCount);
  });
  run("submitted unknown during hook deactivation is quarantined and never replayed", [&] {
    TargetPayload payload;
    CHECK(readTargetPayload(identity, payload));
    current.disableDuring = true;
    const auto first = submitTracked(identity, current.context.data(), current.lease, payload);
    CHECK(first.status == ReceiptStatus::SubmittedUnknown);
    const auto calls = current.fixtureConsumers;
    auto* entry = targetHistory(identity, current.lease, false);
    CHECK(entry && entry->quarantined() && !entry->inFlight() && !entry->done());
    current.disableDuring = false;
    setPickupHooksActive(true);
    const auto second = submitTracked(identity, current.context.data(), current.lease, payload);
    CHECK(second.status == ReceiptStatus::NotSubmitted && current.fixtureConsumers == calls);
  });
  run("phase invalidation preserves quarantined identity", [&] {
    const auto previous = current.lease;
    invalidateTick();
    current.lease.generation += 100;
    synchronizeHistory(current.lease);
    g_budget.identity = current.lease;
    CHECK(targetHistory(identity, current.lease, false)->quarantined());
    CHECK(validateLease(current.lease));
    current.lease = previous;
    g_budget.identity = current.lease;
  });
  run("unknown world rejects leases before submitting", [&] {
    std::uintptr_t phase = 0;
    CHECK(readField(current.game.base, NightBinding{}.globalPointerRva, phase));
    current.field(phase, NightBinding{}.phaseOffset, std::uint32_t{8});
    Lease output;
    CHECK(!makeLease(current.controller, output));
    CHECK(!validateLease(current.lease));
    current.field(phase, NightBinding{}.phaseOffset, std::uint32_t{6});
    CHECK(makeLease(current.controller, output) && output.phase == dying_light::policy::WorldPhase::Night);
    CHECK(!sameIdentity(output, current.lease));
    current.field(phase, NightBinding{}.phaseOffset, std::uint32_t{1});
    CHECK(validateLease(current.lease));
  });
  run("pre-submit rejection has no side effect and can retry", [&] {
    resetTargetHistory();
    synchronizeHistory(current.lease);
    TargetPayload payload;
    CHECK(readTargetPayload(identity, payload));
    const auto calls = current.fixtureConsumers;
    CHECK(submitTracked(identity, nullptr, current.lease, payload).status == ReceiptStatus::NotSubmitted);
    auto* entry = targetHistory(identity, current.lease, false);
    CHECK(entry && !entry->quarantined() && entry->attempts == 1 && current.fixtureConsumers == calls);
    CHECK(static_cast<bool>(submitTracked(identity, current.context.data(), current.lease, payload)));
    CHECK(entry->done() && !entry->quarantined());
  });
  run("generation observer receives successful resets", [&] {
    setPickupGenerationObserver(observeGeneration);
    g_generationSerial.store(10000);
    const auto generation = advanceGeneration();
    CHECK(generation == 10001 && observedGeneration == generation);
    setPickupGenerationObserver(nullptr);
  });
  run("O(1) wallet summary tracks headers, limits, state count, mutation epoch, and on-demand stack signature", [&] {
    const auto main = current.allocate(0x80);
    const auto rows = current.allocate(8);
    const auto item = current.allocate(0x140);
    current.sitem(item + 0x40, current.descriptors[2], 3);
    current.field(rows, 0, item);
    current.field(main, 0, current.game.base + GameLayout::mainVtableRva);
    current.field(main, 0x40, rows);
    current.field(main, 0x48, std::uint32_t{1});
    current.field(main, 0x4c, std::uint32_t{1});
    current.field(main, 0x58, std::int32_t{16});
    current.field(current.aggregate, 0x60, main);
    CHECK(freshMainWallet(current.game.base, current.player) == main);
    WalletSummary w0{}, w1{}, w2{}, w3{};
    CHECK(readWalletSummary(current.lease, w0, true));
    const auto stackBefore = blockedStackSignature(current.lease, current.descriptors[2], w0.stamp);
    current.field(item, 0x40, std::int32_t{2});
    const auto stackAfter = blockedStackSignature(current.lease, current.descriptors[2], w0.stamp);
    CHECK(stackAfter != stackBefore);
    current.field(main, 0x58, std::int32_t{20});
    CHECK(readWalletSummary(current.lease, w1, true) && w1.stamp != w0.stamp);
    const auto stRows = current.allocate(16);
    StateRow r1{10u, 0, 1, 0}, r2{20u, 0, 1, 0};
    current.field(stRows, 0, r1); current.field(stRows, 8, r2);
    current.field(current.state, 0x40, stRows); current.field(current.state, 0x48, 2u); current.field(current.state, 0x4c, 2u);
    CHECK(readWalletSummary(current.lease, w2, true) && w2.stamp != w1.stamp && w2.stateCount == 2u);
    CHECK(collectableAlreadyOwned(current.lease, 10u) && collectableAlreadyOwned(current.lease, 20u) && !collectableAlreadyOwned(current.lease, 30u));
    // Reordering collectable rows keeps the exact same O(1) summary.
    current.field(stRows, 0, r2); current.field(stRows, 8, r1);
    CHECK(readWalletSummary(current.lease, w3, true) && w3.stamp == w2.stamp && w3.stateCount == 2u);
    current.field(current.state, 0x48, 0u);
  });
  run("pause and tick gap advance generation without erasing receipts", [&] {
    g_original[0].store(reinterpret_cast<void*>(&recordingUpdate));
    resetTargetHistory();
    synchronizeHistory(current.lease);
    auto* history = targetHistory(identity, current.lease);
    CHECK(history);
    history->state = EntityState::Quarantined;
    g_insideTick = false;
    hookUpdate(reinterpret_cast<void*>(movement), 0.0f);
    CHECK(g_budget.identity.player == 0);
    hookUpdate(reinterpret_cast<void*>(movement), 0.01f);
    g_insideTick = true;
    g_gameThread.store(GetCurrentThreadId());
    current.lease = g_budget.identity;
    CHECK(validateLease(current.lease));
    CHECK(targetHistory(identity, current.lease, false)->quarantined());
    const auto generation = current.lease.generation;
    g_budget.lastTick = GetTickCount64() - 2000;
    g_insideTick = false;
    hookUpdate(reinterpret_cast<void*>(movement), 0.01f);
    g_insideTick = true;
    g_gameThread.store(GetCurrentThreadId());
    current.lease = g_budget.identity;
    CHECK(current.lease.generation > generation && validateLease(current.lease));
    CHECK(targetHistory(identity, current.lease, false)->quarantined());
  });
  run("large position jump resets local spatial state without forcing a global generation reset", [&] {
    g_enumerationBound.store(true);
    g_payloadBound.store(true);
    g_receiptBound.store(true);
    const auto genBefore = current.lease.generation;
    g_budget.hasPosition = true;
    g_budget.lastPosition = {1000.0f, 0.0f, 0.0f};
    const auto scans = g_scans.load();
    const auto consumers = current.fixtureConsumers;
    CHECK(!autoLoot(current.context.data(), current.lease));
    CHECK(!g_budget.hasPosition && g_budget.identity.generation == genBefore &&
          g_scans.load() == scans && current.fixtureConsumers == consumers);
    g_insideTick = false;
    hookUpdate(reinterpret_cast<void*>(movement), 0.01f);
    g_insideTick = true;
    g_gameThread.store(GetCurrentThreadId());
    current.lease = g_budget.identity;
    CHECK(current.lease.generation == genBefore && validateLease(current.lease));
  });
  run("history sweep retains live receipts and reclaims absent entities", [&] {
    resetTargetHistory();
    synchronizeHistory(current.lease);
    auto* live = targetHistory(identity, current.lease);
    CHECK(live);
    live->state = EntityState::Done;
    g_historyCursor = historyBucket(identity);
    reclaimHistory(current.lease);
    CHECK(targetHistory(identity, current.lease, false) == live && live->done());
    TargetIdentity sameObject{current.target, &kClasses[1], 42, 90000};
    CHECK(targetHistory(sameObject, current.lease) == live);
    CHECK(g_historyCount == 1);
    current.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&findNothing));
    for (unsigned sweep = 0; sweep < 256; ++sweep) reclaimHistory(current.lease);
    CHECK(g_historyCount == 1 && live->done());
    pickup_identity::detach(current.game.base, live->observer);
    for (unsigned sweep = 0; sweep < 256; ++sweep) reclaimHistory(current.lease);
    CHECK(g_historyCount == 0);
    current.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&fixtureFindLocal));
    CHECK(targetHistory(sameObject, current.lease));
  });
  run("evicting >15m blocked history frees capacity without dropping live or nearby slots", [&] {
    resetTargetHistory();
    synchronizeHistory(current.lease);
    g_budget.hasPosition = true;
    g_budget.lastPosition = {0.0f, 0.0f, 0.0f};
    current.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&samplePosition));
    std::vector<std::array<unsigned char, 0x700>> samples(kMaximumObjects);
    const auto templateRoot = current.target;
    const auto templateOwner = current.field<std::uintptr_t>(templateRoot, 0x48);
    int localId = 500;
    std::vector<TargetIdentity> ids;
    ids.reserve(samples.size());
    const auto otherLevel = current.allocate(0x100);
    const auto otherNative = current.allocate(0x100);
    current.field(otherNative, 0, current.engine.base + 0x85f1c0);
    current.field(otherNative, 0xa8, otherLevel);
    current.field(otherLevel, 8, otherNative);
    for (std::size_t i = 0; i < samples.size(); ++i) {
      auto& sample = samples[i];
      std::memcpy(sample.data(), reinterpret_cast<const void*>(templateRoot), 0x600);
      std::memcpy(sample.data() + 0x600, reinterpret_cast<const void*>(templateOwner), 0x100);
      const auto root = reinterpret_cast<std::uintptr_t>(sample.data());
      const auto owner = root + 0x600;
      const auto back = root + 0x28;
      std::memcpy(sample.data() + 0x48, &owner, sizeof(owner));
      std::memcpy(sample.data() + 0x20, &owner, sizeof(owner));
      std::memcpy(sample.data() + 0x620, &back, sizeof(back));
      std::memcpy(sample.data() + 0x650, &localId, sizeof(localId));
      // Clear shared observer list head on cloned target so attach starts cleanly.
      const std::uintptr_t zero = 0;
      std::memcpy(sample.data() + 0x60, &zero, sizeof(zero));
      TargetIdentity id{root, &kClasses[1], localId, 0x20000u + static_cast<std::uint32_t>(i)};
      auto* rec = targetHistory(id, current.lease);
      CHECK(rec != nullptr);
      rec->state = (i == 0) ? EntityState::Done : (i == 1) ? EntityState::Quarantined : EntityState::Blocked;
      float x = (i == 2) ? 5.0f : (i == 3) ? 15.0f : 30.0f;
      std::memcpy(sample.data() + 0x18 + 0x70, &x, sizeof(x));
      if (i == 4) std::memcpy(sample.data() + 0x648, &otherNative, sizeof(otherNative));
      ids.push_back(id);
      ++localId;
    }
    CHECK(g_historyCount == kMaximumObjects);
    const auto coordBefore = g_coordinateSkips.load();
    // Adding a fresh target triggers >15m Blocked eviction while keeping Done/Quarantined/<=15m/other-level Blocked.
    TargetIdentity extra{current.target, &kClasses[1], 42, 0x55555u};
    auto* created = targetHistory(extra, current.lease);
    CHECK(created != nullptr && g_historyCount == 6 && g_coordinateSkips.load() == coordBefore);
    CHECK(targetHistory(extra, current.lease, false) == created);
    CHECK(targetHistory(ids[0], current.lease, false) && targetHistory(ids[0], current.lease, false)->done());
    CHECK(targetHistory(ids[1], current.lease, false) && targetHistory(ids[1], current.lease, false)->quarantined());
    CHECK(targetHistory(ids[2], current.lease, false) && targetHistory(ids[2], current.lease, false)->blocked());
    CHECK(targetHistory(ids[3], current.lease, false) && targetHistory(ids[3], current.lease, false)->blocked());
    CHECK(targetHistory(ids[4], current.lease, false) && targetHistory(ids[4], current.lease, false)->blocked());
    CHECK(targetHistory(ids[5], current.lease, false) == nullptr);
    // Deterministic probe-chain regression: if sweep/evict clears slot b to a non-tombstone
    // strictly before an earlier tombstone vacant pointer at b+1, targetHistory must re-probe from b.
    resetTargetHistory();
    synchronizeHistory(current.lease);
    current.field(current.target, 0x60, std::uintptr_t{0});
    const auto mask = g_history.size() - 1;
    const auto b = historyBucket(extra);
    auto placeFarBlocked = [&](std::size_t slot, std::size_t sampleIdx) {
      auto& sample = samples[sampleIdx];
      const std::uintptr_t zero = 0;
      std::memcpy(sample.data() + 0x60, &zero, sizeof(zero));
      float x = 30.0f;
      std::memcpy(sample.data() + 0x18 + 0x70, &x, sizeof(x));
      auto& rec = g_history[slot];
      rec = EntityRecord{};
      CHECK(pickup_identity::attach(current.game.base, rec.observer, ids[sampleIdx].root));
      rec.setFlag(rec_flag::kOccupied, true);
      rec.root = ids[sampleIdx].root;
      rec.localId = ids[sampleIdx].localId;
      rec.state = EntityState::Blocked;
      ++g_historyCount;
    };
    placeFarBlocked(b, 0);
    g_history[(b + 1) & mask].setFlag(rec_flag::kTombstone, true);
    std::size_t placed = 1, cursor = (b + 3) & mask;
    while (placed < kMaximumObjects) {
      if (cursor != b && cursor != ((b + 1) & mask) && cursor != ((b + 2) & mask)) {
        placeFarBlocked(cursor, placed == 4 ? 5 : placed);
        ++placed;
      }
      cursor = (cursor + 1) & mask;
    }
    CHECK(g_historyCount == kMaximumObjects);
    auto* reInserted = targetHistory(extra, current.lease);
    CHECK(reInserted == &g_history[b] && targetHistory(extra, current.lease, false) == reInserted);
    resetTargetHistory();
    current.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&fixturePosition));
  });
  run("shutdown forwards late updates without inspecting the old movement object", [&] {
    g_insideTick = false;
    g_stopRequested.store(true);
    const auto before = pickupHookDiagnostics();
    const auto calls = seen.update;
    hookUpdate(nullptr, 0.01f);
    const auto after = pickupHookDiagnostics();
    CHECK(seen.update == calls + 1 && after.scans == before.scans);
    CHECK(after.tickSkips[static_cast<std::size_t>(TickSkip::Inactive)] ==
          before.tickSkips[static_cast<std::size_t>(TickSkip::Inactive)] + 1);
    CHECK(!g_inFlight.load() && !g_transaction);
  });
  CHECK(!GetModuleHandleW(L"gamedll_x64_rwdi.dll"));
  std::printf("RESULT lifecycle cases=%u assertions=%u game_calls=0\n", cases, assertions.load());
}
