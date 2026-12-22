#include "combat_hooks.hpp"
#include "hook_common.hpp"
#include "night_probe.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>


// 原受理点回放原两个STORE；marker只证明原分支已执行，不生成或延长counter。
extern "C" {
  void* DyingLightUvAcceptedContinuation = nullptr;
  void DyingLightBeginUvAccepted() noexcept;
  void DyingLightObserveUvAccepted(void*, void*, float, std::uint32_t) noexcept;
  void DyingLightEndUvAccepted() noexcept;
  void DyingLightUvAcceptedStub();
}
#if defined(__clang__) || defined(__GNUC__)
__asm__(R"(
.text
.globl DyingLightUvAcceptedStub
.def DyingLightUvAcceptedStub; .scl 2; .type 32; .endef
.seh_proc DyingLightUvAcceptedStub
DyingLightUvAcceptedStub:
  leaq -0xd0(%rsp), %rsp
  .seh_stackalloc 0xd0
  .seh_endprologue
  movq %rax, 0x20(%rsp)
  movq %rcx, 0x28(%rsp)
  movq %rdx, 0x30(%rsp)
  movq %r8,  0x38(%rsp)
  movq %r9,  0x40(%rsp)
  movq %r10, 0x48(%rsp)
  movq %r11, 0x50(%rsp)
  pushfq
  popq 0xc8(%rsp)
  movdqu %xmm0, 0x60(%rsp)
  movdqu %xmm1, 0x70(%rsp)
  movdqu %xmm2, 0x80(%rsp)
  movdqu %xmm3, 0x90(%rsp)
  movdqu %xmm4, 0xa0(%rsp)
  movdqu %xmm5, 0xb0(%rsp)
  call DyingLightBeginUvAccepted
  movdqu 0x60(%rsp), %xmm0
  movss %xmm0, 0x4c0(%rdi)
  movl $0, 0x4bc(%rdi)
  movq %rdi, %rcx
  movq %rbp, %rdx
  movaps %xmm0, %xmm2
  movl %r14d, %r9d
  call DyingLightObserveUvAccepted
  call DyingLightEndUvAccepted
  movdqu 0x60(%rsp), %xmm0
  movdqu 0x70(%rsp), %xmm1
  movdqu 0x80(%rsp), %xmm2
  movdqu 0x90(%rsp), %xmm3
  movdqu 0xa0(%rsp), %xmm4
  movdqu 0xb0(%rsp), %xmm5
  movq 0x20(%rsp), %rax
  movq 0x28(%rsp), %rcx
  movq 0x30(%rsp), %rdx
  movq 0x38(%rsp), %r8
  movq 0x40(%rsp), %r9
  movq 0x48(%rsp), %r10
  movq 0x50(%rsp), %r11
  pushq 0xc8(%rsp)
  popfq
  leaq 0xd0(%rsp), %rsp
  jmp *DyingLightUvAcceptedContinuation(%rip)
.seh_endproc
)");
#endif

namespace dying_light::runtime {
namespace {
static_assert(sizeof(std::uintptr_t) == 8, "verified combat binding is Win64 only");
using UvIngress = void (__fastcall*)(void*,void*,float);
using UvHit = void (__fastcall*)(void*,void*);
using UvPredicate = bool (__fastcall*)(void*);
using CurrentUvItem = void* (__fastcall*)(void*);
using PackedIdLookup = void* (__fastcall*)(const std::uint32_t*);
constexpr std::uintptr_t kUvIngress = addresses::game::combat::kUvIngressRva;
constexpr std::uintptr_t kVolatileHit = addresses::game::combat::kVolatileHitRva;
constexpr std::uintptr_t kUvAccepted = addresses::game::combat::kUvAcceptedRva;
constexpr std::uintptr_t kUvExpiry = addresses::game::combat::kUvExpiryRva;
constexpr std::uintptr_t kUvIngressReturn = addresses::game::combat::kUvIngressReturnRva;
constexpr std::uintptr_t kUvAcceptedContinue = addresses::game::combat::kUvAcceptedContinueRva;
constexpr std::uintptr_t kDamagerVptr = addresses::game::combat::kDamagerVptrRva;
constexpr std::uintptr_t kUvPacketVptr = addresses::game::combat::kUvPacketVptrRva;
constexpr std::uintptr_t kVolatileVptr = addresses::game::combat::kVolatileVptrRva;
constexpr std::uint8_t kUvIngressBytes[]={0x48,0x8b,0xc4,0x55,0x56,0x57,0x48,0x8d,0x68,0x98,0x48,0x81,0xec,0x50,0x01,0x00,0x00};
constexpr std::uint8_t kVolatileHitBytes[]={0x40,0x53,0x57,0x48,0x83,0xec,0x38,0x48,0x8b,0x01,0x48,0x8b,0xfa,0x48,0x8b,0xd9};
constexpr std::uint8_t kUvAcceptedBytes[]={0xf3,0x0f,0x11,0x87,0xc0,0x04,0x00,0x00,0xc7,0x87,0xbc,0x04,0x00,0x00,0x00,0x00,0x00,0x00};
constexpr std::uint8_t kUvExpiryBytes[]={0xf3,0x0f,0x10,0x89,0xbc,0x04,0x00,0x00,0x0f,0x57,0xc0,0x0f,0x2f,0xc8,0x72,0x18,0xf3,0x0f,0x10,0x81,0xc0,0x04,0x00,0x00,0xf3,0x0f,0x58,0x05,0x34,0x38,0x65,0x01,0x0f,0x2f,0xc8,0x73,0x03,0xb0,0x01,0xc3,0x32,0xc0,0xc3};
constexpr std::uint8_t kAcceptedFlagStore[]={0x88,0x87,0xc4,0x04,0x00,0x00};
constexpr std::uint8_t kVolatileBaseCall[]={0xe8,0xb6,0xac,0xfd,0xff};
constexpr std::uint8_t kUvHalfSecond[]={0x00,0x00,0x00,0x3f};
constexpr std::uint8_t kUvIngressCall[]={0xe8,0xed,0x01,0x00,0x00};
constexpr std::uint8_t kLightParamsBytes[]={0x48,0x8d,0x81,0x58,0x01,0x00,0x00,0xc3};
constexpr std::uint8_t kCurrentItemBytes[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x58,0x2b,0x00,0x00,0x48,0x8b,0xd1};
constexpr std::uint8_t kPackedIdBytes[]={0x40,0x53,0x48,0x83,0xec,0x20,0x8b,0x01,0x48,0x8b,0xd9,0x39,0x05,0x3b,0xe3,0x4a,0x01};
constexpr std::uint8_t kVolatileIndexBytes[]={0xb8,0x29,0x00,0x00,0x00,0xc3};
constexpr std::uint8_t kPrimeIndexBytes[]={0xb8,0x21,0x00,0x00,0x00,0xc3};

// Night kick knockback is deferred by the user. No kick/packet/damage/force
// hook is compiled or installed; three-times kick damage remains resource-only.
enum UvHookIndex : std::size_t { kUvIngressIndex, kVolatileHitIndex, kUvAcceptedIndex, kUvExpiryIndex };
constexpr hook_common::ByteSite kSpecs[] = {
  {kUvIngress,kUvIngressBytes,sizeof(kUvIngressBytes)},
  {kVolatileHit,kVolatileHitBytes,sizeof(kVolatileHitBytes)},
  {kUvAccepted,kUvAcceptedBytes,sizeof(kUvAcceptedBytes)},
  {kUvExpiry,kUvExpiryBytes,sizeof(kUvExpiryBytes)}
};
constexpr std::size_t kTargetCount = sizeof(kSpecs) / sizeof(kSpecs[0]);
using hook_common::OwnedHook;
using hook_common::readField;
using hook_common::bytesMatch;
OwnedHook g_owned[kTargetCount]{};
std::atomic<void*> g_original[kTargetCount]{};
std::atomic<std::uintptr_t> g_base{0};
std::atomic<CombatHookState> g_state{CombatHookState::NeverStarted};
std::atomic<bool> g_active{false}, g_requested{true}, g_stopping{false}, g_started{false}, g_pinned{false};
std::atomic<std::uint32_t> g_ownedCount{0}, g_enabledCount{0}, g_inFlight{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_originalCalls{0};
std::atomic<std::uint64_t> g_uvOverrides{0}, g_sourceRejects{0}, g_unknown{0}, g_generation{0};
std::atomic_flag g_lifecycle = ATOMIC_FLAG_INIT;
SRWLOCK g_calls = SRWLOCK_INIT;
thread_local std::uint32_t g_depth = 0;
std::atomic<std::uint64_t> g_receiptEpoch{0}, g_uvIngressCalls{0}, g_uvReceipts{0}, g_uvNoReceipt{0};
std::atomic<std::uint64_t> g_uvSpeciesRejects{0}, g_uvStale{0}, g_uvNativeWrites{0}, g_uvHitCalls{0}, g_uvSerial{1};
struct UvOrigin {
  std::uintptr_t player=0,controller=0,damager=0,item=0,desc=0;
  std::uint32_t packedId=0;
};
struct UvTarget {
  std::uintptr_t victim=0,module=0,receiver=0;
  float elapsed=0.0f,duration=0.0f;
  std::uint8_t rawFlag=0,admitted=0;
};
struct UvPacket {
  std::uintptr_t address=0,vptr=0,source=0,model=0;
  std::uint32_t type=0,flags=0;
  float duration=0.0f;
};
struct UvReceipt {
  UvOrigin origin;
  UvTarget target;
  std::uintptr_t world=0;
  std::uint64_t epoch=0,version=0,producerSerial=0;
  bool used=false;
};
constexpr std::size_t kReceiptCount=32;
std::array<UvReceipt,kReceiptCount> g_receipts{};
SRWLOCK g_receiptLock=SRWLOCK_INIT;
struct UvProducerFrame { UvReceipt receipt; std::uint64_t serial=0; bool verified=false; };
thread_local UvProducerFrame g_uvProducer;
struct UvHitFrame { UvReceipt receipt; UvPacket packet; std::uint64_t producerSerial=0; bool verified=false,accepted=false; };
thread_local UvHitFrame g_uvHit;
struct UvProducerScope {
  UvProducerFrame saved;
  explicit UvProducerScope(const UvProducerFrame& frame) noexcept : saved(g_uvProducer) {g_uvProducer=frame;}
  ~UvProducerScope(){g_uvProducer=saved;}
};
struct UvHitScope {
  UvHitFrame saved;
  explicit UvHitScope(const UvHitFrame& frame) noexcept : saved(g_uvHit) {g_uvHit=frame;}
  ~UvHitScope(){g_uvHit=saved;}
};
struct CallScope { hook_common::CallGuard guard{g_calls, g_inFlight, g_depth}; };
bool enabled() noexcept {
  return g_active.load(std::memory_order_acquire) && g_requested.load(std::memory_order_acquire) &&
         !g_stopping.load(std::memory_order_acquire) && g_state.load() == CombatHookState::Running;
}
template<class F> F original(std::size_t index) noexcept {
  const auto saved = g_original[index].load(std::memory_order_acquire);
  return reinterpret_cast<F>(saved ? saved : reinterpret_cast<void*>(g_base.load() + kSpecs[index].rva));
}
PhaseSample phase(std::uintptr_t base) noexcept { return sampleWorldPhase(NightBinding{base},readSelfMemory,nullptr); }
template<class Fn, class Arg>
bool queryPointer(Fn fn, Arg arg, std::uintptr_t* out) noexcept {
  void* ptr = nullptr;
  const bool ok = hook_common::sehCall(fn, &ptr, arg);
  *out = ok ? reinterpret_cast<std::uintptr_t>(ptr) : 0;
  return ok;
}
bool vptrIs(std::uintptr_t base,std::uintptr_t object,std::uintptr_t expected) noexcept {
  return hook_common::vptrMatch(object, base, expected);
}
bool readUvOrigin(std::uintptr_t base,std::uintptr_t damager,bool requireBeam,UvOrigin& result) noexcept {
  const auto player=freshLocalPlayer(base);
  std::uintptr_t owner=0,source=0,weak=0,weakActor=0,canonical=0,proxy=0,currentItem=0;
  std::uint8_t remote=1;
  if(!player || !vptrIs(base,damager,kDamagerVptr) ||
     !readField(*player,0xc50,result.controller) || !vptrIs(base,result.controller,0x172ce30) ||
     !readField(result.controller,8,owner) || owner!=*player ||
     !readField(damager,0x40,source) || source!=result.controller+0x18 ||
     !vptrIs(base,source,0x172ce00) || !readField(damager,0x20,weak) || weak==0 ||
     !readField(damager,0x28,weakActor) || weakActor!=*player+0x28 ||
     !readField(damager,0xdf,remote) || remote!=0 ||
     !readField(result.controller,0x144,result.packedId)) return false;
  if(requireBeam) {
    float fade=0.0f,charge=0.0f;
    if(!readField(result.controller,0xc0,fade) || !readField(result.controller,0x50,charge) ||
       !std::isfinite(fade) || fade<=0.0f || fade>1.0f || !std::isfinite(charge) || charge<=0.0f) return false;
  }
  // bdd950 原函数只返回真实 type114 当前UV物品；proxy和canonical从当前 packedID重读。
  const auto itemFn = reinterpret_cast<CurrentUvItem>(base+0xbdd950);
  const auto descFn = reinterpret_cast<PackedIdLookup>(base+0x6f9e40);
  if(!queryPointer(itemFn,reinterpret_cast<void*>(*player),&currentItem) || currentItem==0 ||
     !checkedAddress(currentItem,0x58,proxy) || !vptrIs(base,proxy,0x1563750) ||
     !readField(proxy,8,result.desc) || !vptrIs(base,result.desc,0x1555fe0) ||
     !queryPointer(descFn,reinterpret_cast<const std::uint32_t*>(result.controller+0x144),&canonical) ||
     canonical!=result.desc) return false;
  result.player=*player;result.damager=damager;result.item=currentItem;return true;
}
bool sameUvOrigin(const UvOrigin& a,const UvOrigin& b) noexcept {
  return a.player==b.player&&a.controller==b.controller&&a.damager==b.damager&&a.item==b.item&&
         a.desc==b.desc&&a.packedId==b.packedId;
}
bool sameFloat(float a,float b) noexcept {
  std::uint32_t x=0,y=0;std::memcpy(&x,&a,4);std::memcpy(&y,&b,4);return x==y;
}
bool readUvTarget(std::uintptr_t base,std::uintptr_t victim,UvTarget& result) noexcept {
  result.victim=victim;
  float stale=1.0f;std::uintptr_t owner=0;
  // 原preset1没有c90；实际VolatileModule index41的受理/窗口位于自身4bc/4c0。
  return readField(victim,0xd80,result.module)&&vptrIs(base,result.module,kVolatileVptr)&&
     readField(result.module,0x40,owner)&&owner==victim&&
     readField(result.module,0x4c,stale)&&stale==0.0f&&
     readField(victim,0x338,result.receiver)&&result.receiver!=0&&
     readField(result.module,0x4bc,result.elapsed)&&std::isfinite(result.elapsed)&&
     readField(result.module,0x4c0,result.duration)&&std::isfinite(result.duration)&&
     readField(result.module,0x4c4,result.rawFlag)&&result.rawFlag<=1&&
     readField(result.module,0x183,result.admitted)&&result.admitted<=1;
}
bool sameUvTargetIdentity(const UvTarget& a,const UvTarget& b) noexcept {
  return a.victim==b.victim&&a.module==b.module&&a.receiver==b.receiver;
}
bool readUvPacket(std::uintptr_t base,std::uintptr_t packet,UvPacket& result) noexcept {
  result.address=packet;std::uint8_t extended=0;
  return readField(packet,0,result.vptr)&&result.vptr==base+kUvPacketVptr&&
    readField(packet,8,result.source)&&result.source!=0&&readField(packet,0x10,result.model)&&result.model!=0&&
    readField(packet,0x3c,result.type)&&result.type==0x26&&
    readField(packet,0x40,extended)&&extended==1&&readField(packet,0x54,result.flags)&&
    readField(packet,0x5c,result.duration)&&std::isfinite(result.duration);
}
bool sameUvPacket(const UvPacket& a,const UvPacket& b) noexcept {
  return a.address==b.address&&a.vptr==b.vptr&&a.source==b.source&&a.model==b.model&&
    a.type==b.type&&a.flags==b.flags&&sameFloat(a.duration,b.duration);
}
std::atomic<std::uint64_t> g_activeReceiptEpoch{0};
std::uint64_t eraseUvReceipt(std::uintptr_t victim) noexcept {
  const auto version=g_uvSerial.fetch_add(1);
  AcquireSRWLockExclusive(&g_receiptLock);
  UvReceipt* selected=nullptr;
  for(auto& r:g_receipts)if(r.target.victim==victim){selected=&r;break;}
  if(!selected)for(auto& r:g_receipts)if(!r.used){selected=&r;break;}
  if(!selected){selected=&g_receipts[0];for(auto& r:g_receipts)if(r.version<selected->version)selected=&r;}
  *selected=UvReceipt{};selected->target.victim=victim;selected->version=version;
  ReleaseSRWLockExclusive(&g_receiptLock);return version;
}
void discardUvReceipt(const UvReceipt& receipt) noexcept {
  AcquireSRWLockExclusive(&g_receiptLock);
  for(auto& r:g_receipts)if(r.target.victim==receipt.target.victim&&r.version==receipt.version)r.used=false;
  ReleaseSRWLockExclusive(&g_receiptLock);
}
void saveUvReceipt(const UvReceipt& receipt) noexcept {
  AcquireSRWLockExclusive(&g_receiptLock);
  if(enabled()&&receipt.epoch==g_receiptEpoch.load())for(auto& r:g_receipts)
    if(r.target.victim==receipt.target.victim&&r.version==receipt.version){
      r=receipt;r.used=true;g_uvReceipts.fetch_add(1);
      g_activeReceiptEpoch.store(receipt.epoch,std::memory_order_release);
      break;
    }
  ReleaseSRWLockExclusive(&g_receiptLock);
}
bool findUvReceipt(std::uintptr_t module,UvReceipt& receipt) noexcept {
  const auto epoch=g_receiptEpoch.load(std::memory_order_acquire);
  if(g_activeReceiptEpoch.load(std::memory_order_acquire)!=epoch)return false;
  AcquireSRWLockShared(&g_receiptLock);bool found=false;
  for(const auto& r:g_receipts)if(r.used&&r.target.module==module&&r.epoch==epoch){receipt=r;found=true;break;}
  ReleaseSRWLockShared(&g_receiptLock);return found;
}
bool receiptContext(std::uintptr_t base,const UvReceipt& receipt,UvTarget& current) noexcept {
  if(!enabled()||receipt.epoch!=g_receiptEpoch.load())return false;
  const auto w=phase(base);UvOrigin origin;
  return w.isReadable&&w.phase==policy::WorldPhase::Night&&w.worldObject==receipt.world&&
    readUvOrigin(base,receipt.origin.damager,false,origin)&&sameUvOrigin(receipt.origin,origin)&&
    readUvTarget(base,receipt.target.victim,current)&&sameUvTargetIdentity(receipt.target,current)&&enabled();
}
void observeUvIngress(std::uintptr_t caller,void* damagerObject,void* victimObject,float delta) {
  const auto base=g_base.load(),damager=reinterpret_cast<std::uintptr_t>(damagerObject),victim=reinterpret_cast<std::uintptr_t>(victimObject);
  g_uvIngressCalls.fetch_add(1);
  UvProducerFrame frame;const auto w=phase(base);
  if(enabled()&&caller==base+kUvIngressReturn&&std::isfinite(delta)&&delta>0.0f&&
     w.isReadable&&w.phase==policy::WorldPhase::Night){
    frame.receipt.world=w.worldObject;frame.receipt.epoch=g_receiptEpoch.load();frame.serial=g_uvSerial.fetch_add(1);
    if(!readUvOrigin(base,damager,true,frame.receipt.origin))g_sourceRejects.fetch_add(1);
    else if(!readUvTarget(base,victim,frame.receipt.target))g_uvSpeciesRejects.fetch_add(1);
    else frame.verified=true;
  }else if(enabled()&&(!w.isReadable||w.phase==policy::WorldPhase::Unknown))g_unknown.fetch_add(1);
  UvProducerScope scope(frame);g_originalCalls.fetch_add(1);
  original<UvIngress>(kUvIngressIndex)(damagerObject,victimObject,delta);
  if(frame.verified){UvReceipt received;if(!findUvReceipt(frame.receipt.target.module,received)||received.producerSerial!=frame.serial)g_uvNoReceipt.fetch_add(1);}
}
void __fastcall uvIngressDetour(void* damagerObject,void* victimObject,float delta) {
  const auto caller=DLE_RETURN_ADDRESS();CallScope scope;observeUvIngress(caller,damagerObject,victimObject,delta);
}
void markUvAccepted(std::uintptr_t module,std::uintptr_t packet,float scalar,std::uint32_t flags) noexcept {
  if(!enabled())return;
  const auto base=g_base.load();std::uintptr_t victim=0;UvPacket currentPacket;UvTarget current;
  if(!readField(module,0x40,victim)||!readUvTarget(base,victim,current)||current.module!=module||
     !readUvPacket(base,packet,currentPacket)||!sameFloat(currentPacket.duration,scalar)||
     currentPacket.flags!=flags||!sameFloat(current.elapsed,0.0f)||!sameFloat(current.duration,scalar))return;
  // 原两个STORE确认新刺激才换version；非本地accepted也作废旧归因，0->0不能漏记。
  const auto version=eraseUvReceipt(victim);g_uvNativeWrites.fetch_add(1);
  if(!g_uvHit.verified||!g_uvProducer.verified||g_uvHit.producerSerial!=g_uvProducer.serial||
     module!=g_uvHit.receipt.target.module||packet!=g_uvHit.packet.address||
     !sameUvPacket(g_uvHit.packet,currentPacket)||!receiptContext(base,g_uvHit.receipt,current))return;
  g_uvHit.receipt.version=version;g_uvHit.accepted=true;
}
void observeVolatileHit(void* moduleObject,void* packetObject) {
  const auto base=g_base.load(),module=reinterpret_cast<std::uintptr_t>(moduleObject),packet=reinterpret_cast<std::uintptr_t>(packetObject);
  std::uintptr_t victim=0;readField(module,0x40,victim);g_uvHitCalls.fetch_add(1);
  UvHitFrame frame;
  if(enabled()&&g_uvProducer.verified&&module==g_uvProducer.receipt.target.module&&victim==g_uvProducer.receipt.target.victim){
    frame.receipt=g_uvProducer.receipt;frame.receipt.producerSerial=g_uvProducer.serial;
    frame.producerSerial=g_uvProducer.serial;UvTarget current;
    frame.verified=readUvPacket(base,packet,frame.packet)&&frame.packet.source==frame.receipt.origin.player+0x28&&
      frame.packet.model==victim+0x18&&receiptContext(base,frame.receipt,current)&&sameUvTargetIdentity(frame.receipt.target,current);
  }
  UvHitScope scope(frame);g_originalCalls.fetch_add(1);original<UvHit>(kVolatileHitIndex)(moduleObject,packetObject);
  if(!g_uvHit.verified||!g_uvHit.accepted)return;
  UvTarget current;UvPacket after;
  if(receiptContext(base,g_uvHit.receipt,current)&&readUvPacket(base,packet,after)&&sameUvPacket(g_uvHit.packet,after)&&
     sameFloat(current.elapsed,0.0f)&&sameFloat(current.duration,g_uvHit.packet.duration)&&
     current.rawFlag==((g_uvHit.packet.flags>>22)&1u)){
    auto receipt=g_uvHit.receipt;receipt.target=current;receipt.used=true;saveUvReceipt(receipt);
  }else g_uvNoReceipt.fetch_add(1);
}
void __fastcall volatileHitDetour(void* module,void* packet){CallScope scope;observeVolatileHit(module,packet);}
bool uvPredicate(std::uintptr_t module,bool originalResult) noexcept {
  const auto base=g_base.load();UvReceipt receipt;UvTarget current;
  if(!findUvReceipt(module,receipt))return originalResult;
  if(!receiptContext(base,receipt,current)||current.elapsed<receipt.target.elapsed||
     !sameFloat(current.duration,receipt.target.duration)){
    discardUvReceipt(receipt);g_uvStale.fetch_add(1);return originalResult;
  }
  const float window=(current.duration+0.5f)*1.25f;
  if(!std::isfinite(window)||window<=0.0f||current.elapsed<0.0f||current.elapsed>=window){discardUvReceipt(receipt);return originalResult;}
  AcquireSRWLockExclusive(&g_receiptLock);
  bool currentVersion=false;
  for(auto& r:g_receipts)if(r.used&&r.target.module==module&&r.version==receipt.version){
    if(current.elapsed>=r.target.elapsed){r.target.elapsed=current.elapsed;currentVersion=true;}break;
  }
  ReleaseSRWLockExclusive(&g_receiptLock);
  if(!currentVersion||!enabled())return originalResult;
  const bool result=combat::uvExpiry(originalResult,current.elapsed,current.duration,true,true,true);
  if(result&&!originalResult)g_uvOverrides.fetch_add(1);
  return result;
}
bool __fastcall uvExpiryDetour(void* module){CallScope scope;g_originalCalls.fetch_add(1);const auto result=original<UvPredicate>(kUvExpiryIndex)(module);return uvPredicate(reinterpret_cast<std::uintptr_t>(module),result);}
bool guards(std::uintptr_t base) noexcept {
  constexpr hook_common::ByteSite extra[] = {
    {addresses::game::combat::kUvIngressCallRva,kUvIngressCall,sizeof(kUvIngressCall)},
    {kUvAcceptedContinue,kAcceptedFlagStore,sizeof(kAcceptedFlagStore)},
    {addresses::game::combat::kVolatileBaseCallRva,kVolatileBaseCall,sizeof(kVolatileBaseCall)},
    {addresses::game::combat::kUvHalfSecondRva,kUvHalfSecond,sizeof(kUvHalfSecond)},
    {addresses::game::combat::kLightParamsRva,kLightParamsBytes,sizeof(kLightParamsBytes)},
    {addresses::game::player::kCurrentItemRva,kCurrentItemBytes,sizeof(kCurrentItemBytes)},
    {addresses::game::player::kPackedIdLookupRva,kPackedIdBytes,sizeof(kPackedIdBytes)},
    {addresses::game::combat::kVolatileIndexRva,kVolatileIndexBytes,sizeof(kVolatileIndexBytes)},
    {addresses::game::combat::kPrimeIndexRva,kPrimeIndexBytes,sizeof(kPrimeIndexBytes)}
  };
  return hook_common::bytesMatchAll(base,kSpecs) && hook_common::bytesMatchAll(base,extra) &&
         matchesNativeGuard(base,NativeGuardSite::LocalPlayerAnchor) &&
         matchesNativeGuard(base,NativeGuardSite::RopeOwnerGetter);
}
bool cleanOwned() noexcept {
  return hook_common::cleanOwnedReverse(g_owned,g_original,kTargetCount,g_lastStatus,g_ownedCount,g_enabledCount);
}
}  // namespace

bool startCombatHooks(HMODULE game, HMODULE self) noexcept {
  if (g_lifecycle.test_and_set(std::memory_order_acquire)) return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycle};
  if (g_stopping.load(std::memory_order_acquire)) return false;
  if (g_started.exchange(true)) return g_state.load() == CombatHookState::Running;
  g_state.store(CombatHookState::Starting);
  const auto base = reinterpret_cast<std::uintptr_t>(game);
  g_base.store(base);
  if (!game || !self || !guards(base) ||
      !hook_common::pinModule(self, reinterpret_cast<std::uintptr_t>(&startCombatHooks))) {
    g_state.store(CombatHookState::Failed); return false;
  }
  g_pinned.store(true);
  // 入口启用到清理结束始终持有写锁，迟到 detour 不读已释放 trampoline。
  hook_common::ExclusiveLock calls{g_calls};
  if (!hook_common::initGroupMinHook("combat", g_lastStatus)) { g_state.store(CombatHookState::Failed); return false; }
  DyingLightUvAcceptedContinuation = reinterpret_cast<void*>(base + kUvAcceptedContinue);
  void* targets[kTargetCount]{};
  for (std::size_t i = 0; i < kTargetCount; ++i) targets[i] = reinterpret_cast<void*>(base + kSpecs[i].rva);
  void* detours[] = {reinterpret_cast<void*>(&uvIngressDetour),
    reinterpret_cast<void*>(&volatileHitDetour),reinterpret_cast<void*>(&DyingLightUvAcceptedStub),
    reinterpret_cast<void*>(&uvExpiryDetour)};
  static_assert(sizeof(detours)/sizeof(detours[0]) == kTargetCount);
  const bool complete = hook_common::installOwned("combat", g_owned, g_original, targets, detours, kTargetCount,
                                                  g_lastStatus, g_ownedCount, g_enabledCount, false);
  if (!complete || g_stopping.load(std::memory_order_acquire)) {
    const auto failure = g_lastStatus.load(std::memory_order_relaxed);
    cleanOwned();
    g_lastStatus.store(failure, std::memory_order_relaxed);
    g_state.store(CombatHookState::Failed); return false;
  }
  g_state.store(CombatHookState::Running); g_active.store(g_requested.load());
  return true;
}
bool stopCombatHooks() noexcept {
  g_stopping.store(true); g_active.store(false); g_generation.fetch_add(1); g_receiptEpoch.fetch_add(1);
  if (g_lifecycle.test_and_set(std::memory_order_acquire)) return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycle};
  if (g_state.load() == CombatHookState::NeverStarted || g_state.load() == CombatHookState::Stopped) return true;
  g_state.store(CombatHookState::Stopping);
  if (!TryAcquireSRWLockExclusive(&g_calls)) return false;
  const bool ok = cleanOwned();
  ReleaseSRWLockExclusive(&g_calls);
  if (ok) g_state.store(CombatHookState::Stopped);
  return ok;
}
void setCombatHooksActive(bool active) noexcept {
  g_requested.store(active); g_generation.fetch_add(1); g_receiptEpoch.fetch_add(1);
  g_active.store(active && !g_stopping.load() && g_state.load() == CombatHookState::Running);
}
bool resetCombatHookGeneration(std::uint64_t generation, GenerationChange) noexcept {
  if (g_state.load() == CombatHookState::Stopping) return false;
  g_generation.store(generation,std::memory_order_release); g_receiptEpoch.fetch_add(1); return true;
}
CombatHookDiagnostics combatHookDiagnostics() noexcept {
  CombatHookDiagnostics d;
  hook_common::fillCommonDiagnostics(d, g_state, enabled(), g_pinned, g_ownedCount, g_enabledCount,
                                     g_inFlight, g_lastStatus, g_originalCalls.load());
  d.uvHookWired=d.state==CombatHookState::Running;
  // 接线和原来源回执分开；惰性装卸和pure测试都不代表原Game受理。
  d.uvReceiptObserved=g_uvReceipts.load()!=0;
  d.uvSuppressionBound=d.uvHookWired&&d.uvReceiptObserved;
  d.uvIngressCalls=g_uvIngressCalls.load();
  d.uvAcceptedReceipts=g_uvReceipts.load(); d.uvNoReceipt=g_uvNoReceipt.load();
  d.uvSpeciesRejects=g_uvSpeciesRejects.load(); d.uvStaleReceipts=g_uvStale.load();
  d.uvNativeAcceptedWrites=g_uvNativeWrites.load(); d.uvHitCalls=g_uvHitCalls.load();
  d.uvSuppressionOverrides=g_uvOverrides.load(); d.sourceRejects=g_sourceRejects.load();
  d.unknownPhaseSkips=g_unknown.load(); return d;
}
}  // namespace dying_light::runtime

extern "C" void DyingLightBeginUvAccepted() noexcept {
  using namespace dying_light::runtime;
  if(g_depth++==0)AcquireSRWLockShared(&g_calls);
  g_inFlight.fetch_add(1);
}
extern "C" void DyingLightObserveUvAccepted(void* module,void* packet,float scalar,std::uint32_t flags) noexcept {
  using namespace dying_light::runtime;
  markUvAccepted(reinterpret_cast<std::uintptr_t>(module),reinterpret_cast<std::uintptr_t>(packet),scalar,flags);
}
extern "C" void DyingLightEndUvAccepted() noexcept {
  using namespace dying_light::runtime;
  g_inFlight.fetch_sub(1);
  if(--g_depth==0)ReleaseSRWLockShared(&g_calls);
}
