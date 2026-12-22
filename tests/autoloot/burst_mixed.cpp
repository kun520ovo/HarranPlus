// NativeBox copies its box code to the private world. The scenarios start
// outside the radius, enter on update 1 and leave received sources in view.
// worst_update_us measures the entire hook through the update that confirms item 100.
#if defined(__clang__)
#pragma clang diagnostic push
// The included standalone wmain falls through. Its renamed copy is never run.
#pragma clang diagnostic ignored "-Wreturn-type"
#endif
#define wmain existing_box_items_wmain
#include "box_items.cpp"
#undef wmain
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#include <algorithm>
#include <chrono>
#include <string>
#include <type_traits>

namespace burst {
using namespace scheduler_fixture;
using Clock = PickupClock;
using namespace std::chrono_literals;
static_assert(Clock::is_steady && std::is_same_v<Clock, PickupClock>);
static_assert(kPickupWorkTime == 2500us);
static_assert(kPickupDispatchWindow == 2188us);

enum Source { Ground, Body, Child, Parent };
enum Item { Cash, Parts, Ammo, Pistol, Plastic, Coffee, Medkit, Note, ItemCount };
constexpr const char* itemNames[] = {"cash", "parts", "ammo", "pistol", "plastic", "coffee", "medkit", "collectable"};
constexpr Source group[] = {Ground, Body, Parent, Child, Ground, Body, Child, Ground, Body, Child, Ground};
constexpr unsigned parentSlot = 2, childSlots[] = {3, 6, 9};
constexpr unsigned boxes = 10, targetCount = boxes * std::size(group), lootCount = targetCount - boxes;
constexpr unsigned firstId = 1000, stride = 0x600;
static_assert(lootCount == 100);

struct Target {
  Source source{};
  Item item{};
  std::uintptr_t root = 0, descriptor = 0;
  float x = 0;
  bool present = false, inRadiusList = true;
  unsigned published = 0, takenOn = 0, takes = 0, awards = 0, copies = 0, disables = 0, confirmed = 0;
};
struct Box { unsigned opened = 0, openCalls = 0, visuals = 0, children = 0; };
struct Scene {
  World& w;
  bool closed, immediate, distinct;
  const char* name() const { return distinct ? "100-distinct" : immediate ? "open-ready" : closed ? "open-delayed" : "preopen"; }
  std::array<bool, ItemCount> usedKind{};
  std::uintptr_t catalog = 0;
  unsigned nextDescriptor = 8;
  void assignDescriptor(Target& t) {
    if (!distinct || !usedKind[t.item]) {
      usedKind[t.item] = true;
      t.descriptor = desc[t.item];
      return;
    }
    // Copy two ordinary supported descriptor layouts and register a separate
    // canonical ID for each source. The special stock IDs remain unmodified.
    t.item = nextDescriptor % 2 ? Plastic : Pistol;
    t.descriptor = w.allocate(0x300);
    w.game.copy(t.descriptor - w.game.base, reinterpret_cast<const void*>(desc[t.item]), 0x300);
    w.field(t.descriptor, 0x58, 0x20000u + nextDescriptor);
    const auto name = std::string("fixture_loot_") + std::to_string(nextDescriptor);
    w.named(t.descriptor + 0x18, name.c_str());
    w.field(catalog, nextDescriptor++ * 8, t.descriptor);
  }
  std::array<Target, targetCount> targets{};
  std::array<Box, boxes> containers{};
  std::array<std::uintptr_t, ItemCount> desc{};
  std::uintptr_t roots = 0, mainWallet = 0, ammoRow = 0;
  Target* taking = nullptr;
  float playerX = -10.0f;
  unsigned update = 0, radiusCalls = 0, previousTakeUpdate = 0, lateRestarts = 0;
  Clock::time_point previousTakeEnd{};
  Clock::time_point created = Clock::now();

  unsigned index(std::uintptr_t address) const {
    CHECK(address >= roots && address - roots < targetCount * stride && (address - roots) % stride == 0);
    return static_cast<unsigned>((address - roots) / stride);
  }
  Target& at(void* object) { return targets[index(reinterpret_cast<std::uintptr_t>(object))]; }
  Target& member(unsigned box, unsigned slot) { return targets[box * std::size(group) + slot]; }
  void inventory();
  void populate();
  void publishChild(unsigned box);
};
Scene* scene = nullptr;

// One unit per source, including scalar wallets and a single direct state
// award. Loose items merge up to their actual descriptor maximum.
void Scene::inventory() {
  desc[Cash] = w.descriptors[0]; desc[Parts] = w.descriptors[1]; desc[Pistol] = w.descriptors[2];
  desc[Note] = w.descriptors[3]; desc[Plastic] = w.descriptors[5]; // NativeBox's Craft_PlasticTube
  desc[Ammo] = w.descriptor(4, 0x154c3b0, 4, 0, 396, "Ammo_PistolSmall");
  const auto bullet = w.descriptor(7, 0x154e0b8, 119, 0, 1, "Bullet_Pistol");
  w.field(bullet, 0x84, 396); w.field(desc[Ammo], 0x190, bullet);
  w.game.put(0x154e0b8 + 0x268, w.game.base + 0x725ef0);
  const auto pool = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
  const auto high = w.field<std::uintptr_t>(pool - 0x18, 0);
  w.field(high, 4 * 8, desc[Ammo]); w.field(high, 7 * 8, bullet); w.field(pool - 0x10, 0, 8u);

  desc[Medkit] = w.descriptor(6, 0x1558cb0, 2, 7, 4, "medkit");
  desc[Coffee] = w.descriptor(7, 0x1557e68, 9, 20, 198, "misc_coffee");
  w.field(desc[Medkit], 0x58, 463u); w.field(desc[Medkit], 0x78, 0xf0000207u);
  w.field(desc[Coffee], 0x58, 998u);
  // Keep the private 0x20000 pool and register the two stock low IDs separately.
  const auto lowNode = w.allocate(0x40), low = w.allocate(999 * 8);
  w.field(pool, 0, lowNode + 0x20); w.field(lowNode, 0, -2); w.field(lowNode, 8, low);
  w.field(lowNode, 0x10, 999u); w.field(low, 463 * 8, desc[Medkit]); w.field(low, 998 * 8, desc[Coffee]);
  nativeCode(w, 0xcd8b10, 0xf6); nativeCode(w, 0x749bf0, 14); nativeCode(w, 0x725d80, 8);
  w.game.put(0x1563750 + 0x7e8, w.game.base + 0x749bf0);
  w.game.put(0x1558cb0 + 0x7e8, w.game.base + 0x725d80);

  const auto ammoWallet = w.allocate(0x80);
  ammoRow = w.allocate(16); w.field(ammoRow, 0, w.field<unsigned>(bullet, 0x58));
  w.field(ammoWallet, 0, w.game.base + GameLayout::walletVtableRva); w.field(ammoWallet, 0x40, ammoRow);
  w.field(ammoWallet, 0x48, 1u); w.field(ammoWallet, 0x4c, 1u);
  mainWallet = w.allocate(0x80);
  for (auto [wallet, table] : {std::pair<std::uintptr_t, std::uintptr_t>{mainWallet, GameLayout::mainVtableRva},
                               {w.net, 0x1728ac8}}) {
    w.field(wallet, 0, w.game.base + table); w.game.put(table + 0x68, w.game.base + 0xcd5280);
    w.field(wallet, 0x40, w.allocate(lootCount * 8)); w.field(wallet, 0x4c, lootCount); w.field(wallet, 0x58, int(lootCount));
  }
  w.field(w.aggregate, GameLayout::inventoryWalletsOffset + 8 * GameLayout::ammoWalletIndex, ammoWallet);
  w.field(w.aggregate, GameLayout::inventoryWalletsOffset + 8 * GameLayout::mainWalletIndex, mainWallet);
  const int order[] = {0, 8, 1, 3, 4}; // money, repair, ammo, loose, main
  const auto route = w.allocate(sizeof(order)); w.game.copy(route - w.game.base, order, sizeof(order));
  w.field(w.aggregate, 0x90, route); w.field(w.aggregate, 0x98, unsigned(std::size(order)));
  // NativeBox makes the player active. BodyContainer reads the shared skills
  // owner in this state. Zero Thorough Search gives exactly one main award.
  const auto skills = w.field<std::uintptr_t>(w.player, 0xe58), table = w.field<std::uintptr_t>(skills, 0xd0);
  w.game.put(0x1c122c8, skills);
  w.field(w.field<std::uintptr_t>(w.field<std::uintptr_t>(table, 0), 0x32a * 8), 8, 0.0f);
}

void Scene::publishChild(unsigned box) {
  auto& b = containers[box];
  auto& parent = member(box, parentSlot);
  CHECK(b.children < std::size(childSlots) && w.field<int>(parent.root, 0x338) == 1);
  auto& child = member(box, childSlots[b.children]);
  CHECK(!child.present);
  identity(w, child.root, kContainerItemIndex, firstId + index(child.root));
  w.sitem(child.root + 0x330, child.descriptor, 1);
  w.field(child.root, 0x3f8, parent.root); w.field(child.root, 0x1a0, w.game.base + 0x165cb60);
  w.field(child.root, 0x1a8, std::uint8_t{1}); w.field(child.root, 0x1b0, std::uint8_t{1});
  const auto link = w.allocate(0x30) + 0x20, tail = w.field<std::uintptr_t>(parent.root, 0x4a8);
  w.field(link - 0x20, 0, child.root + 0x58); w.field(link - 0x18, 0, child.root); w.field(link, 8, tail);
  if (tail) w.field(tail, 0, link); else w.field(parent.root, 0x4a0, link);
  w.field(parent.root, 0x4a8, link); w.field(parent.root, 0x4b0, ++b.children);
  child.published = update; child.present = true;
}

void Scene::populate() {
  // The private arena also contains executable fixture leaves below 0x90000.
  CHECK(w.arena < 0x90000); w.arena = 0x90000;
  inventory(); roots = w.allocate(targetCount * stride);
  if (distinct) {
    const auto pool = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
    const auto original = w.field<std::uintptr_t>(pool - 0x18, 0);
    catalog = w.allocate((8 + lootCount) * 8);
    w.game.copy(catalog - w.game.base, reinterpret_cast<const void*>(original), 8 * sizeof(std::uintptr_t));
    w.field(pool - 0x18, 0, catalog); w.field(pool - 0x10, 0, 8u + lootCount);
  }
  constexpr Item common[] = {Cash, Parts, Ammo, Pistol, Plastic, Coffee, Medkit};
  constexpr Item boxed[] = {Plastic, Medkit, Coffee, Pistol};
  unsigned ordinary = 0, boxItem = 0;
  for (unsigned i = 0; i < targetCount; ++i) {
    auto& t = targets[i]; const auto box = i / std::size(group);
    t.root = roots + i * stride; t.source = group[i % std::size(group)];
    t.x = 0.25f * (1 + (t.source == Child || t.source == Parent ? box : i % 10));
    if (t.source == Child) {
      t.item = boxed[boxItem++ % std::size(boxed)]; t.inRadiusList = box % 2 != 0;
      assignDescriptor(t);
      continue; // No child identity, SItem or list node until generation.
    }
    t.present = true;
    const auto cls = t.source == Ground ? 0u : t.source == Body ? 1u : kComplexContainerIndex;
    identity(w, t.root, cls, firstId + i);
    if (t.source == Parent) { w.field(t.root, 0x338, closed ? 2 : 1); continue; }
    t.item = common[(ordinary++ + box) % std::size(common)];
    if (t.source == Body) {
      if (i == 1) t.item = Note;
      w.field(t.root, 0x338, 1); w.field(t.root, 0x4f0, 0xffffffffu);
    }
    assignDescriptor(t);
    w.sitem(t.root + kClasses[cls].payload, t.descriptor, 1);
  }
  if (!closed) for (unsigned b = 0; b < boxes; ++b)
    while (containers[b].children < std::size(childSlots)) publishChild(b);
}

void __fastcall movementUpdate(void* object, float delta) {
  recordingUpdate(object, delta);
  if (!scene->closed || scene->immediate) return;
  for (unsigned i = 0; i < boxes; ++i) {
    const auto& b = scene->containers[i];
    if (!b.opened || b.children == std::size(childSlots)) continue;
    const unsigned due = b.opened + 1 + i + b.children * (1 + i % 3);
    if (scene->update >= due) scene->publishChild(i);
  }
}
float __fastcall gameSeconds(void*) { return std::chrono::duration<float>(Clock::now() - scene->created).count(); }
float* __fastcall position(void* object, float* out) {
  const auto address = reinterpret_cast<std::uintptr_t>(object);
  out[0] = address == world->player ? scene->playerX : scene->targets[scene->index(address - 0x18)].x;
  out[1] = out[2] = 0.0f; return out;
}
bool __fastcall radius(void* level, NativeVector* out, const float* pos, float r, const void* selector, bool flag, const int* kind) {
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level && pos && pos[0] == scene->playerX && !pos[1] && !pos[2]);
  CHECK(r == 10.0f && !selector && !flag && !kind);
  std::array<std::uintptr_t, targetCount> controls{};
  unsigned n = 0;
  for (const auto& t : scene->targets)
    if (t.present && t.inRadiusList && std::abs(t.x - pos[0]) <= r) {
      // Half the opened parents disappear from future range queries. Their
      // delayed children are also absent and must be reached through the box.
      const auto box = scene->index(t.root) / std::size(group);
      if (t.source == Parent && scene->closed && box % 2 == 0 && scene->containers[box].opened) continue;
      controls[n++] = t.root + 0x18;
    }
  CHECK(scene->update || n == 0); ++scene->radiusCalls;
  out->count = out->capacity = n; out->buffer = 0;
  if (n) {
    auto* list = std::malloc(n * sizeof(controls[0])); CHECK(list);
    std::memcpy(list, controls.data(), n * sizeof(controls[0])); out->buffer = reinterpret_cast<std::uintptr_t>(list);
  }
  return true;
}
void* __fastcall resolve(void* level, int id) {
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level);
  if (id < int(firstId) || id >= int(firstId + targetCount)) return nullptr;
  const auto& t = scene->targets[id - firstId]; return t.present ? reinterpret_cast<void*>(t.root + 0x28) : nullptr;
}
void __fastcall opened(void* object) {
  auto& t = scene->at(object); auto& b = scene->containers[scene->index(t.root) / std::size(group)];
  CHECK(t.source == Parent && scene->closed && world->field<int>(t.root, 0x338) == 1);
  ++b.openCalls; b.opened = scene->update;
  if (scene->immediate) while (b.children < std::size(childSlots))
    scene->publishChild(scene->index(t.root) / std::size(group));
}
void __fastcall visual(void* object, int, void*, bool, bool) {
  auto& t = scene->at(object); CHECK(t.source == Parent && world->field<int>(t.root, 0x338) == 1);
  ++scene->containers[scene->index(t.root) / std::size(group)].visuals;
}
void __fastcall copy(void* dest, void* src) {
  auto* t = scene->taking; CHECK(t && t->source == Child && reinterpret_cast<std::uintptr_t>(src) == t->root + 0x330);
  std::memcpy(dest, src, 0xc0); ++t->copies;
}
void __fastcall disable(void* control, bool enabled) {
  auto* t = scene->taking; CHECK(t && !enabled && reinterpret_cast<std::uintptr_t>(control) == t->root + 0x18);
  world->field(t->root, 0x1b0, std::uint8_t{0}); ++t->disables;
}
std::uint32_t __fastcall takeQuery(void*, const void*) { return 1; }
bool __fastcall takeGate(void*, std::uint32_t action, const void*) { return action == 1; }

std::uintptr_t __fastcall award(void* actor, void* payload, std::uint32_t origin, bool inherited, std::uint32_t groupId, void* context) {
  auto* t = scene->taking;
  CHECK(t && reinterpret_cast<std::uintptr_t>(actor) == world->player && !inherited && !groupId && !context);
  CHECK(origin == (t->source == Ground ? 11u : 2u));
  auto address = reinterpret_cast<std::uintptr_t>(payload);
  std::uintptr_t desc = 0; int quantity = 0;
  CHECK(readField(address, 0, quantity) && quantity == 1 && readField(address, 0x20, desc) && desc == t->descriptor);
  CHECK(t->source != Child || address != t->root + 0x330);
  ++t->awards;
  if (t->item == Cash || t->item == Parts) return fixtureAdd(actor, payload, 2, inherited, groupId, context);
  ++world->fixtureAdds;
  if (t->item == Ammo) { world->field(scene->ammoRow, 4, world->field<int>(scene->ammoRow, 4) + quantity); return 0; }
  const auto wallet = t->item == Pistol ? scene->mainWallet : world->net;
  const auto rows = world->field<std::uintptr_t>(wallet, 0x40);
  const auto n = world->field<unsigned>(wallet, 0x48); const int limit = world->field<int>(desc, 0x164);
  for (unsigned i = 0; i < n; ++i) {
    const auto item = world->field<std::uintptr_t>(rows, 8 * i);
    if (world->field<std::uintptr_t>(item, 0x60) != desc) continue;
    const int held = world->field<int>(item, 0x40);
    if (held < limit) { world->field(item, 0x40, held + quantity); return item; }
  }
  CHECK(n < lootCount); const auto item = world->allocate(0x140);
  world->sitem(item + 0x40, desc, quantity); world->field(rows, 8 * n, item); world->field(wallet, 0x48, n + 1); return item;
}
void __fastcall consume(void* actor, void* object, const void* context) {
  auto& t = scene->at(object);
  CHECK(t.present && scene->update && !scene->taking && nativeContextGate(context, g_budget.identity));
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player); ++world->fixtureConsumers;
  // A native action may finish late. A second action after one already
  // returned past this update's production deadline is observable separately.
  if (scene->previousTakeUpdate == scene->update && scene->previousTakeEnd - g_budget.started >= kPickupDispatchWindow)
    ++scene->lateRestarts;
  if (t.source != Parent) { ++t.takes; t.takenOn = scene->update; scene->taking = &t; }
  if (t.source == Parent || t.source == Child) {
    const auto& cls = kClasses[t.source == Child ? kContainerItemIndex : kComplexContainerIndex];
    const auto action = gameFunction<QueryAction>(cls.query)(object, context);
    CHECK(action == (t.source == Child ? 1u : 6u) && gameFunction<GateAction>(cls.gate)(object, action, context));
    CHECK(gameFunction<SubmitAction>(cls.submit)(object, action, context));
  } else if (t.item == Note) {
    CHECK(t.source == Body); const auto row = world->allocate(8);
    world->field(row, 0, world->field<unsigned>(scene->desc[Note], 0x58)); world->field(row, 5, std::uint8_t{1});
    world->field(world->state, 0x40, row); world->field(world->state, 0x48, 1u); world->field(world->state, 0x4c, 1u);
    ++t.awards;
  } else {
    const auto cls = t.source == Ground ? 0u : 1u;
    hookAddCore(actor, reinterpret_cast<void*>(t.root + kClasses[cls].payload), cls == 0 ? 11u : 2u, false, 0, nullptr);
  }
  scene->taking = nullptr;
  scene->previousTakeUpdate = scene->update; scene->previousTakeEnd = Clock::now();
}
void bindScene(World& w) {
  w.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&radius)); w.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&resolve));
  w.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&position)); w.game.jump(0x191c60, reinterpret_cast<std::uintptr_t>(&position));
  for (auto cls : {0u, 1u}) {
    w.game.jump(kClasses[cls].query, reinterpret_cast<std::uintptr_t>(&takeQuery));
    w.game.jump(kClasses[cls].gate, reinterpret_cast<std::uintptr_t>(&takeGate));
  }
  w.game.put(0x165a950 + 0x640, reinterpret_cast<std::uintptr_t>(&opened)); w.game.jump(0xef4340, reinterpret_cast<std::uintptr_t>(&visual));
  w.game.put(0x137e980, reinterpret_cast<std::uintptr_t>(&gameSeconds));
  w.game.jump(0x6f2880, reinterpret_cast<std::uintptr_t>(&copy)); w.game.put(0x165c078 + 0x1a8, reinterpret_cast<std::uintptr_t>(&disable));
  g_original[kUpdateHookIndex].store(reinterpret_cast<void*>(&movementUpdate));
  g_consumerOverride.store(&consume);
  g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&award));
}

long long epochUs(Clock::time_point time) { return std::chrono::duration_cast<std::chrono::microseconds>(time.time_since_epoch()).count(); }

struct FrameTimer {
  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
  FrameTimer() { if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr); CHECK(timer); }
  ~FrameTimer() { CloseHandle(timer); }
  void waitUntil(Clock::time_point target) const {
    using WinTicks = std::chrono::duration<long long, std::ratio<1, 10000000>>;
    const auto remaining = std::chrono::ceil<WinTicks>(target - Clock::now()).count();
    if (remaining <= 0) return;
    LARGE_INTEGER due{}; due.QuadPart = -remaining;
    CHECK(SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE));
    CHECK(WaitForSingleObject(timer, 30000) == WAIT_OBJECT_0);
  }
};

struct Measurement {
  long long entryUs = 0, firstUs = -1, lastUs = -1, lastBeginUs = 0, worstUs = 0, tailWorstUs = 0;
  unsigned firstUpdate = 0, lastUpdate = 0, worstUpdate = 0, overBudget = 0, cadenceErrors = 0;

  void observe(Clock::time_point begin, Clock::time_point end,
               unsigned update, unsigned prior, unsigned total) {
    const auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - begin).count();
    if (!lastUpdate) {
      if (duration > worstUs) { worstUs = duration; worstUpdate = update; }
      if (end - begin > kPickupWorkTime) ++overBudget;
    } else tailWorstUs = std::max<long long>(tailWorstUs, duration);
    if (total == prior) return;
    if (!prior) { firstUpdate = update; firstUs = epochUs(end) - entryUs; }
    if (prior < lootCount && total == lootCount) { lastUpdate = update; lastUs = epochUs(end) - entryUs; lastBeginUs = epochUs(begin); }
  }
};

bool verifyInventory(const Scene& s, const std::array<int, ItemCount>& expected) {
  auto& w = s.w; std::array<int, ItemCount> amounts{};
  amounts[Cash] = w.field<int>(w.money, 0x40) - 500; amounts[Parts] = w.field<int>(w.repair, 0x40) - 200;
  amounts[Ammo] = w.field<int>(s.ammoRow, 4);
  const auto stateRow = w.field<std::uintptr_t>(w.state, 0x40);
  if (w.field<unsigned>(w.state, 0x48) == 1 && stateRow && w.field<unsigned>(stateRow, 0) == w.field<unsigned>(s.desc[Note], 0x58) &&
      w.field<std::uint8_t>(stateRow, 4) == 0 && w.field<std::uint8_t>(stateRow, 5) == 1) amounts[Note] = 1;
  std::array<unsigned, targetCount> unitsBySource{};
  for (auto wallet : {s.mainWallet, w.net}) {
    const auto count = w.field<unsigned>(wallet, 0x48); CHECK(count <= lootCount);
    const auto rows = w.field<std::uintptr_t>(wallet, 0x40);
    for (unsigned i = 0; i < count; ++i) {
      const auto stored = w.field<std::uintptr_t>(rows, 8 * i), descriptor = w.field<std::uintptr_t>(stored, 0x60);
      const auto source = std::find_if(s.targets.begin(), s.targets.end(), [descriptor](const auto& t) {
        return t.source != Parent && t.descriptor == descriptor;
      });
      CHECK(source != s.targets.end());
      const auto kind = source->item;
      unitsBySource[source - s.targets.begin()] += w.field<int>(stored, 0x40);
      CHECK(kind < ItemCount && (wallet == s.mainWallet) == (kind == Pistol));
      amounts[kind] += w.field<int>(stored, 0x40);
    }
  }
  if (s.distinct) for (const auto& t : s.targets) {
    if (t.source == Parent) continue;
    const auto id = w.field<unsigned>(t.descriptor, 0x58);
    CHECK(std::count_if(s.targets.begin(), s.targets.end(), [&](const auto& other) {
      return other.source != Parent && w.field<unsigned>(other.descriptor, 0x58) == id;
    }) == 1);
    if (t.item == Pistol || t.item == Plastic || t.item == Coffee || t.item == Medkit)
      CHECK(unitsBySource[s.index(t.root)] == 1);
  }
  std::printf("INVENTORY round=%s distinct_ids=%u", s.name(), s.distinct ? lootCount : ItemCount);
  for (unsigned i = 0; i < ItemCount; ++i) std::printf(" %s=%d/%d", itemNames[i], amounts[i], expected[i]);
  std::puts(""); return amounts == expected;
}

bool verifyTargets(Scene& s) {
  std::array<int, ItemCount> expected{}; std::array<unsigned, 3> confirmed{};
  unsigned duplicateAwards = 0, delayedBoxes = 0, delayedItems = 0, parentOnly = 0, errors = 0;
  for (const auto& h : g_history) if (h.occupied() && h.done()) {
    CHECK(h.localId >= int(firstId) && h.localId < int(firstId + targetCount));
    auto& t = s.targets[h.localId - firstId]; CHECK(t.root == h.root && t.source != Parent); ++t.confirmed;
  }
  for (auto& t : s.targets) {
    if (t.source == Parent) continue;
    ++expected[t.item]; confirmed[t.source] += (t.confirmed == 1);
    if (t.awards > 1) duplicateAwards += t.awards - 1;
    bool ok = t.present && t.takes == 1 && t.awards == 1 && t.confirmed == 1;
    if (t.source == Child) {
      ok = ok && t.copies == 1 && t.disables == 1 && (s.w.field<std::uint8_t>(t.root, 0x400) & 1) && !s.w.field<std::uint8_t>(t.root, 0x1b0);
      if (t.confirmed == 1 && !t.inRadiusList) ++parentOnly;
    }
    if (!ok && ++errors <= 8) std::fprintf(stderr, "TARGET id=%u item=%s takes=%u awards=%u confirmed=%u copy=%u disable=%u\n",
      firstId + s.index(t.root), itemNames[t.item], t.takes, t.awards, t.confirmed, t.copies, t.disables);
  }
  unsigned readyUpdateTakes = 0, maxReadyWait = 0;
  for (unsigned i = 0; i < boxes; ++i) {
    const auto& b = s.containers[i];
    if (b.openCalls != unsigned(s.closed) || b.visuals != unsigned(s.closed) || b.children != std::size(childSlots) ||
        s.w.field<int>(s.member(i, parentSlot).root, 0x338) != 1) ++errors;
    unsigned late = 0;
    for (unsigned j = 0; j < std::size(childSlots); ++j) {
      const auto& child = s.member(i, childSlots[j]);
      if (s.immediate && child.published != b.opened) ++errors;
      if (s.closed && child.confirmed) {
        CHECK(child.takenOn >= child.published);
        const auto waited = child.takenOn - child.published;
        readyUpdateTakes += waited == 0;
        maxReadyWait = std::max(maxReadyWait, waited);
      }
      if (s.closed && !s.immediate && b.opened && child.published == b.opened + 1 + i + j * (1 + i % 3) && child.confirmed) ++late;
      if (!s.closed && child.published) ++errors;
    }
    delayedItems += late; delayedBoxes += late == std::size(childSlots);
  }
  std::printf("SOURCES round=%s ground=%u/40 body=%u/30 box_items=%u/30 duplicate_awards=%u parent_list_only=%u delayed_boxes=%u delayed_items=%u id_errors=%u\n",
    s.name(), confirmed[Ground], confirmed[Body], confirmed[Child], duplicateAwards, parentOnly, delayedBoxes, delayedItems, errors);
  const bool inventory = verifyInventory(s, expected);
  if (s.closed) std::printf("CHILD_TIMING round=%s ready_update_takes=%u/30 max_ready_wait_updates=%u\n",
                           s.name(), readyUpdateTakes, maxReadyWait);
  return inventory && !errors && !duplicateAwards && confirmed == std::array<unsigned, 3>{40, 30, 30} && parentOnly == 15 &&
         delayedBoxes == (s.closed && !s.immediate ? boxes : 0u) && delayedItems == (s.closed && !s.immediate ? 30u : 0u);
}

bool round(bool closed, bool immediate = false, bool distinct = false) {
  World w; NativeBox native(w, closed); Scene s{w, closed, immediate, distinct}; scene = &s;
  const char* name = s.name(); fixture::label = name;
  s.populate(); bindScene(w); Measurement m; FrameTimer timer;
  constexpr auto framePeriod = 16667us; // nominal 60 Hz; hook delta always uses actual host time
  auto previous = Clock::now(); timer.waitUntil(previous + framePeriod);
  auto outside = Clock::now(); const auto outsideSuccess = g_success.load();
  tick(std::chrono::duration<float>(outside - previous).count()); previous = outside;
  const auto outsideScans = s.radiusCalls;
  const bool outsideOk = outsideScans == 1 && !w.fixtureConsumers && g_success.load() == outsideSuccess;
  const auto base = pickupHookDiagnostics();
  unsigned total = 0; std::uint64_t visitsAtCompletion = 0; bool revisited = false;
  // All 70 ground/body controls stay eligible if history loses their receipts.
  // Revisit the final, stable radius vector twice to expose duplicate awards.
  const auto finalVectorSize = static_cast<unsigned>(std::count_if(s.targets.begin(), s.targets.end(), [](const Target& t) { return t.inRadiusList; }));
  constexpr unsigned maxUpdates = 900;
  unsigned updates = 0;
  while (updates < maxUpdates) {
    timer.waitUntil(previous + framePeriod);
    const auto scans = s.radiusCalls; const auto accepted = g_acceptedTicks.load();
    s.update = ++updates; s.playerX = 0.0f;
    const auto begin = Clock::now();
    if (updates == 1) m.entryUs = epochUs(begin);
    hookUpdate(reinterpret_cast<void*>(movement), std::chrono::duration<float>(begin - previous).count());
    const auto end = Clock::now(); previous = begin;
    if (g_acceptedTicks.load() != accepted + 1) ++m.cadenceErrors;
    // Active frames (before completion or while boxes are opening) must scan immediately;
    // stationary idle tail frames throttle cleanly via adaptive 20 Hz cadence.
    if ((!m.lastUpdate || g_activeBoxCount > 0) && s.radiusCalls != scans + 1) ++m.cadenceErrors;
    const auto prior = total; total = static_cast<unsigned>(g_success.load() - base.successfulReceipts);
    m.observe(begin, end, updates, prior, total);
    if (m.lastUpdate == updates) visitsAtCompletion = g_candidates.load();
    if (m.lastUpdate && updates > m.lastUpdate && g_candidates.load() - visitsAtCompletion >= 2u * finalVectorSize) { revisited = true; break; }
    if (epochUs(end) - m.entryUs > 30000000) break;
  }
  const auto after = pickupHookDiagnostics();
  const auto submitted = after.submitted - base.submitted, unknown = after.unconfirmedSubmits - base.unconfirmedSubmits;
  const auto openedCount = after.boxesOpened - base.boxesOpened, requests = after.boxOpenRequests - base.boxOpenRequests;
  const auto skippedDuplicates = after.duplicateSkips - base.duplicateSkips;
  const bool targets = verifyTargets(s);
  const bool ok = targets && outsideOk && !m.cadenceErrors && !s.lateRestarts && total == lootCount && submitted == lootCount && !unknown &&
    requests == unsigned(closed) * boxes && openedCount == requests && w.fixtureConsumers == lootCount + requests &&
    w.fixtureAdds == lootCount - 1 && !w.fixtureGenerators && m.firstUpdate && m.lastUpdate && revisited && skippedDuplicates > 0;
  std::printf("BURST round=%s result=%s confirmed=%u/100 submitted=%llu unconfirmed=%llu opens=%llu scans=%u/%u cadence_errors=%u "
    "first_update=%u first_us=%lld last_update=%u last_us=%lld worst_update=%u worst_update_us=%lld over_budget=%u "
    "mean_update_interval_us=%.1f late_restarts=%u budget_deferrals=%llu tail_updates=%u tail_worst_us=%lld suppressed_revisits=%llu\n",
    name, ok ? "PASS" : "FAIL", total, submitted, unknown, openedCount, s.radiusCalls - outsideScans, updates, m.cadenceErrors,
    m.firstUpdate, m.firstUs, m.lastUpdate, m.lastUs, m.worstUpdate, m.worstUs, m.overBudget,
    m.lastUpdate > 1 ? double(m.lastBeginUs - m.entryUs) / (m.lastUpdate - 1) : 0.0, s.lateRestarts, after.timeDeferrals - base.timeDeferrals,
    m.lastUpdate ? updates - m.lastUpdate : 0, m.tailWorstUs, skippedDuplicates);
  std::fflush(stdout); scene = nullptr; return ok;
}
} // namespace burst

int wmain(int argc, wchar_t** argv) {
  if (argc != 2) { std::fprintf(stderr, "Usage: burst_mixed.exe <pinned 1.55 gamedll_x64_rwdi.dll>\n"); return 2; }
  SetUnhandledExceptionFilter(fixture::exceptionReport);
  CHECK(!GetModuleHandleW(L"gamedll_x64_rwdi.dll") && !GetModuleHandleW(L"engine_x64_rwdi.dll"));
  nativeImage = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
  if (!nativeImage || !dying_light::runtime::validateGameIdentity(nativeImage)) {
    std::fprintf(stderr, "Cannot read the pinned Steam 1.55 x64 game image or SHA-256 mismatch.\n");
    if (nativeImage) FreeLibrary(nativeImage);
    return 2;
  }
  const bool preopen = burst::round(false);
  const bool immediate = burst::round(true, true);
  const bool closed = burst::round(true);
  const bool distinct = burst::round(true, true, true);
  CHECK(FreeLibrary(nativeImage)); nativeImage = nullptr;
  CHECK(!GetModuleHandleW(L"gamedll_x64_rwdi.dll") && !GetModuleHandleW(L"engine_x64_rwdi.dll"));
  return preopen && immediate && closed && distinct ? 0 : 1;
}
