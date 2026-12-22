#pragma once
#include "game_bindings.hpp"
#include "pickup_reads.hpp"
#include <array>
#include <cstdint>
namespace dying_light::runtime::pickup_identity {
inline constexpr unsigned char kObserverBindBytes[] = {
  0x48,0x89,0x5c,0x24,0x08,0x4c,0x8b,0x09,0x33,0xdb,0x4d,0x8b,0xd8,0x4d,0x85,0xc9,
  0x74,0x37,0x4c,0x8b,0x51,0x10,0x48,0x8b,0x41,0x18,0x4d,0x85,0xd2,0x74,0x06,0x49,
  0x89,0x42,0x18,0xeb,0x04,0x49,0x89,0x41,0x08,0x4c,0x8b,0x41,0x18,0x4d,0x85,0xc0,
  0x74,0x08,0x48,0x8b,0x41,0x10,0x49,0x89,0x40,0x10,0x48,0x89,0x59,0x10,0x48,0x89,
  0x59,0x18,0x48,0x89,0x19,0x48,0x89,0x59,0x08,0x48,0x85,0xd2,0x74,0x24,0x48,0x8b,
  0x42,0x08,0x48,0x85,0xc0,0x74,0x04,0x48,0x89,0x48,0x10,0x48,0x89,0x59,0x10,0x48,
  0x8b,0x42,0x08,0x48,0x89,0x41,0x18,0x48,0x89,0x11,0x4c,0x89,0x59,0x08,0x48,0x89,
  0x4a,0x08,0x48,0x8b,0x5c,0x24,0x08,0xc3
};
struct Observer {
  std::uintptr_t shared=0, object=0, prev=0, next=0;
};
static_assert(sizeof(Observer)==32);
using Bind = void(__fastcall*)(Observer*,void*,void*);
struct Snapshot {std::uintptr_t root=0,owner=0,nativeLevel=0;std::int32_t id=0;};
template<class T> inline bool field(std::uintptr_t base,std::uintptr_t off,T& out) noexcept {
  std::uintptr_t addr=0;return checkedAddress(base,off,addr)&&readSelfMemory(nullptr,addr,&out,sizeof(out));
}
template<std::size_t N> inline bool bytes(std::uintptr_t base,std::uintptr_t off,const unsigned char(&expected)[N]) noexcept {
  std::uintptr_t addr=0;
  return checkedAddress(base,off,addr)&&pickup_reads::bytesEqual(addr,expected,N);
}
inline bool guards(std::uintptr_t game,std::uintptr_t engine) noexcept {
  constexpr unsigned char id[]={0x48,0x8b,0x41,0x20,0x8b,0x40,0x50,0xc3};
  constexpr unsigned char destroyed[]={0x48,0x8b,0x41,0x20,0x48,0x8b,0x40,0x40,0x48,0xc1,0xe8,0x21,0x24,0x01,0xc3};
  return bytes(game,0x8e2d0,kObserverBindBytes)&&bytes(engine,0x252080,id)&&bytes(engine,0x252280,destroyed);
}
// Must execute on the current game update thread, after exact class validation.
// Pure O(1) batch-read pointer/flag verification; native Observer supplies ABA-proof lifetime.
inline bool capture(std::uintptr_t engine,std::uintptr_t root,std::uintptr_t level,Snapshot& out) noexcept {
  std::array<std::uint8_t, 0x30> rootSlice{};
  std::array<std::uint8_t, 0x38> ownerSlice{};
  std::uintptr_t ilevel=0,levelNative=0,vt=0;
  if(!root||!pickup_reads::readBlock(root+0x20,rootSlice))return false;
  const auto control=pickup_reads::fieldAt<std::uintptr_t>(rootSlice,0x00);
  const auto owner=pickup_reads::fieldAt<std::uintptr_t>(rootSlice,0x28);
  if(!owner||control!=owner||!pickup_reads::readBlock(owner+0x20,ownerSlice))return false;
  const auto back=pickup_reads::fieldAt<std::uintptr_t>(ownerSlice,0x00);
  const auto flags=pickup_reads::fieldAt<std::uint64_t>(ownerSlice,0x20);
  const auto native=pickup_reads::fieldAt<std::uintptr_t>(ownerSlice,0x28);
  const auto id=pickup_reads::fieldAt<std::int32_t>(ownerSlice,0x30);
  if(back!=root+0x28||(flags&(1ull<<33))||!native||
     !field(native,0xa8,ilevel)||ilevel!=level||!field(level,8,levelNative)||levelNative!=native||
     !field(native,0,vt)||vt!=engine+0x85f1c0)return false;
  out={root,owner,native,id};return true;
}
inline bool same(const Snapshot&a,const Snapshot&b) noexcept {
  return a.root==b.root&&a.owner==b.owner&&a.nativeLevel==b.nativeLevel&&a.id==b.id;
}
inline bool attached(const Observer& node,std::uintptr_t root) noexcept {
  return node.shared==root+0x58&&node.object==root;
}
inline void detach(std::uintptr_t game,Observer& node) noexcept {
  // The exact native binder unlinks head/middle/tail and zeroes all fields.
  // If original destruction already invalidated it, all fields are zero.
  if(node.shared)reinterpret_cast<Bind>(game+0x8e2d0)(&node,nullptr,nullptr);
}
inline bool attach(std::uintptr_t game,Observer& node,std::uintptr_t root) noexcept {
  if(node.shared||node.object||node.prev||node.next)return false;
  reinterpret_cast<Bind>(game+0x8e2d0)(&node,reinterpret_cast<void*>(root+0x58),reinterpret_cast<void*>(root));
  return attached(node,root);
}
} // namespace dying_light::runtime::pickup_identity
