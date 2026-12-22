// Target class definitions, batch header checks, radius enumeration, corpse/container identity guards.
using QueryAction = std::uint32_t (__fastcall*)(void*, const void*);
using GateAction = bool (__fastcall*)(void*, std::uint32_t, const void*);
using SubmitAction = bool (__fastcall*)(void*, std::uint32_t, const void*);
using NativePosition = float* (__fastcall*)(void*, float*);
using NativeFree = void (__cdecl*)(void*);
struct NativeVector {
  std::uintptr_t buffer = 0;
  std::uint32_t count = 0, capacity = 0;
  std::int32_t allocatorTag = 0x33;
  std::uint32_t reserved = 0;
};
static_assert(sizeof(NativeVector) == 24 && offsetof(NativeVector, allocatorTag) == 16,
              "native ttl vector extent includes allocator metadata");
using NativeFindRadius = bool (__fastcall*)(void*, NativeVector*, const float*, float,
                                            const void*, bool, const int*);
constexpr std::uint8_t kFindRadiusBytes[] = {
  0x40,0x55,0x53,0x57,0x41,0x57,0x48,0x8d,0x6c,0x24,0xd9,0x48,0x81,0xec,0x88,0x00,0x00,0x00
};
constexpr std::uint8_t kPositionBytes[] = {
  0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x08,0x48,0x8b,0xda,0x48,0x8b,0x88,
  0xe8,0x00,0x00,0x00,0xe8,0xb7,0x99,0x34,0x00,0x8b,0x48,0x0c,0x89,0x0b,0x8b,0x48,
  0x1c,0x8b,0x40,0x2c,0x89,0x43,0x08,0x48,0x8b,0xc3,0x89,0x4b,0x04,0x48,0x83,0xc4,
  0x20,0x5b,0xc3
};
constexpr std::uint8_t kPlayerPositionBytes[] = {
  0x8b,0x81,0x08,0x08,0x00,0x00,0x89,0x02,0x8b,0x81,0x0c,0x08,0x00,0x00,0x89,0x42,
  0x04,0x8b,0x81,0x10,0x08,0x00,0x00,0x89,0x42,0x08,0x48,0x8b,0xc2,0xc3
};
constexpr std::uint8_t kDropQuery[] = {
  0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20
};
constexpr std::uint8_t kGatePrefix[] = {
  0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30
};
constexpr std::uint8_t kDropSubmit[] = {
  0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x80,0x79,0x50,0x00
};
constexpr std::uint8_t kBodyQuery[] = {
  0x48,0x83,0xb9,0x60,0x05,0x00,0x00,0x00,0x74,0x0a,0x48,0x83,0xb9,0x68,0x05,0x00,
  0x00,0x00,0x75,0x06,0x83,0x7a,0x08,0x00,0x74,0x03,0x33,0xc0,0xc3,0xe9,0x0e,0x00,0x00,0x00
};
constexpr std::uint8_t kBodySubmit[] = {
  0x48,0x8b,0xc4,0x55,0x56,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x8d,0x6c,0x24,0xa0
};
constexpr std::uint8_t kContainerQuery[] = {
  0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x81,0xec,0xc0,0x00,0x00,0x00
};
constexpr std::uint8_t kContainerSubmit[] = {
  0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x56,0x57,0x41,0x54
};
constexpr std::uint8_t kTrashPrepareBeforeReady[] = {
  0xe8,0x84,0x05,0,0,0xc7,0x83,0x6c,0x04,0,0,1,0,0,0,0xc7,0x83,0x10,0x03,0,0,1,0,0,0
};
constexpr std::uint8_t kTrashEmptyBranch[] = {
  0x39,0xbb,0xd8,0x04,0,0,0x0f,0x85,0xbd,0,0,0,0x48,0x8b,0x03,0x45,0x33,0xc0,0x48,0x8b,0xcb,
  0x41,0x8d,0x50,0x05,0xff,0x90,0x10,0x06,0,0
};
constexpr std::uint8_t kEmptyBodySubmit[] = {
  0x44,0x38,0xae,0x90,0x05,0x00,0x00,0x0f,0x84,0xcd,0x00,0x00,0x00,0xb9,0xf0,0x00,
  0x00,0x00,0xff,0x15,0x3b,0xff,0x91,0x00
};
constexpr std::uint8_t kEmptyBodyState5[] = {
  0x48,0x8b,0x06,0x45,0x33,0xc0,0x48,0x8b,0xce,0x41,0x8d,0x50,0x05,0xff,0x90,0x10,
  0x06,0x00,0x00,0xeb,0x7e
};
constexpr std::uint8_t kEmptyBodyQuery[] = {
  0x80,0xbb,0x90,0x05,0x00,0x00,0x00,0x75,0x31,0x48,0x81,0xc1,0x30,0x09,0x00,0x00
};

struct TargetClass {
  std::uintptr_t primary, control, igs, query, gate, submit, payload;
  std::uintptr_t shared;
};
constexpr TargetClass kClasses[] = {
  {0x153f4e0,0x153fb18,0x153fdb8,0x6e2310,0x6e2430,0x6e2640,0x450,0x153f460}, // [0] DroppedItem
  {0x164b528,0x164bb78,0x164be18,0xa5bd00,0xa5bae0,0xa5a420,0x388,0x164c5e0}, // [1] BodyContainer
  {0x165e268,0x165e8b0,0x165eb50,0xa775d0,0xa78370,0xa784f0,0x388,0x165f318}, // [2] Container
  {0x151d1c0,0x151e360,0x151e600,0x18e280,0x18e820,0x18e7c0,0,0x151cf38},     // [3] HumanAI
  {0x165ba58,0x165c078,0x165c318,0xa69fd0,0xa6a230,0xa6a280,0x330,0x165cae0}, // [4] ContainerItem
  {0x165a950,0x165afa8,0x165b248,0xa6d0f0,0xa6d610,0xa6d6f0,0,0x165ba10},     // [5] ComplexContainer
  {0x1546cb0,0x1547310,0x15475b0,0x70ec00,0x70eee0,0x70ef80,0x380,0x1546c10}, // [6] ItemSpawner
  {0x15485a8,0x1548c08,0x1547dc8,0x70ec00,0x70eee0,0x70ef80,0x380,0x1548590}, // [7] ItemSpawnerRandom
  {0x165cfd8,0x165d630,0x165d8d0,0xa6d0f0,0xa6d610,0xa6d6f0,0,0x165e098},     // [8] ComplexContainerArea
  {0x16586b0,0x1658cc8,0x1658f68,0xa687b0,0xa688b0,0xa68930,0x330,0x1659730}  // [9] CollectableObject
};
static_assert(std::size(kClasses) == 10, "g_recognized size must match kClasses");
constexpr std::size_t kContainerItemIndex = 4, kComplexContainerIndex = 5;
constexpr std::size_t kItemSpawnerIndex = 6, kItemSpawnerRandomIndex = 7, kComplexContainerAreaIndex = 8;
constexpr std::size_t kCollectableObjectIndex = 9;
bool isItemSpawnerClass(const TargetClass* cls) noexcept {
  return cls == &kClasses[kItemSpawnerIndex] || cls == &kClasses[kItemSpawnerRandomIndex];
}
bool isComplexBoxClass(const TargetClass* cls) noexcept {
  return cls == &kClasses[kComplexContainerIndex] || cls == &kClasses[kComplexContainerAreaIndex];
}

NativeFree g_engineFree = nullptr;
bool verifiedCrtFree(std::uintptr_t base, std::uintptr_t slot, NativeFree& result) noexcept {
  std::uintptr_t address = 0;
  if (!readField(base, slot, address) || address == 0) return false;
  const auto crt = GetModuleHandleW(L"ucrtbase.dll");
  const auto expected = crt != nullptr ? GetProcAddress(crt, "free") : nullptr;
  if (expected == nullptr || reinterpret_cast<std::uintptr_t>(expected) != address) return false;
  result = reinterpret_cast<NativeFree>(address);
  return true;
}
struct VectorScope {
  NativeVector vector;
  NativeFree release = nullptr;
  explicit VectorScope(NativeFree function) noexcept : release(function) {}
  ~VectorScope() {
    if (vector.buffer != 0 && release != nullptr) release(reinterpret_cast<void*>(vector.buffer));
  }
  bool valid() const noexcept {
    // Allow up to 4096 raw world objects in a crowded room; Stage 1 filters down to loot classes.
    return vector.count <= 4096u && vector.count <= vector.capacity &&
           (vector.count == 0 || vector.buffer != 0);
  }
};
bool classSlots(std::uintptr_t base, const TargetClass& cls) noexcept {
  return slotMatch(base, cls.primary, 0x598, cls.query) &&
         slotMatch(base, cls.primary, 0x418, cls.gate) &&
         slotMatch(base, cls.primary, 0x460, cls.submit);
}
bool enumerationGuards(std::uintptr_t base, std::uintptr_t engine) noexcept {
  constexpr ByteSite engineSites[] = {
    {addresses::engine::kFindRadiusRva, kFindRadiusBytes, sizeof(kFindRadiusBytes)},
    {addresses::engine::kPositionRva, kPositionBytes, sizeof(kPositionBytes)},
    {kGetLevelRva, kGetLevelBytes, sizeof(kGetLevelBytes)}
  };
  constexpr ByteSite gameSites[] = {
    {addresses::game::player::kPositionRva, kPlayerPositionBytes, sizeof(kPlayerPositionBytes)},
    {0x6e2310, kDropQuery, sizeof(kDropQuery)}, {0x6e2430, kGatePrefix, sizeof(kGatePrefix)},
    {0x6e2640, kDropSubmit, sizeof(kDropSubmit)}, {0xa5bd00, kBodyQuery, sizeof(kBodyQuery)},
    {0xa5bae0, kGatePrefix, sizeof(kGatePrefix)}, {0xa5a420, kBodySubmit, sizeof(kBodySubmit)},
    {0xa775d0, kContainerQuery, sizeof(kContainerQuery)}, {0xa78370, kGatePrefix, sizeof(kGatePrefix)},
    {0xa784f0, kContainerSubmit, sizeof(kContainerSubmit)},
    {0xa767f7, kTrashPrepareBeforeReady, sizeof(kTrashPrepareBeforeReady)},
    {0xa78677, kTrashEmptyBranch, sizeof(kTrashEmptyBranch)},
    {0xa5a485, kEmptyBodySubmit, sizeof(kEmptyBodySubmit)},
    {0xa5a4cc, kEmptyBodyState5, sizeof(kEmptyBodyState5)},
    {0xa5bf00, kEmptyBodyQuery, sizeof(kEmptyBodyQuery)},
    {0xa69fd0, box_loot::kItemQuery, sizeof(box_loot::kItemQuery)},
    {0xa6a230, box_loot::kItemGate, sizeof(box_loot::kItemGate)},
    {0xa6a280, box_loot::kItemSubmit, sizeof(box_loot::kItemSubmit)},
    {0xa69e10, box_loot::kItemTaken, sizeof(box_loot::kItemTaken)},
    {0xa6d0f0, box_loot::kComplexQuery, sizeof(box_loot::kComplexQuery)},
    {0xa6d610, box_loot::kComplexGate, sizeof(box_loot::kComplexGate)},
    {0xa6d6f0, box_loot::kComplexSubmitPrefix, sizeof(box_loot::kComplexSubmitPrefix)},
    {0xbd0eb7, box_loot::kInventoryAddCall, sizeof(box_loot::kInventoryAddCall)},
    {0xa6a33a, box_loot::kItemAddCall, sizeof(box_loot::kItemAddCall)},
    {0x70ec00, box_loot::kSpawnerQuery, sizeof(box_loot::kSpawnerQuery)},
    {0x70eee0, box_loot::kSpawnerGate, sizeof(box_loot::kSpawnerGate)},
    {0x70ef80, box_loot::kSpawnerSubmit, sizeof(box_loot::kSpawnerSubmit)},
    {0x70cc30, box_loot::kSpawnerTaken, sizeof(box_loot::kSpawnerTaken)},
    {0x70f027, box_loot::kSpawnerAddCall, sizeof(box_loot::kSpawnerAddCall)},
    {0xa687b0, box_loot::kCollectableQuery, sizeof(box_loot::kCollectableQuery)},
    {0xa688b0, box_loot::kCollectableGate, sizeof(box_loot::kCollectableGate)},
    {0xa68930, box_loot::kCollectableSubmit, sizeof(box_loot::kCollectableSubmit)},
    {0xa689dd, box_loot::kCollectableAddCall, sizeof(box_loot::kCollectableAddCall)}
  };
  constexpr SlotSite slots[] = {
    {GameLayout::playerVtableRva, 0x270, addresses::game::player::kPositionRva},
    {0x1701b70, 0x60, 0xbd0e20}, {0x165ba58, 0x610, 0xa69e10},
    {0x1546cb0, 0x610, 0x70cc30}, {0x15485a8, 0x610, 0x70cc30},
    {0x165e268, 0x610, 0xa78e00}, {0x165e268, 0x638, 0xa7a830},
    {0x164b528, 0x610, 0xa78e00}
  };
  if (!bytesMatchAll(engine, engineSites) || !bytesMatchAll(base, gameSites) || !slotMatchAll(base, slots) ||
      !verifiedCrtFree(engine, addresses::engine::kCrtFreeImportRva, g_engineFree)) return false;
  for (const auto& cls : kClasses) if (!classSlots(base, cls)) return false;
  return true;
}

struct TargetIdentity {
  std::uintptr_t root = 0;
  const TargetClass* cls = nullptr;
  std::int32_t localId = 0;
  std::uint32_t lootId = 0;
  std::uintptr_t nativeOwner = 0;
  pickup_identity::Observer* observer = nullptr;
  pickup_identity::Snapshot zombie{};
  pickup_identity::Snapshot boxParent{};
};

std::size_t matchPrimaryClassIndex(std::uintptr_t base, std::uintptr_t root) noexcept {
  std::uintptr_t actual = 0;
  if (!readField(root, 0, actual) || actual < base) return std::size(kClasses);
  const auto rva = actual - base;
  for (std::size_t i = 0; i < std::size(kClasses); ++i) {
    if (rva == kClasses[i].primary) return i;
  }
  return std::size(kClasses);
}
bool matchesClassHeader(std::uintptr_t base, const std::array<std::uint8_t, 0x60>& hdr,
                        const TargetClass& cls) noexcept {
  return pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x18) == base + cls.control &&
         pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x28) == base + cls.igs &&
         pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x58) == base + cls.shared;
}
// Single 96-byte batch SEH read verifies primary (+0x00), control (+0x18), igs (+0x28), and shared (+0x58).
bool targetClass(std::uintptr_t base, std::uintptr_t root, const TargetClass& cls) noexcept {
  std::array<std::uint8_t, 0x60> hdr{};
  return root && pickup_reads::readBlock(root, hdr) &&
         pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x00) == base + cls.primary &&
         matchesClassHeader(base, hdr, cls);
}
std::size_t classifyTarget(std::uintptr_t base, std::uintptr_t root) noexcept {
  std::array<std::uint8_t, 0x60> hdr{};
  if (!root || !pickup_reads::readBlock(root, hdr)) return std::size(kClasses);
  const auto primary = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x00);
  if (primary < base) return std::size(kClasses);
  const auto rva = primary - base;
  for (std::size_t i = 0; i < std::size(kClasses); ++i) {
    if (rva == kClasses[i].primary)
      return matchesClassHeader(base, hdr, kClasses[i]) ? i : std::size(kClasses);
  }
  return std::size(kClasses);
}

constexpr std::uintptr_t kZombieLogicTables[] = {
  0x146d860, 0x1459878, 0x1469da8, 0x145ed18, 0x1464968,
  0x1443f78, 0x1461188, 0x1448430, 0x144a7d0, 0x1456500
};
constexpr std::uintptr_t kHumanLogicTableRva = 0x1457c38;
bool humanBindings(std::uintptr_t base) noexcept {
  using namespace pickup_identity;
  constexpr ByteSite sites[] = {
    {0x18e280,kHumanQuery,sizeof(kHumanQuery)}, {0x18e820,kHumanGate,sizeof(kHumanGate)},
    {0x18e7c0,kHumanSubmit,sizeof(kHumanSubmit)}, {0xec2200,kHumanSelect,sizeof(kHumanSelect)},
    {0xec2d40,kHumanListPrefix,sizeof(kHumanListPrefix)}, {0x5e41c0,kHumanDead,sizeof(kHumanDead)},
    {0x5e43b0,kHumanDeadAlternate,sizeof(kHumanDeadAlternate)}, {0x30be80,kZombieQuery,sizeof(kZombieQuery)},
    {0x30bf80,kZombieGate,sizeof(kZombieGate)}, {0x30c060,kZombieSubmit,sizeof(kZombieSubmit)},
    {0x2ba460,kZombieBaseSubmit,sizeof(kZombieBaseSubmit)}, {0xa5bd30,kBodyInnerQuery,sizeof(kBodyInnerQuery)},
    {0x2b9820,kHumanLogicQuery,sizeof(kHumanLogicQuery)}, {0x2ba020,kHumanLogicGate,sizeof(kHumanLogicGate)}
  };
  constexpr SlotSite slots[] = {
    {0x151d1c0,0x128,0x5e41c0}, {0x151d1c0,0x6d8,0x5e43b0},
    {0x145bce8,0x8d8,0x2d8aa0}, {0x145bce8,0x8e0,0x2d8ab0}, {0x145bce8,0x8e8,0x2d8ac0},
    {kHumanLogicTableRva,0x8d8,0x2b9820}, {kHumanLogicTableRva,0x8e0,0x2ba020},
    {kHumanLogicTableRva,0x8e8,0x2ba460}
  };
  if (!bytesMatchAll(base, sites) || !slotMatchAll(base, slots)) return false;
  for (const auto rva : kZombieLogicTables) {
    if (!slotMatch(base, rva, 0x8d8, 0x30be80) || !slotMatch(base, rva, 0x8e0, 0x30bf80) ||
        !slotMatch(base, rva, 0x8e8, 0x30c060)) return false;
  }
  return true;
}
bool isSupportedHumanLogicModule(std::uintptr_t base, std::uintptr_t table) noexcept {
  return table == base + kHumanLogicTableRva;
}
bool supportedZombieLootModule(std::uintptr_t base, std::uintptr_t module) noexcept {
  std::uintptr_t table = 0;
  if (!readField(module, 0, table) || table < base) return false;
  const auto rva = table - base;
  for (const auto known : kZombieLogicTables) {
    if (rva == known) return true;
  }
  return isSupportedHumanLogicModule(base, table);
}
bool isHumanDead(std::uintptr_t human) noexcept {
  using Predicate = bool(__fastcall*)(void*);
  return gameFunction<Predicate>(0x5e41c0)(reinterpret_cast<void*>(human)) ||
         gameFunction<Predicate>(0x5e43b0)(reinterpret_cast<void*>(human));
}
bool zombieBodyLink(std::uintptr_t base, std::uintptr_t human, std::uintptr_t body) noexcept {
  if (!human || !body || !targetClass(base, human, kClasses[3]) || !targetClass(base, body, kClasses[1])) return false;
  std::uintptr_t shared = 0, object = 0, module = 0, owner = 0;
  float cooldown = 0;
  if (!readPair(human, 0x1768, shared, object) || shared != body + 0x58 || object != body ||
      !readPair(body, 0x560, shared, object) || shared != human + 0x58 || object != human ||
      !readField(human, 0xd50, module) || !supportedZombieLootModule(base, module) ||
      !readField(module, 0x40, owner) || owner != human ||
      !readField(module, 0x4c, cooldown) || !std::isfinite(cooldown) || cooldown != 0 ||
      !readPair(human, 0x700, shared, object) || shared || object) return false;
  return isHumanDead(human);
}
bool entityLocalId(std::uintptr_t root, std::int32_t& id) noexcept {
  std::uintptr_t owner = 0;
  return readField(root, 0x48, owner) && owner && readField(owner, 0x50, id);
}
bool captureZombieBody(TargetIdentity& target, const Lease& lease, std::uintptr_t human, std::uintptr_t body) noexcept {
  pickup_identity::Snapshot identity;
  if (!zombieBodyLink(g_base.load(std::memory_order_acquire), human, body) ||
      !pickup_identity::capture(g_engine.load(), human, lease.level, identity)) return false;
  target.root = body; target.cls = &kClasses[1]; target.zombie = identity;
  return entityLocalId(body, target.localId);
}
bool sameZombieBody(const TargetIdentity& target, const Lease& lease) noexcept {
  if (!target.zombie.root) return true;
  pickup_identity::Snapshot current;
  return target.cls == &kClasses[1] && zombieBodyLink(g_base.load(), target.zombie.root, target.root) &&
         pickup_identity::capture(g_engine.load(), target.zombie.root, lease.level, current) &&
         pickup_identity::same(current, target.zombie);
}
std::uintptr_t interactionRoot(const TargetIdentity& target) noexcept {
  return target.zombie.root ? target.zombie.root : target.root;
}
const TargetClass& interactionClass(const TargetIdentity& target) noexcept {
  return target.zombie.root ? kClasses[3] : *target.cls;
}

void traceSelectedPickup(const char* reason, const TargetIdentity& target, const Lease& lease,
                         std::uint32_t nativeAction = 0xffffffffu, int gate = -1) noexcept {
  (void)reason; (void)target; (void)lease; (void)nativeAction; (void)gate;
}

bool ordinaryDeadHuman(std::uintptr_t base, std::uintptr_t root) noexcept {
  std::int32_t state = 0; std::uintptr_t module = 0, table = 0;
  if (!readField(root, 0x688, state) || state != 2 || !readField(root, 0xd50, module)) return false;
  if (module) {
    std::uintptr_t owner = 0; float cooldown = 0;
    std::uintptr_t query = 0, gate = 0, submit = 0;
    if (!readField(module, 0, table) || table < base + 0x1379200 || table >= base + 0x1e00000 ||
        !readField(table, 0x8d8, query) || !readField(table, 0x8e0, gate) || !readField(table, 0x8e8, submit)) return false;
    const bool baseLogic = query == base + 0x2d8aa0 && gate == base + 0x2d8ab0 && submit == base + 0x2d8ac0;
    const bool humanLogic = isSupportedHumanLogicModule(base, table);
    if ((!baseLogic && !humanLogic) || !readField(module, 0x40, owner) || owner != root ||
        !readField(module, 0x4c, cooldown) || !std::isfinite(cooldown) || cooldown != 0) return false;
  }
  return isHumanDead(root);
}
bool isCurrentEntity(const TargetIdentity& target, const Lease& lease, bool checkLease = true) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  if (!target.cls || (checkLease && !validateLease(lease)) || !targetClass(base, target.root, *target.cls)) return false;
  if (target.observer && !pickup_identity::attached(*target.observer, target.root)) return false;
  pickup_identity::Snapshot now;
  if (!pickup_identity::capture(g_engine.load(), target.root, lease.level, now) || now.id != target.localId) return false;
  return target.nativeOwner == 0 || target.nativeOwner == now.owner;
}
bool readPlayerPositionRaw(std::uintptr_t player, std::array<float, 3>& position) noexcept {
  const auto result = gameFunction<NativePosition>(addresses::game::player::kPositionRva)(
      reinterpret_cast<void*>(player), position.data());
  return result == position.data() && std::isfinite(position[0]) &&
         std::isfinite(position[1]) && std::isfinite(position[2]);
}
void sampleDistance(const TargetIdentity& target, const Lease& lease, const std::array<float, 3>& player,
                    const std::array<float, 3>& position, bool inside) noexcept {
  (void)target; (void)lease; (void)player; (void)position; (void)inside;
}
bool targetDistanceSq(std::uintptr_t root, const std::array<float, 3>& player,
                      std::array<float, 3>& targetPos, double& outSq, bool countSkip = true) noexcept {
  const auto fail = [countSkip]() noexcept {
    if (countSkip) g_coordinateSkips.fetch_add(1, std::memory_order_relaxed);
    return false;
  };
  std::uintptr_t owner = 0, transform = 0;
  if (!readField(root + 0x18, 8, owner) || !owner || !readField(owner, 0xe8, transform) || !transform) return fail();
  const auto engine = g_engine.load(std::memory_order_acquire);
  if (reinterpret_cast<NativePosition>(engine + addresses::engine::kPositionRva)(
          reinterpret_cast<void*>(root + 0x18), targetPos.data()) != targetPos.data() ||
      !std::isfinite(targetPos[0]) || !std::isfinite(targetPos[1]) || !std::isfinite(targetPos[2])) return fail();
  const double squared = distSq3(targetPos, player);
  if (!std::isfinite(squared)) return fail();
  outSq = squared;
  return true;
}
bool targetWithinRadius(const TargetIdentity& target, const Lease& lease,
                        const std::array<float, 3>* cachedPlayerPos = nullptr,
                        double maxRadiusSq = static_cast<double>(kRadius) * kRadius) noexcept {
  std::array<float, 3> player{}, position{};
  if (cachedPlayerPos) player = *cachedPlayerPos;
  else if (!readPlayerPositionRaw(lease.player, player)) {
    g_coordinateSkips.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  double squared = 0.0;
  if (!targetDistanceSq(target.root, player, position, squared)) return false;
  const bool inside = squared <= maxRadiusSq;
  if (maxRadiusSq == static_cast<double>(kRadius) * kRadius)
    sampleDistance(target, lease, player, position, inside);
  if (!inside) g_distanceSkips.fetch_add(1, std::memory_order_relaxed);
  return inside;
}

bool ordinaryContainerRewardSafe(std::uintptr_t root, std::int32_t expectedState = 1) noexcept {
  std::int32_t state = 0;
  std::uint32_t rewardId = 0, invalidId = 0;
  std::uintptr_t delegate = 0;
  return readField(root, 0x338, state) && state == expectedState &&
         readField(root, 0x4f0, rewardId) &&
         readField(g_base.load(std::memory_order_acquire), 0x1ba818c, invalidId) &&
         rewardId == invalidId && readField(root, 0x528, delegate) && delegate == 0;
}
#include "../pickup_box_state.inl"
bool ordinaryTargetState(const TargetIdentity& target, const Lease& lease,
                         const std::array<float, 3>* cachedPlayerPos = nullptr,
                         const pickup_identity::Snapshot* verifiedParent = nullptr,
                         bool skipEntityCheck = false, bool skipRadius = false) noexcept {
  if ((!skipEntityCheck && !isCurrentEntity(target, lease)) || !sameZombieBody(target, lease)) return false;
  if (!sameBoxItemParent(target, lease, verifiedParent) || !ordinaryItemSpawner(target) ||
      !ordinaryCollectableObject(target)) return false;
  if (target.cls == &kClasses[3] && !ordinaryDeadHuman(g_base.load(), target.root)) return false;
  if (target.cls == &kClasses[2] || target.cls == &kClasses[1]) {
    if (target.cls == &kClasses[2]) {
      std::uint8_t activeObject = 0;
      std::int32_t source = 0;
      if (!readField(target.root, 0x50, activeObject) || !activeObject ||
          !readField(target.root, 0x240, source) || source != 0) return false;
    }
    if (!ordinaryContainerRewardSafe(target.root)) return false;
  }
  return skipRadius || targetWithinRadius(target, lease, cachedPlayerPos);
}
bool nativeTargetFilters(const TargetIdentity& target, const Lease& lease,
                         const std::array<float, 3>* cachedPlayerPos = nullptr,
                         const pickup_identity::Snapshot* verifiedParent = nullptr,
                         bool skipEntityCheck = false, bool skipRadius = false) noexcept {
  if (!ordinaryTargetState(target, lease, cachedPlayerPos, verifiedParent, skipEntityCheck, skipRadius)) return false;
  if (!skipEntityCheck && (!boxNotOccupied(target.root, lease) ||
      (target.zombie.root && !boxNotOccupied(target.zombie.root, lease)))) return false;
  return true;
}
