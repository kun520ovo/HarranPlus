#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../../src/runtime/game_bindings.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#ifdef NDEBUG
#error This test requires active assertions
#endif
using namespace dying_light::runtime;
struct MemoryBlock {
  unsigned char* bytes;
  std::size_t count;
  explicit MemoryBlock(std::size_t size) : bytes(static_cast<unsigned char*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))), count(size) { assert(bytes); }
  ~MemoryBlock() { VirtualFree(bytes, 0, MEM_RELEASE); }
  std::uintptr_t address() const { return reinterpret_cast<std::uintptr_t>(bytes); }
  template<class T> void put(std::size_t offset, const T& value) { assert(offset + sizeof(T) <= count); std::memcpy(bytes + offset, &value, sizeof(value)); }
};
int main() {
  MemoryBlock image(0x1e20000), root(0x600), context(0x100), handle(0x80), player(0x3000);
  MemoryBlock skills(0x100), table(8), entries(896 * 8), entry(0x20), inventory(0x100), wallet(0x80), rows(16 * 2), item(16), rope(0x100);
  const auto base = image.address();
  std::size_t guardCount = 0;
  const auto guards = nativeInstructionGuards(guardCount);
  assert(guards && guardCount >= 10);
  for (std::size_t i = 0; i < guardCount; ++i) {
    assert(guards[i].rva + guards[i].length <= image.count);
    std::memcpy(image.bytes + guards[i].rva, guards[i].bytes, guards[i].length);
    assert(matchesNativeGuard(base, guards[i].site));
  }
  image.put(GameLayout::localRootRva, root.address());
  root.put(0x540, context.address()); context.put(0xb8, handle.address());
  handle.put(0x50, std::uintptr_t{1}); handle.put(0x58, player.address());
  player.put(0, base + GameLayout::playerVtableRva);
  player.put(0xe58, skills.address()); skills.put(0xd0, table.address()); table.put(0, entries.address());
  entries.put(324 * 8, entry.address()); entry.put(8, 1.0f);
  player.put(0x938, inventory.address()); inventory.put(0x48, wallet.address());
  inventory.put(0, base + GameLayout::inventoryVtableRva);
  wallet.put(0, base + GameLayout::walletVtableRva);
  wallet.put(0x40, rows.address()); wallet.put(0x48, std::uint32_t{2});
  struct Row { std::uint32_t key; std::int32_t count; std::uintptr_t item; };
  static_assert(sizeof(Row) == 16);
  item.put(0, std::uintptr_t{1234});
  rows.put(0, Row{11, 3, item.address()}); rows.put(16, Row{22, 9, item.address()});
  rope.put(0, base + GameLayout::ropeVtableRva); rope.put(8, player.address());
  assert(freshLocalPlayer(base) == player.address());
  assert(freshSkillTable(base, player.address()) == table.address());
  // The selected-state API follows native branches; freshSkillTable stays local-only.
  MemoryBlock globalSkills(0x100), globalTable(8), globalEntries(896*8);
  skills.put(0,base+0x1720000);globalSkills.put(0,base+0x1720000);
  globalSkills.put(0xd0,globalTable.address());globalTable.put(0,globalEntries.address());
  image.put(0x1c122c8,globalSkills.address());image.put(GameLayout::playerVtableRva+0x9c8,base+0x84840);
  const unsigned char falseLeaf[]={0x32,0xc0,0xc3},trueLeaf[]={0xb0,0x01,0xc3};
  std::memcpy(image.bytes+0x84840,falseLeaf,3);
  assert(freshSelectedSkillTable(base,player.address())==table.address()); // flag zero
  player.put(0x50,std::uint8_t{1});player.put(0xe58,std::uintptr_t{0});
  assert(!freshSkillTable(base,player.address()));
  assert(freshSelectedSkillTable(base,player.address())==globalTable.address());
  std::memcpy(image.bytes+0x84840,trueLeaf,3);assert(!freshSelectedSkillTable(base,player.address()));
  player.put(0xe58,skills.address());assert(freshSelectedSkillTable(base,player.address())==table.address());
  image.bytes[0x84840]=0x90;assert(!freshSelectedSkillTable(base,player.address()));
  player.put(0x50,std::uint8_t{0});image.put(0x1c122c8,std::uintptr_t{0});
  assert(freshSelectedSkillTable(base,player.address())==table.address());
  assert(!freshSelectedSkillTable(base,player.address()+8));
  assert(isReadableSkillValue(table.address(), 324));
  assert(!isReadableSkillValue(table.address(), -1));
  assert(!isReadableSkillValue(table.address(), 896));
  assert(!isReadableSkillValue(table.address(), 714));
  entry.put(8, std::numeric_limits<float>::quiet_NaN()); assert(!isReadableSkillValue(table.address(), 324)); entry.put(8, 1.0f);
  assert(freshAmmoWallet(base, player.address()) == wallet.address());
  MemoryBlock mainWallet(0x80), mainRows(16), mainItem(0x60);
  mainWallet.put(0, base + GameLayout::mainVtableRva);
  mainWallet.put(0x40, mainRows.address()); mainWallet.put(0x48, std::uint32_t{1});
  mainRows.put(0, mainItem.address()); mainItem.put(0x40, std::int32_t{3});
  inventory.put(0x60, mainWallet.address());
  assert(freshInventoryAggregate(base, player.address()) == inventory.address());
  assert(freshMainWallet(base, player.address()) == mainWallet.address());
  assert(isFreshMainRecord(base, mainWallet.address(), mainItem.address()));
  assert(freshAmmoWallet(base, player.address()) == wallet.address());
  inventory.put(0x60, wallet.address());
  assert(!freshMainWallet(base, player.address()));
  inventory.put(0x60, mainWallet.address());
  player.put(0x938, mainWallet.address());
  assert(!freshInventoryAggregate(base, player.address()) && !freshMainWallet(base, player.address()));
  player.put(0x938, inventory.address());
  inventory.put(0, base + GameLayout::mainVtableRva);
  assert(!freshAmmoWallet(base, player.address()) && !freshMainWallet(base, player.address()));
  inventory.put(0, base + GameLayout::inventoryVtableRva);
  std::uint32_t key = 22;
  auto stock = freshAmmoStock(base, wallet.address(), &key);
  assert(stock && stock->key == key && stock->count == 9 && stock->rowAddress == rows.address() + 16);
  key = 99; assert(!freshAmmoStock(base, wallet.address(), &key));
  key = 22; rows.put(16, Row{22, 0, item.address()}); assert(!freshAmmoStock(base, wallet.address(), &key));
  rows.put(16, Row{22, 9, item.address()}); wallet.put(0x48, std::uint32_t{4097}); assert(!freshAmmoWallet(base, player.address()));
  wallet.put(0x48, std::uint32_t{2});
  assert(isFreshLocalRope(base, rope.address()));
  rope.put(8, std::uintptr_t{1}); assert(!isFreshLocalRope(base, rope.address())); rope.put(8, player.address());
  handle.put(0x50, std::uintptr_t{0}); assert(!freshLocalPlayer(base)); assert(!freshAmmoWallet(base, player.address())); assert(!isFreshLocalRope(base, rope.address()));
  handle.put(0x50, std::uintptr_t{1}); player.put(0, std::uintptr_t{1234}); assert(!freshLocalPlayer(base));
  player.put(0, base + GameLayout::playerVtableRva);
  image.bytes[guards[0].rva] ^= 1; assert(!matchesNativeGuard(base, guards[0].site)); image.bytes[guards[0].rva] ^= 1;
  unsigned value = 0;
  assert(!readSelfMemory(nullptr, 0, &value, sizeof(value)));
  assert(!readSelfMemory(nullptr, 1, &value, sizeof(value)));
  assert(!writeSelfMemory(0, &value, sizeof(value)));
  std::uintptr_t result = 0;
  assert(!checkedAddress(std::numeric_limits<std::uintptr_t>::max(), 1, result));
  std::puts("Fresh local-player, skill, wallet, rope and failure guards passed on synthetic memory.");
}
