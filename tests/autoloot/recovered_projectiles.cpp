// Replay the .19 field sample (DroppedItem, 1 x 1335, packed 0xf0007704)
// through the production scheduler. Only the game's world and award are fixtures.
#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"

namespace {
using namespace scheduler_fixture;
constexpr unsigned arrow = 1335, bolt = 2085, hrArrow = 3109;
constexpr int cap = 240;
std::uintptr_t wallet, rows;
enum class Credit { Exact, None, WrongRow, Double };
Credit credit;

std::uintptr_t __fastcall award(void* actor, void* payload, std::uint32_t origin, bool inherited,
                                std::uint32_t group, void* context) {
  auto& w = *world;
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == w.player && reinterpret_cast<std::uintptr_t>(payload) == w.mainPayload);
  CHECK(origin == 11 && !inherited && !group && !context);
  ++w.fixtureAdds;
  if (credit == Credit::None) return 0;
  auto desc = w.field<std::uintptr_t>(w.mainPayload, 0x20);
  const auto count = w.field<int>(w.mainPayload, 0);
  // Model the two distinct inputs of native InventoryAmmo::Add. A raw Bullet
  // has no packet link. The add may return zero despite a real wallet credit.
  if (w.field<std::uintptr_t>(desc, 0) == w.game.base + 0x154c3b0) desc = w.field<std::uintptr_t>(desc, 0x190);
  CHECK(w.field<std::uintptr_t>(desc, 0) == w.game.base + 0x154e0b8);
  const auto key = w.field<unsigned>(desc, 0x58);
  if (w.field<unsigned>(wallet, 0x48) == 1) {
    w.field(rows + 16, 0, key); w.field(wallet, 0x48, 2u);
  }
  CHECK(w.field<unsigned>(rows + 16, 0) == key);
  const auto row = credit == Credit::WrongRow ? rows : rows + 16;
  const auto current = w.field<int>(row, 4);
  const auto delta = credit == Credit::Double ? 2 * count : count;
  w.field(row, 4, current + delta > cap ? cap : current + delta);
  return 0;
}

std::uintptr_t setup(World& w, unsigned id = arrow, const char* name = "ZZZZ_Bullet_Arrow", bool existing = true) {
  prepare(w); selectClass(w, 0); enumerateBody = true; credit = Credit::Exact;
  const auto desc = w.descriptor(5, 0x154e0b8, 119, 4, 1, name);
  w.field(desc, 0x58, id); w.field(desc, 0x78, 0xf0007704u); w.field(desc, 0x84, cap);
  w.game.put(0x154e0b8 + 0x268, w.game.base + 0x725ef0);
  const auto pool = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
  const auto low = w.allocate(0x40), entries = w.allocate((id + 1) * 8);
  w.field(pool, 0, low + 0x20); w.field(low, 0, -2); w.field(low, 8, entries);
  w.field(low, 0x10, id + 1); w.field(entries, id * 8, desc);
  w.sitem(w.mainPayload, desc, 1);
  wallet = w.allocate(0x80); rows = w.allocate(32);
  w.field(wallet, 0, w.game.base + GameLayout::walletVtableRva); w.field(wallet, 0x40, rows);
  w.field(wallet, 0x48, existing ? 2u : 1u); w.field(wallet, 0x4c, 2u);
  w.field(rows, 0, id == arrow ? bolt : arrow); w.field(rows, 4, 9);
  if (existing) { w.field(rows + 16, 0, id); w.field(rows + 16, 4, cap - 1); }
  w.field(w.aggregate, GameLayout::inventoryWalletsOffset + GameLayout::ammoWalletIndex * 8, wallet);
  const auto route = w.field<std::uintptr_t>(w.aggregate, 0x90);
  w.field(route, 0, 1); w.field(route, 4, 3); w.field(w.aggregate, 0x98, 2u);  // ammo, then generic Net
  w.game.put(0x1728dc0 + 0x68, w.game.base + 0xcd5280);
  g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&award));
  return desc;
}
}

int main() {
  using namespace scheduler_fixture;
  SetUnhandledExceptionFilter(fixture::exceptionReport);
  for (auto id : {arrow, bolt, hrArrow}) for (bool existing : {true, false})
    run("single recoverable projectile credits only its ammo row and only once", [=] {
      const char* name = id == arrow ? "ZZZZ_Bullet_Arrow" : id == bolt ? "ZZZZ3_Bullet_Bolt" : "ZZZZ_Bullet_Arrow_HR";
      World w; setup(w, id, name, existing);
      const auto success = g_success.load();
      targetDistance = 10.001f; tick(); CHECK(!w.fixtureConsumers);
      targetDistance = 10.0f; tick(); tick(); targetDistance = 11; tick(); targetDistance = 1; tick();
      CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && g_success.load() == success + 1);
      CHECK(w.field<int>(rows + 16, 4) == (existing ? cap : 1) && w.field<int>(rows, 4) == 9);
    });
  run("full ammo backs off without spam; freeing one unit immediately allows the same drop", [] {
    World w; setup(w); const auto before = g_success.load(), skips = g_capacitySkips.load();
    w.field(rows + 16, 4, cap);
    for (unsigned n = 0; n < 4; ++n) tick();
    CHECK(w.fixtureConsumers == 1 && w.field<int>(rows + 16, 4) == cap && g_capacitySkips.load() > skips);
    w.field(rows + 16, 4, cap - 1); tick(); tick();
    CHECK(g_success.load() == before + 1 && w.fixtureConsumers == 2 && w.field<int>(rows + 16, 4) == cap);
  });
  run("missing ammo credit backs off after one attempt without spamming", [] {
    World w; setup(w); credit = Credit::None; w.field(rows + 16, 4, 5);
    const auto before = g_success.load(), skips = g_capacitySkips.load();
    tick(); tick(); tick();
    CHECK(w.fixtureConsumers == 1 && g_success.load() == before && g_capacitySkips.load() > skips);
  });
  run("special elemental/exploding recoverable arrow on DroppedItem is also picked up cleanly once", [] {
    World w; setup(w, 1336u, "ZZZZ_Bullet_Arrow_Explode", true);
    const auto success = g_success.load();
    tick(); tick();
    CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && g_success.load() == success + 1);
    CHECK(w.field<int>(rows + 16, 4) == cap);
  });
  for (unsigned fault : {2u, 3u, 4u, 5u, 6u, 9u})
    run("raw bullets still require ordinary ground DroppedItem identity, count==1, and native Take", [=] {
      World w; const auto desc = setup(w, arrow);
      if (fault == 2) w.field(desc, 0x78, (119u << 8) | 6u);
      if (fault == 3) w.sitem(w.mainPayload, desc, 2);
      if (fault == 4) { selectClass(w, 2); w.sitem(w.mainPayload, desc, 1); }
      if (fault == 5) action = 0; // no native Take, e.g. before the pickup becomes ready
      if (fault == 6) action = 23; // HUD: CantTakeInventoryFull
      if (fault == 9) w.field(desc, 0, w.game.base + 0x1557e68); // another class with the same type, ID and name
      const auto success = g_success.load(); tick(); tick(); CHECK(!w.fixtureConsumers && g_success.load() == success);
      if (fault == 5) { action = 1; tick(); CHECK(w.fixtureAdds == 1 && g_success.load() == success + 1); }
    });
  run("freshly fired arrow rejected by native GateAction is not frozen in 2s Blocked backoff and collects immediately once ready", [] {
    static bool gateReady = false;
    auto coolingGate = +[](void* target, std::uint32_t requested, const void* context) -> bool {
      CHECK(reinterpret_cast<std::uintptr_t>(target) == world->target && requested == 1);
      CHECK(nativeContextGate(context, g_budget.identity));
      return gateReady;
    };
    World w; setup(w, arrow, "ZZZZ_Bullet_Arrow", true);
    w.game.jump(kClasses[0].gate, reinterpret_cast<std::uintptr_t>(static_cast<bool(__fastcall*)(void*, std::uint32_t, const void*)>(coolingGate)));
    gateReady = false;
    const auto successBefore = g_success.load(), capBefore = g_capacitySkips.load(), actionBefore = g_actionSkips.load();
    tick(0.06f); tick(0.06f);
    CHECK(w.fixtureConsumers == 0 && w.fixtureAdds == 0);
    CHECK(g_capacitySkips.load() == capBefore && g_actionSkips.load() == actionBefore + 2 && g_historyCount == 0);
    gateReady = true;
    tick(0.06f);
    CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 1 && g_success.load() == successBefore + 1);
    CHECK(w.field<int>(rows + 16, 4) == cap);
  });
  run("a normal arrow packet still credits its linked bullet by the full packet count", [] {
    World w; const auto bullet = setup(w); w.field(rows + 16, 4, 5);
    const auto packet = w.descriptor(6, 0x154c3b0, 4, 4, 396, "ZZZZ_Ammo_Arrow");
    w.field(packet, 0x190, bullet);
    const auto pool = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
    w.field(w.field<std::uintptr_t>(pool - 0x18, 0), 6 * 8, packet); w.field(pool - 0x10, 0, 7u);
    w.sitem(w.mainPayload, packet, 15);
    const auto before = g_success.load(); tick(); tick();
    CHECK(w.fixtureAdds == 1 && g_success.load() == before + 1 && w.field<int>(rows + 16, 4) == 20);
  });
  return 0;
}
