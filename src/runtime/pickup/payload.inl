// Item descriptor O(1) classification, batch payload reader, and principled safety policy.
enum class DescriptorKind : std::uint8_t {
  Standard = 0,     // stack at +0x164, challenge = false
  Weapon,           // stack at +0x164, challenge bit at +0x2ee & 8
  Bullet,           // stack at +0x84, challenge = false
  SingleStack,      // stack = 1, challenge = false (ItemDesc, Collectable, CraftPlan)
  Denied            // Docket / CompanionAppVoucher (never auto-picked)
};

struct DescriptorSpec {
  std::uintptr_t table, col, typeDescriptor;
  DescriptorKind kind;
};
constexpr DescriptorSpec kDescriptors[] = {
  {0x1551ae0,0x19a6ed0,0x1bc4db0,DescriptorKind::Standard},    // ItemDescCraftPart
  {0x1562890,0x19a7960,0x1bc4dd8,DescriptorKind::Weapon},      // ItemDescWeapon
  {0x1544910,0x19a54c0,0x1bd8218,DescriptorKind::Denied},      // ItemDescDocket
  {0x1545738,0x19a5498,0x1bd8240,DescriptorKind::Denied},      // ItemDescCampanionAppVoucher
  {0x154b570,0x19a6948,0x1bd8278,DescriptorKind::SingleStack}, // ItemDesc
  {0x1557e68,0x19a7260,0x1bd8298,DescriptorKind::Standard},    // ItemDescInventory
  {0x154c3b0,0x19a69e0,0x1bd8758,DescriptorKind::Standard},    // ItemDescAmmo
  {0x154d1e8,0x19a6af0,0x1bd8780,DescriptorKind::Standard},    // ItemDescBattery
  {0x155aa90,0x19a73f8,0x1bd87a8,DescriptorKind::Standard},    // ItemDescPowerup
  {0x154e0b8,0x19a6b68,0x1bd87d0,DescriptorKind::Bullet},      // ItemDescBullet
  {0x154eee8,0x19a6ba8,0x1bd87f8,DescriptorKind::Standard},    // ItemDescBundle
  {0x154fe18,0x19a6ce0,0x1bd8820,DescriptorKind::Standard},    // ItemDescCarUpgrade
  {0x1550c80,0x19a6d58,0x1bd8850,DescriptorKind::SingleStack}, // ItemDescCollectable
  {0x1552918,0x19a6e90,0x1bd8880,DescriptorKind::Standard},    // ItemDescWeaponModification
  {0x15538d0,0x19a6f90,0x1bd88b8,DescriptorKind::SingleStack}, // ItemDescCraftPlan
  {0x1554f30,0x19a7100,0x1bd88e0,DescriptorKind::Weapon},      // ItemDescFirearm
  {0x1555fe0,0x19a7180,0x1bd8908,DescriptorKind::Standard},    // ItemDescFlashlight
  {0x1556e18,0x19a71f8,0x1bd8938,DescriptorKind::Standard},    // ItemDescInfectionSuppressant
  {0x1558cb0,0x19a72c0,0x1bd8970,DescriptorKind::Standard},    // ItemDescMedkit
  {0x1559be0,0x19a73d0,0x1bd8998,DescriptorKind::Weapon},      // ItemDescMelee
  {0x155b978,0x19a7498,0x1bd89c0,DescriptorKind::Weapon},      // ItemDescShield
  {0x155c7e0,0x19a7578,0x1bd89e8,DescriptorKind::Standard},    // ItemDescStaminaBooster
  {0x155d910,0x19a75a0,0x1bd8a18,DescriptorKind::Weapon},      // ItemDescThrowable
  {0x155e7e0,0x19a7670,0x1bd8a40,DescriptorKind::Weapon},      // ItemDescThrowableFlare
  {0x155f9c0,0x19a7800,0x1bd8a70,DescriptorKind::Weapon},      // ItemDescThrowableLiquid
  {0x1560838,0x19a7828,0x1bd8aa0,DescriptorKind::Standard},    // ItemDescUseTrigger
  {0x1561680,0x19a7938,0x1bd8ad0,DescriptorKind::Standard},    // ItemDescUtility
};

constexpr std::uint8_t kDescriptorCode0[] = {0x48,0x8d,0x41,0x18,0xc3};
constexpr std::uint8_t kDescriptorCode1[] = {0x48,0x8d,0x41,0x58,0xc3};
constexpr std::uint8_t kDescriptorCode2[] = {0x0f,0xbe,0x41,0x78,0xc3};
constexpr std::uint8_t kDescriptorCode3[] = {0x8b,0x41,0x78,0xc1,0xe0,0x0c,0xc1,0xf8,0x14,0xc3};
constexpr std::uint8_t kDescriptorCode4[] = {0x8b,0x81,0x64,0x01,0x00,0x00,0xc3};
constexpr std::uint8_t kDescriptorCode5[] = {0x8b,0x81,0x78,0x01,0x00,0x00,0xc1,0xe0,0x0d,0xc1,0xf8,0x1d,0xc3};
constexpr std::uint8_t kDescriptorCode6[] = {0x33,0xc0,0xc3};
constexpr std::uint8_t kDescriptorCode7[] = {0x32,0xc0,0xc3};
constexpr std::uint8_t kDescriptorCode8[] = {0x0f,0xb6,0x81,0xc2,0x02,0x00,0x00,0xc3};
constexpr std::uint8_t kDescriptorCode9[] = {0x0f,0xb6,0x81,0xee,0x02,0x00,0x00,0xc0,0xe8,0x03,0x24,0x01,0xc3};
constexpr std::uint8_t kDescriptorCode10[] = {0xb8,0x01,0x00,0x00,0x00,0xc3};
constexpr std::uint8_t kDescriptorCode11[] = {0x8b,0x81,0x84,0x00,0x00,0x00,0xc3};
constexpr std::uint8_t kDescriptorCode12[] = {0xb0,0x01,0xc3};
constexpr std::uint8_t kDescriptorCodeCollectable[] = {
  0x48,0x83,0xec,0x28,0x48,0x8b,0x01,0xff,0x90,0xb8,0x01,0x00,0x00,0x83,0xf8,0x06,
  0x0f,0x94,0xc0,0x48,0x83,0xc4,0x28,0xc3
};
constexpr ByteSite kDescriptorGuards[] = {
  {0xfa120, kDescriptorCode0, sizeof(kDescriptorCode0)},
  {0x70c230, kDescriptorCode1, sizeof(kDescriptorCode1)},
  {0x70c1f0, kDescriptorCode2, sizeof(kDescriptorCode2)},
  {0x70c220, kDescriptorCode3, sizeof(kDescriptorCode3)},
  {0x70bf00, kDescriptorCode4, sizeof(kDescriptorCode4)},
  {0x70bee0, kDescriptorCode5, sizeof(kDescriptorCode5)},
  {0x84830, kDescriptorCode6, sizeof(kDescriptorCode6)},
  {0x84840, kDescriptorCode7, sizeof(kDescriptorCode7)},
  {0x733610, kDescriptorCode8, sizeof(kDescriptorCode8)},
  {0x7335a0, kDescriptorCode9, sizeof(kDescriptorCode9)},
  {0x84a10, kDescriptorCode10, sizeof(kDescriptorCode10)},
  {0x725ef0, kDescriptorCode11, sizeof(kDescriptorCode11)},
  {0x84870, kDescriptorCode12, sizeof(kDescriptorCode12)},
  {0x70c200, kDescriptorCodeCollectable, sizeof(kDescriptorCodeCollectable)},
};
constexpr std::uint8_t kProxyId[] = {
  0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x74,0x0a,0x48,0x8b,0x01,0x48,0xff,0xa0,0xb0,0x01,0x00,0x00
};
constexpr std::uint8_t kOwnerOther[] = {
  0x48,0x83,0xb9,0xc8,0x01,0x00,0x00,0x00,0x74,0x16,0x48,0x83,0xb9,0xd0,0x01,0x00,
  0x00,0x00,0x74,0x0c,0x48,0x39,0x91,0xd0,0x01,0x00,0x00,0x74,0x03,0xb0,0x01,0xc3
};
constexpr std::uint8_t kNativeNameContext[] = {0x00,0x00,0x80,0xbf};
bool proxyThunkMatch(std::uintptr_t base, std::uintptr_t rva, std::uint32_t slot) noexcept {
  const std::uint8_t bytes[14] = {
    0x48,0x8b,0x49,0x08,0x48,0x8b,0x01,0x48,0xff,0xa0,
    static_cast<std::uint8_t>(slot), static_cast<std::uint8_t>(slot >> 8),
    static_cast<std::uint8_t>(slot >> 16), static_cast<std::uint8_t>(slot >> 24)
  };
  return bytesMatch(base, rva, bytes) && slotMatch(base, 0x1563750, slot, rva);
}

bool descriptorSlots(std::uintptr_t base, const DescriptorSpec& spec) noexcept {
  const std::uintptr_t stackFn = spec.kind == DescriptorKind::Bullet ? 0x725ef0
                               : spec.kind == DescriptorKind::SingleStack ? 0x84a10 : 0x70bf00;
  const std::uintptr_t protoFn = (spec.kind == DescriptorKind::Bullet || spec.kind == DescriptorKind::SingleStack)
                               ? 0x84830 : 0x70bee0;
  const std::uintptr_t variantFn = spec.kind == DescriptorKind::Weapon ? 0x733610 : 0x84830;
  const std::uintptr_t challengeFn = spec.kind == DescriptorKind::Weapon ? 0x7335a0 : 0x84840;
  const std::uintptr_t slots[] = {0x198,0x1b0,0x1b8,0x1c0,0x578,0x588,0xac8,0xc58};
  const std::uintptr_t functions[] = {0xfa120,0x70c230,0x70c1f0,0x70c220,stackFn,protoFn,variantFn,challengeFn};
  for (std::size_t i = 0; i < std::size(slots); ++i)
    if (!slotMatch(base, spec.table, slots[i], functions[i])) return false;
  std::uintptr_t col = 0;
  std::uint32_t signature = 0, offset = 1, type = 0;
  return readField(base + spec.table - 8, 0, col) && col == base + spec.col &&
         readField(col, 0, signature) && signature == 1 && readField(col, 4, offset) && offset == 0 &&
         readField(col, 0xc, type) && type == spec.typeDescriptor;
}
bool payloadGuards(std::uintptr_t base) noexcept {
  if (!bytesMatchAll(base, kDescriptorGuards)) return false;
  for (const auto& spec : kDescriptors) if (!descriptorSlots(base, spec)) return false;
  for (const auto& cls : kClasses) {
    if (!slotMatch(base, cls.primary, 0x518, 0xef4f00) ||
        !slotMatch(base, cls.igs, 0x690, 0x84840)) return false;
  }
  constexpr struct { std::uintptr_t rva; std::uint32_t slot; } kProxies[] = {
    {0x74ab60,0x1c0}, {0x74ab70,0x1b8}, {0x74a150,0x578},
    {0x749290,0xc58}, {0x74ab90,0x270}, {0x74aaa0,0x148}
  };
  for (const auto& p : kProxies) if (!proxyThunkMatch(base, p.rva, p.slot)) return false;
  constexpr SlotSite slots[] = {
    {0x1563750,0xb58,0x144470}, {0x1563750,0x1b0,0x74aa10}, {0x1702250,0x690,0x84870},
    {0x1701b70,0x60,0xbd0e20}, {0x1728668,0x30,0xcd5f50},
    {0x1728500,0x30,0xcd5910}, {0x1728458,0x30,0xcd3ed0},
    {0x1728d00,0x30,0xcd31b0}, {0x1728c40,0x30,0xcd31b0}, {0x1728e68,0x30,0xcd31b0},
    {0x1550c80,0x138,0x70c200}, {0x15538d0,0x138,0x70c200}, {0x154fe18,0x138,0x70c200}
  };
  return bytesMatch(base, 0xef4f00, kOwnerOther) && bytesMatch(base, 0x74aa10, kProxyId) &&
         bytesMatch(base, 0x1927b24, kNativeNameContext) &&
         slotMatchAll(base, slots);
}

struct DescriptorInfo {
  std::uintptr_t address = 0;
  const DescriptorSpec* spec = nullptr;
  std::uint32_t id = 0;
  std::int32_t type = 0, category = 0, maximum = 0;
  bool challenge = false;
};
const DescriptorSpec* descriptorSpec(std::uintptr_t address) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::uintptr_t table = 0;
  if (!readField(address, 0, table) || table < base) return nullptr;
  const auto rva = table - base;
  for (const auto& spec : kDescriptors)
    if (rva == spec.table) return &spec;
  return nullptr;
}
std::int32_t signedBits(std::uint32_t value, std::uint32_t bits) noexcept {
  const auto mask = (std::uint32_t{1} << bits) - 1;
  value &= mask;
  return (value & (std::uint32_t{1} << (bits - 1))) != 0 ?
         static_cast<std::int32_t>(value) - static_cast<std::int32_t>(mask + 1) : static_cast<std::int32_t>(value);
}
bool descriptorInfo(std::uintptr_t address, DescriptorInfo& result) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::array<std::uint8_t, 0x88> head{};
  if (!address || !pickup_reads::readBlock(address, head)) return false;
  const auto table = pickup_reads::fieldAt<std::uintptr_t>(head, 0);
  if (table < base) return false;
  const auto rva = table - base;
  const DescriptorSpec* spec = nullptr;
  for (const auto& candidate : kDescriptors) {
    if (rva == candidate.table) { spec = &candidate; break; }
  }
  if (!spec || spec->kind == DescriptorKind::Denied) return false;
  result.address = address;
  result.spec = spec;
  result.id = pickup_reads::fieldAt<std::uint32_t>(head, 0x58);
  const auto packed = pickup_reads::fieldAt<std::uint32_t>(head, 0x78);
  result.category = signedBits(packed, 8);
  result.type = signedBits(packed >> 8, 12);
  if (spec->kind == DescriptorKind::Bullet) {
    result.maximum = pickup_reads::fieldAt<std::int32_t>(head, 0x84);
    result.challenge = false;
  } else if (spec->kind == DescriptorKind::SingleStack) {
    result.maximum = 1;
    result.challenge = false;
  } else {
    if (!readField(address, 0x164, result.maximum)) return false;
    if (spec->kind == DescriptorKind::Weapon) {
      std::uint8_t flags = 0;
      if (!readField(address, 0x2ee, flags)) return false;
      result.challenge = (flags & 8) != 0;
    } else {
      result.challenge = false;
    }
  }
  return result.maximum >= 1 && result.type > 0 && result.type <= 143;
}

struct NativeString {
  std::array<char, 257> bytes{};
  std::uint32_t count = 0;
};
bool nativeString(std::uintptr_t string, NativeString& value) noexcept {
  std::array<std::uint8_t, 16> hdr{};
  if (!pickup_reads::readBlock(string, hdr)) return false;
  const auto data = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0);
  const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 8);
  const auto capacity = pickup_reads::fieldAt<std::uint32_t>(hdr, 0xc);
  if (count > 256 || count > capacity || (count != 0 && data == 0)) return false;
  value = NativeString{};
  if (count != 0 && !readSelfMemory(nullptr, data, value.bytes.data(), count)) return false;
  value.count = count;
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto byte = static_cast<unsigned char>(value.bytes[i]);
    if (byte > 127) return false;
    if (byte == 0) { value.count = i; break; }
    if (byte >= 'A' && byte <= 'Z') value.bytes[i] = static_cast<char>(byte + ('a' - 'A'));
  }
  return true;
}

// Registry lookup is only used by CollectableObject (which stores a bare item ID at +0x330).
bool registryReady() noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::int32_t guard = 0;
  float context = 0.0f;
  return readField(base, 0x1d0b2e8, guard) && guard != 0 && guard != -1 &&
         readField(base, 0x1927b24, context) && context == -1.0f;
}
bool seenNode(const std::array<std::uintptr_t, 256>& seen, std::size_t count,
              std::uintptr_t node) noexcept {
  for (std::size_t i = 0; i < count; ++i) if (seen[i] == node) return true;
  return false;
}
bool canonicalPool(std::uint32_t id, std::uintptr_t& data, std::uint32_t& count) noexcept {
  const auto manager = g_base.load(std::memory_order_acquire) + 0x1d0b2f0;
  std::uintptr_t node = 0, candidate = 0;
  if (!registryReady() || !readField(manager, 0x68, node)) return false;
  const auto wanted = (static_cast<std::int32_t>(id) >> 16) - 2;
  std::array<std::uintptr_t, 256> seen{};
  std::size_t visited = 0;
  while (node != 0) {
    if (visited == seen.size() || node < 0x20 || seenNode(seen, visited, node)) return false;
    seen[visited++] = node;
    std::int32_t value = 0;
    if (!readField(node - 0x20, 0, value)) return false;
    const auto nextOffset = value < wanted ? 0x10u : 0u;
    if (value >= wanted) candidate = node;
    if (!readField(node, nextOffset, node)) return false;
  }
  std::int32_t value = 0;
  if (candidate == 0 || !readField(candidate - 0x20, 0, value) || value != wanted ||
      !readField(candidate - 0x18, 0, data) || data == 0 ||
      !readField(candidate - 0x10, 0, count) || count > 65536 || (id & 0xffff) >= count) return false;
  return true;
}
bool canonicalById(std::uint32_t id, std::uintptr_t& address) noexcept {
  std::uintptr_t data = 0;
  std::uint32_t count = 0;
  return canonicalPool(id, data, count) &&
         readField(data, static_cast<std::uintptr_t>(id & 0xffff) * 8, address) &&
         address != 0 && descriptorSpec(address) != nullptr;
}
bool descriptorName(std::uintptr_t address, NativeString& name) noexcept {
  return descriptorSpec(address) != nullptr && nativeString(address + 0x18, name);
}

struct PayloadView {
  std::uintptr_t address = 0, proxy = 0;
  DescriptorInfo descriptor;
  std::int32_t count = 0;
};
bool allowZeroPayloadCount(const DescriptorInfo& info) noexcept {
  // Non-stackable firearms store loaded magazine rounds in SItem.count; 0 is a valid empty firearm.
  return info.spec != nullptr && info.spec->table == 0x1554f30 && info.maximum == 1;
}
bool borrowedPayload(std::uintptr_t address, PayloadView& result) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::array<std::uint8_t, 0x28> slice{};
  if (!address || !pickup_reads::readBlock(address, slice)) return false;
  const auto count = pickup_reads::fieldAt<std::int32_t>(slice, 0x00);
  const auto proxyVptr = pickup_reads::fieldAt<std::uintptr_t>(slice, 0x18);
  const auto canonical = pickup_reads::fieldAt<std::uintptr_t>(slice, 0x20);
  if (proxyVptr != base + 0x1563750 || count < 0 || !canonical ||
      !descriptorInfo(canonical, result.descriptor) ||
      (count == 0 && !allowZeroPayloadCount(result.descriptor))) return false;
  result.address = address;
  result.proxy = address + 0x18;
  result.count = count;
  return true;
}

bool ordinaryCollectable(const DescriptorInfo& info) noexcept {
  if (info.spec == nullptr || info.category != 6) return false;
  if (info.spec->table == 0x15538d0) return info.type == 56;
  if (info.spec->table == 0x154fe18) return info.type == 134;
  if (info.spec->table != 0x1550c80) return false;
  switch (info.type) {
    case 50: case 51: case 52: case 53: case 54: case 57:
    case 130: case 131: case 137: case 138: case 139: case 140: case 142: return true;
    default: return false;
  }
}
bool ordinaryValuable(const DescriptorInfo& info) noexcept {
  if (info.spec == nullptr || info.spec->table != 0x1557e68 || info.type != 9 || info.category != 20) return false;
  struct Identity { std::uint32_t id; const char* name; };
  constexpr Identity supported[] = {
    {997,"misc_cigarettes"}, {998,"misc_coffee"}, {999,"misc_cosmetics"},
    {1002,"misc_jewels"}, {1003,"misc_pouch"},
    {2425,"zzzz3_misc_premium_cigarettes"}, {2426,"zzzz3_misc_premium_cosmetics"},
    {2427,"zzzz3_misc_premium_jewels"}, {2428,"zzzz3_misc_premium_pouch"}
  };
  for (const auto& identity : supported) if (identity.id == info.id) {
    NativeString name;
    return descriptorName(info.address, name) && name.count == std::strlen(identity.name) &&
           std::memcmp(name.bytes.data(), identity.name, name.count) == 0;
  }
  return false;
}

constexpr std::int32_t kBulletType = 119;
constexpr std::uintptr_t kBulletDescTable = addresses::game::pickup::kBulletDescVptrRva;
// Any ordinary non-challenge ItemDescBullet (category 4, type 119) on a single-unit DroppedItem
// is a recoverable arrow/bolt (including elemental/special arrows & bolts, not just 3 stock IDs).
bool ordinaryRecoveryProjectile(const DescriptorInfo& info) noexcept {
  return info.spec != nullptr && info.spec->table == kBulletDescTable &&
         info.category == 4 && info.type == kBulletType && !info.challenge;
}
bool payloadPolicy(const DescriptorInfo& info, bool recoveredProjectile = false) noexcept {
  if (info.type == kBulletType) return recoveredProjectile && ordinaryRecoveryProjectile(info);
  if (info.spec == nullptr || info.spec->kind == DescriptorKind::Denied || info.challenge ||
      (info.type == 9 && !ordinaryValuable(info)) || info.type == 111 ||
      info.type == 132 || info.type == 133 || info.type == 143) return false;
  if (info.type == 141) return info.category == 5 &&
      (info.spec->table == 0x1557e68 || info.spec->table == 0x154b570);
  if (info.category == 6) return ordinaryCollectable(info);
  if ((info.type >= 48 && info.type <= 58) || (info.type >= 130 && info.type <= 140 && info.type != 134)) return false;
  if (info.category == 17) return info.spec->table == 0x154eee8;
  if (info.spec->table == 0x154b570) return info.type == 1 || (info.type == 113 && info.category == 11);
  if (info.spec->table == 0x154fe18) return info.type == 134;
  return info.spec->table != 0x15538d0 && info.spec->table != 0x1550c80;
}

struct TargetPayload {
  PayloadView root;
  bool bareCollectable = false;
  bool recoveredProjectile = false;
  std::uintptr_t humanRoot = 0, humanArray = 0;
  std::uint32_t humanCount = 0;
};
bool readTargetPayload(const TargetIdentity& target, TargetPayload& payload) noexcept {
  payload = TargetPayload{};
  if (target.cls == &kClasses[kCollectableObjectIndex]) {
    std::int32_t rawId = -1;
    std::uintptr_t canonical = 0;
    DescriptorInfo info;
    if (!readField(target.root, 0x330, rawId) || rawId < 0 ||
        !canonicalById(static_cast<std::uint32_t>(rawId), canonical) ||
        !descriptorInfo(canonical, info) || !ordinaryCollectable(info) || !payloadPolicy(info)) return false;
    payload.root.address = target.root + 0x330;
    payload.root.proxy = 0;
    payload.root.descriptor = info;
    payload.root.count = 1;
    payload.bareCollectable = true;
    return true;
  }
  if (target.cls != &kClasses[3]) {
    if (!borrowedPayload(target.root + target.cls->payload, payload.root)) return false;
    payload.recoveredProjectile = target.cls == &kClasses[0] && payload.root.count == 1 &&
                                  payload.root.descriptor.type == kBulletType;
    return payloadPolicy(payload.root.descriptor, payload.recoveredProjectile);
  }
  std::uintptr_t shared = 0, delegate = 0, array = 0;
  std::uint32_t count = 0;
  if (!readField(target.root, 0x700, shared) || !readField(target.root, 0x708, delegate) || shared || delegate ||
      !readField(target.root, 0x670, array) || !array || !readField(target.root, 0x678, count) || !count || count > 128)
    return false;
  using Select = void* (__fastcall*)(void*);
  const auto selected = reinterpret_cast<std::uintptr_t>(
      gameFunction<Select>(0xec2200)(reinterpret_cast<void*>(target.root)));
  if (selected < array || (selected - array) % 0xd8 || (selected - array) / 0xd8 >= count ||
      !borrowedPayload(selected, payload.root) || !payloadPolicy(payload.root.descriptor)) return false;
  payload.humanRoot = target.root;
  payload.humanArray = array;
  payload.humanCount = count;
  return true;
}
bool sameTargetPayload(const TargetPayload& payload) noexcept {
  if (payload.bareCollectable) {
    std::int32_t rawId = -1;
    return payload.root.count == 1 && readField(payload.root.address, 0, rawId) && rawId >= 0 &&
           static_cast<std::uint32_t>(rawId) == payload.root.descriptor.id;
  }
  if (payload.humanRoot) {
    std::uintptr_t array = 0;
    std::uint32_t count = 0;
    if (!readField(payload.humanRoot, 0x670, array) || array != payload.humanArray ||
        !readField(payload.humanRoot, 0x678, count) || count != payload.humanCount) return false;
  }
  PayloadView current;
  return borrowedPayload(payload.root.address, current) && current.count == payload.root.count &&
         current.descriptor.address == payload.root.descriptor.address &&
         current.descriptor.id == payload.root.descriptor.id &&
         current.descriptor.type == payload.root.descriptor.type &&
         current.descriptor.maximum == payload.root.descriptor.maximum && !current.descriptor.challenge;
}
