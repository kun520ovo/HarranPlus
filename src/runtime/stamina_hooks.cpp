#include "stamina_hooks.hpp"
#include "hook_common.hpp"
#include "night_probe.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

extern "C" {
void* DyingLightStaminaGateContinue = nullptr;
void* DyingLightStaminaGateReject = nullptr;
void DyingLightStaminaGateBegin() noexcept;
bool DyingLightStaminaGateDecision(void*, void*, void*, std::uintptr_t) noexcept;
void DyingLightStaminaGateEnd() noexcept;
void DyingLightStaminaDrainedStub();
void DyingLightStaminaCostEntry();
void DyingLightStaminaDebitEntry();
void DyingLightStaminaMaximumEntry();
float DyingLightStaminaCostDispatch(void*,void*,std::uint8_t,std::uint8_t,std::uintptr_t,std::uintptr_t,std::uintptr_t);
void DyingLightStaminaDebitDispatch(void*,float,std::int32_t,std::uintptr_t,std::uintptr_t,std::uintptr_t);
float DyingLightStaminaMaximumDispatch(void*,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t);
}
#if defined(__clang__) || defined(__GNUC__)
// Entry is inside DBB370: native RSP is 16-byte aligned, RBX=controller,
// RAX=player, RDX=PlayerStaminaModule. Replay CMP [RDX+20],0 and its JNE;
// only the private saved arithmetic flags may be replaced by CMP(0,0).
// No original object bytes are written. GPRs/XMM0..5/MXCSR/RSP are restored.
__asm__(R"(
.text
.globl DyingLightStaminaDrainedStub
.def DyingLightStaminaDrainedStub; .scl 2; .type 32; .endef
.seh_proc DyingLightStaminaDrainedStub
DyingLightStaminaDrainedStub:
  leaq -0xf0(%rsp), %rsp
  .seh_stackalloc 0xf0
  .seh_endprologue
  movq %rax, 0x20(%rsp)
  movq %rcx, 0x28(%rsp)
  movq %rdx, 0x30(%rsp)
  movq %r8,  0x38(%rsp)
  movq %r9,  0x40(%rsp)
  movq %r10, 0x48(%rsp)
  movq %r11, 0x50(%rsp)
  pushfq
  popq 0x58(%rsp)
  movdqu %xmm0, 0x60(%rsp)
  movdqu %xmm1, 0x70(%rsp)
  movdqu %xmm2, 0x80(%rsp)
  movdqu %xmm3, 0x90(%rsp)
  movdqu %xmm4, 0xa0(%rsp)
  movdqu %xmm5, 0xb0(%rsp)
  stmxcsr 0xc0(%rsp)
  call DyingLightStaminaGateBegin
  movq 0x30(%rsp), %rcx
  movq %rbx, %rdx
  movq 0x20(%rsp), %r8
  leaq 0xf0(%rsp), %r9
  call DyingLightStaminaGateDecision
  movb %al, 0xc4(%rsp)
  call DyingLightStaminaGateEnd
  movdqu 0x60(%rsp), %xmm0
  movdqu 0x70(%rsp), %xmm1
  movdqu 0x80(%rsp), %xmm2
  movdqu 0x90(%rsp), %xmm3
  movdqu 0xa0(%rsp), %xmm4
  movdqu 0xb0(%rsp), %xmm5
  ldmxcsr 0xc0(%rsp)
  movq 0x20(%rsp), %rax
  movq 0x28(%rsp), %rcx
  movq 0x30(%rsp), %rdx
  movq 0x38(%rsp), %r8
  movq 0x40(%rsp), %r9
  movq 0x48(%rsp), %r10
  movq 0x50(%rsp), %r11
  pushq 0x58(%rsp)
  popfq
  cmpb $0, 0x20(%rdx)
  pushfq
  popq 0xd0(%rsp)
  cmpb $0, 0xc4(%rsp)
  je 1f
  andq $-2262, 0xd0(%rsp)
  orq $0x44, 0xd0(%rsp)
1:
  pushq 0xd0(%rsp)
  popfq
  leaq 0xf0(%rsp), %rsp
  jne 2f
  jmp *DyingLightStaminaGateContinue(%rip)
2:
  jmp *DyingLightStaminaGateReject(%rip)
.seh_endproc
)");
#endif

#if defined(__clang__) || defined(__GNUC__)
// Capture the actual native caller's nonvolatile controller register before
// a compiler-generated C++ prologue can reuse it. Original parameter ABI and
// original return address are preserved; these are not inferred stack frames.
__asm__(R"(
.text
.globl DyingLightStaminaCostEntry
.def DyingLightStaminaCostEntry; .scl 2; .type 32; .endef
.seh_proc DyingLightStaminaCostEntry
DyingLightStaminaCostEntry:
  subq $0x38,%rsp
  .seh_stackalloc 0x38
  .seh_endprologue
  movq 0x38(%rsp),%rax
  movq %rax,0x20(%rsp)
  movq %rsi,0x28(%rsp)
  movq %rdi,0x30(%rsp)
  call DyingLightStaminaCostDispatch
  leaq 0x38(%rsp),%rsp
  ret
.seh_endproc
.globl DyingLightStaminaDebitEntry
.def DyingLightStaminaDebitEntry; .scl 2; .type 32; .endef
.seh_proc DyingLightStaminaDebitEntry
DyingLightStaminaDebitEntry:
  subq $0x38,%rsp
  .seh_stackalloc 0x38
  .seh_endprologue
  movq 0x38(%rsp),%r9
  movq %rsi,0x20(%rsp)
  movq %rdi,0x28(%rsp)
  call DyingLightStaminaDebitDispatch
  leaq 0x38(%rsp),%rsp
  ret
.seh_endproc
.globl DyingLightStaminaMaximumEntry
.def DyingLightStaminaMaximumEntry; .scl 2; .type 32; .endef
.seh_proc DyingLightStaminaMaximumEntry
DyingLightStaminaMaximumEntry:
  subq $0x38,%rsp
  .seh_stackalloc 0x38
  .seh_endprologue
  movq 0x38(%rsp),%rdx
  movq %rsi,%r8
  movq %rdi,%r9
  movq %rbx,0x20(%rsp)
  movq %rbp,0x28(%rsp)
  leaq 0x40(%rsp),%rax
  movq %rax,0x30(%rsp)
  call DyingLightStaminaMaximumDispatch
  leaq 0x38(%rsp),%rsp
  ret
.seh_endproc
)");
#endif

namespace dying_light::runtime {
namespace {
static_assert(sizeof(std::uintptr_t) == 8, "Steam1.55 stamina binding is Win64 only");
using MeleeTick = void (__fastcall*)(void*);
// Native entry consumes RCX, EDX and XMM2. Preserve the opaque R9 argument;
// no stack argument is consumed by the original selected body.
using MeleeInput = void (__fastcall*)(void*, std::int32_t, float, std::uintptr_t);
using SwingCost = float (__fastcall*)(void*, void*, std::uint8_t, std::uint8_t);
using StaminaDebit = void (__fastcall*)(void*, float, std::int32_t);
using EffectiveMaximum = float (__fastcall*)(void*);
constexpr std::uintptr_t kControllerVptr = addresses::game::stamina::kControllerVptr;
constexpr std::uintptr_t kStaminaVptr = addresses::game::stamina::kStaminaVptr;
constexpr std::uintptr_t kMeleeDescVptr = addresses::game::stamina::kMeleeDescVptr;
constexpr std::uintptr_t kInventoryItemVptr = addresses::game::stamina::kInventoryItemVptr;
constexpr std::uint8_t kTickTarget[] = {0x40,0x55,0x57,0x48,0x8d,0x6c,0x24,0xb1,0x48,0x81,0xec,0xa8,0x00,0x00,0x00};
constexpr std::uint8_t kInputTarget[] = {0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x80,0x79,0x10,0x00,0x8b,0xda,0x0f,0x29,0x74,0x24,0x20,0x48,0x8b,0xf9,0x0f,0x28,0xf2};
constexpr std::uint8_t kCostTarget[] = {0x48,0x89,0x5c,0x24,0x18,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x30,0x45,0x0f,0xb6,0xf9,0x45,0x0f,0xb6,0xf0,0x48,0x8b,0xfa,0x48,0x8b,0xd9};
constexpr std::uint8_t kDebitTarget[] = {0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x45,0xda,0x03,0x01,0x48,0x8b,0xf9};
constexpr std::uint8_t kMaxTarget[] = {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x01,0x48,0x8b,0xd9,0x0f,0x29,0x74,0x24,0x30,0xf3,0x0f,0x10,0x35,0x63,0x71,0xc3,0x00};
constexpr std::uint8_t kDrainedTarget[] = {0x80,0x7a,0x20,0x00,0x75,0x38};
constexpr std::uint8_t kSwingCostCall[] = {0xe8,0x00,0x42,0xdf,0xff,0x48,0x8b,0x06,0x0f,0x28,0xf0,0x48,0x8b,0xce};
constexpr std::uint8_t kChargeCostCall[] = {0xe8,0xda,0xc7,0xdf,0xff,0x8b,0x87,0x28,0x03,0x00,0x00,0x0f,0x28,0xf8};
constexpr std::uint8_t kSwingDebitCall[] = {0xe8,0xf1,0x07,0xe1,0xff,0x44,0x0f,0x28,0x44,0x24,0x20};
constexpr std::uint8_t kChargeDebitCall[] = {0xe8,0xa6,0x8d,0xe1,0xff,0x8b,0x87,0x28,0x03,0x00,0x00};
constexpr std::uint8_t kSwingQueueMaxCall[] = {0xe8,0xa9,0x7d,0xf2,0xff,0x0f,0x2f,0xc7,0x76,0x3f,0x80,0x7b,0x20,0x00,0x75,0x0a};
constexpr std::uint8_t kChargeContinueMaxCall[] = {0xe8,0x60,0x03,0xf3,0xff,0x0f,0x2f,0xc7,0x76,0x18,0x80,0x7b,0x20,0x00,0x75,0x0a};
constexpr std::uint8_t kChargeReleaseMaxCall[] = {0xe8,0x11,0x02,0xf3,0xff,0x0f,0x2f,0xc7,0x76,0x10,0x80,0x7b,0x20,0x00,0x75,0x0f};
constexpr std::uint8_t kSwingClassMaxCall[] = {0xe8,0xd1,0x62,0xf3,0xff,0x0f,0x2f,0xc6,0x76,0x7a,0x80,0x7f,0x20,0x00,0x75,0x0a};
constexpr std::uint8_t kChargePredicateMaxCall[] = {0xe8,0x20,0x4b,0xf3,0xff,0x0f,0x57,0xc9,0x0f,0x2f,0xc1,0x76,0x10,0x80,0x7b,0x20,0x00};
constexpr std::uint8_t kLightInputMaxCall[] = {0xe8,0xec,0x97,0xf2,0xff,0x0f,0x57,0xc9,0x0f,0x2f,0xc1,0x76,0x37};
constexpr std::uint8_t kHeavyInputMaxCall[] = {0xe8,0x7b,0x95,0xf2,0xff,0x0f,0x57,0xc9,0x0f,0x2f,0xc1,0x76,0x37};
constexpr std::uint8_t kEquippedGetter[] = {0x48,0x63,0xc2,0x48,0xc1,0xe0,0x05,0x48,0x83,0xbc,0x08,0x30,0x16,0x00,0x00,0x00,0x74,0x09,0x48,0x8b,0x84,0x08,0x38,0x16,0x00,0x00,0xc3,0x33,0xc0,0xc3};
constexpr std::uint8_t kItemMeleePredicate[] = {0x48,0x83,0xec,0x28,0x48,0x8b,0x01,0xff,0x90,0xc0,0x01,0x00,0x00,0x83,0xc0,0xf6,0x83,0xf8,0x07,0x0f,0x96,0xc0,0x48,0x83,0xc4,0x28,0xc3};
constexpr std::uint8_t kControllerOwnerGetter[] = {0x48,0x8b,0x41,0x08,0xc3};
constexpr std::uint8_t kRawPredicatePredecessor[] = {0x48,0x8b,0xd9,0xe8,0xa2,0xfe,0xff,0xff,0x84,0xc0,0x74,0x4e,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x50,0x20,0x48,0x8b,0x90,0x40,0x13,0x00,0x00};
constexpr std::uint8_t kModuleLookup[] = {0x48,0x8b,0xd9,0x33,0xf6,0x48,0x8b,0x89,0x10,0x0c,0x00,0x00,0x40,0x38,0x71,0x10,0x74,0x09,0xe8,0x6a,0x5c,0x1f,0x00,0x8b,0xf8,0xeb,0x02,0x8b,0xfe};
constexpr std::uint8_t kStaminaSubtractEarlyOut[] = {0x48,0x8b,0xc4,0x48,0x89,0x68,0x20,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x44,0x0f,0x29,0x40,0xc8,0x41,0x8b,0xe8,0x44,0x0f,0x29,0x48,0xb8,0x44,0x0f,0x28,0xc1,0x45,0x0f,0x57,0xc9,0x48,0x8b,0xf1,0x45,0x0f,0x2f,0xc1,0x0f,0x86,0x99,0x02,0x00,0x00};
using hook_common::ByteSite;
enum HookIndex : std::size_t { TickIndex, InputIndex, CostIndex, DebitIndex, MaximumIndex, DrainedIndex };
constexpr ByteSite kTargets[] = {
  {0xdb1d10,kTickTarget,sizeof(kTickTarget)}, {0xdb3720,kInputTarget,sizeof(kInputTarget)},
  {0xbbc2e0,kCostTarget,sizeof(kCostTarget)}, {0xbd88f0,kDebitTarget,sizeof(kDebitTarget)},
  {0xcefed0,kMaxTarget,sizeof(kMaxTarget)}, {0xdbb392,kDrainedTarget,sizeof(kDrainedTarget)}
};
constexpr std::size_t kTargetCount = sizeof(kTargets)/sizeof(kTargets[0]);
enum class SourceKind { Swing, Charge, Queue, SelectClass, RawCharge, LightInput, HeavyInput };
struct CallSite { ByteSite site; SourceKind kind; };
constexpr CallSite kCostSites[] = {
  {{0xdc80db,kSwingCostCall,sizeof(kSwingCostCall)},SourceKind::Swing},
  {{0xdbfb01,kChargeCostCall,sizeof(kChargeCostCall)},SourceKind::Charge}
};
constexpr CallSite kDebitSites[] = {
  {{0xdc80fa,kSwingDebitCall,sizeof(kSwingDebitCall)},SourceKind::Swing},
  {{0xdbfb45,kChargeDebitCall,sizeof(kChargeDebitCall)},SourceKind::Charge}
};
// These original results are used only in max>0 && (drained || current<=0)
// gates. Zero selects the original no-cost branch. Not UI/ratio/damage paths.
// DB1D10 throw/rope, DC4900 jump attack and DBE690 state queries are excluded.
constexpr CallSite kMaximumSites[] = {
  {{0xdc8122,kSwingQueueMaxCall,sizeof(kSwingQueueMaxCall)},SourceKind::Queue},
  {{0xdbfb6b,kChargeContinueMaxCall,sizeof(kChargeContinueMaxCall)},SourceKind::Charge},
  {{0xdbfcba,kChargeReleaseMaxCall,sizeof(kChargeReleaseMaxCall)},SourceKind::Charge},
  {{0xdb9bfa,kSwingClassMaxCall,sizeof(kSwingClassMaxCall)},SourceKind::SelectClass},
  {{0xdbb3ab,kChargePredicateMaxCall,sizeof(kChargePredicateMaxCall)},SourceKind::RawCharge},
  {{0xdc66df,kLightInputMaxCall,sizeof(kLightInputMaxCall)},SourceKind::LightInput},
  {{0xdc6950,kHeavyInputMaxCall,sizeof(kHeavyInputMaxCall)},SourceKind::HeavyInput}
};
constexpr ByteSite kSupport[] = {
  {0x9fb370,kEquippedGetter,sizeof(kEquippedGetter)},
  {0x7439e0,kItemMeleePredicate,sizeof(kItemMeleePredicate)},
  {addresses::game::player::kOwnerGetterRva,kControllerOwnerGetter,sizeof(kControllerOwnerGetter)},
  {0xbcd0cf,kModuleLookup,sizeof(kModuleLookup)},
  {0xdbb376,kRawPredicatePredecessor,sizeof(kRawPredicatePredecessor)},
  {0xcf0070,kStaminaSubtractEarlyOut,sizeof(kStaminaSubtractEarlyOut)}
};
using hook_common::OwnedHook;
std::array<OwnedHook,kTargetCount> g_owned{};
std::array<std::atomic<void*>,kTargetCount> g_original{};
std::atomic<std::uintptr_t> g_base{0};
std::atomic<StaminaHookState> g_state{StaminaHookState::NeverStarted};
std::atomic<bool> g_active{false},g_requested{true},g_stopping{false},g_started{false},g_pinned{false};
std::atomic<bool> g_originalGuarded{false};
std::atomic<std::uint32_t> g_ownedCount{0},g_enabledCount{0},g_inFlight{0};
std::atomic<std::int32_t> g_lastStatus{MH_OK};
std::atomic<std::uint64_t> g_generation{0},g_epoch{1};
std::array<std::atomic<std::uint64_t>,5> g_originalCalls{};
std::atomic<std::uint64_t> g_costOverrides{0},g_debitOverrides{0},g_availabilityOverrides{0};
std::atomic<std::uint64_t> g_rawComparisons{0},g_rawOverrides{0};
std::array<std::atomic<std::uint64_t>,3> g_classCostOverrides{};
std::atomic<std::uint64_t> g_sourceRejects{0},g_kindRejects{0},g_unknown{0},g_stale{0},g_invalid{0};
std::atomic_flag g_lifecycle=ATOMIC_FLAG_INIT;
SRWLOCK g_calls=SRWLOCK_INIT;
thread_local std::uint32_t g_depth=0;
struct CallScope { hook_common::CallGuard guard{g_calls, g_inFlight, g_depth}; };
bool enabled() noexcept {
  return g_active.load(std::memory_order_acquire)&&g_requested.load(std::memory_order_acquire)&&
    !g_stopping.load(std::memory_order_acquire)&&g_originalGuarded.load(std::memory_order_acquire)&&
    g_state.load(std::memory_order_acquire)==StaminaHookState::Running;
}
template<class T> bool field(std::uintptr_t object,std::uintptr_t offset,T& result) noexcept {
  return hook_common::readField(object,offset,result);
}
using hook_common::bytesMatch;
bool vptrIs(std::uintptr_t base,std::uintptr_t object,std::uintptr_t rva) noexcept {
  return hook_common::vptrMatch(object,base,rva);
}
struct LocalIdentity { std::uintptr_t root=0,context=0,handle=0,valid=0,player=0; };
struct Equipped {
  std::uintptr_t token=0,record=0,proxy=0,desc=0,alternate=0;
  std::uint32_t packed=0,alternatePacked=0;std::int32_t type=0;bool ordinary=false;
};
struct MaximumIdentity {
  SelectedSkillSnapshot selected;
  std::uintptr_t context=0,table=0,entries=0,maxNode=0,auraNode=0,activeAura=0;
  std::int32_t auraTag=0;
  float maximum=0.0f,auraMultiplier=0.0f,modeMultiplier=0.0f,result=0.0f;
};
// Read-only replay of CEFED0's native selected-state expression. The raw
// drained branch precedes its original call; checking these same inputs
// here prevents bypassing drained when native Max is NaN/negative/unreadable
// without introducing an extra native maximum call.
bool readMaximumIdentity(std::uintptr_t base,std::uintptr_t player,MaximumIdentity& m) noexcept {
  m.auraTag=-1;
  const auto selected=freshSelectedSkillSnapshot(base,player);
  if(!selected)return false;
  m.selected=*selected;m.context=selected->state;m.table=selected->table;
  if(!field(m.table,0,m.entries)||!field(m.entries,0xf80,m.maxNode)||m.maxNode==0||
     !field(m.entries,0x1a80,m.auraNode)||m.auraNode==0||
     !field(m.maxNode,8,m.maximum)||!field(m.auraNode,8,m.auraMultiplier)||
     !field(player,0x2a88,m.activeAura)||!field(base,0x1927050,m.modeMultiplier))return false;
  if(m.activeAura!=0){
    if(!field(m.activeAura,0xc,m.auraTag))return false;
    if(m.auraTag>=0&&!field(base,0x1926ef4,m.modeMultiplier))return false;
  }
  m.result=(m.modeMultiplier*m.maximum)*m.auraMultiplier;
  return std::isfinite(m.maximum)&&std::isfinite(m.auraMultiplier)&&std::isfinite(m.modeMultiplier)&&
         std::isfinite(m.result)&&m.result>=0.0f;
}
bool sameMaximum(const MaximumIdentity& a,const MaximumIdentity& b) noexcept {
  return sameSelectedSkillSnapshot(a.selected,b.selected)&&
    a.context==b.context&&a.table==b.table&&a.entries==b.entries&&a.maxNode==b.maxNode&&
    a.auraNode==b.auraNode&&a.activeAura==b.activeAura&&a.auraTag==b.auraTag&&
    a.maximum==b.maximum&&a.auraMultiplier==b.auraMultiplier&&a.modeMultiplier==b.modeMultiplier&&a.result==b.result;
}
struct Origin {
  LocalIdentity local;std::uintptr_t controller=0,module=0;MaximumIdentity maximum;
  std::array<Equipped,2> equipped{};std::uint8_t active=0;
};
bool sameLocal(const LocalIdentity& a,const LocalIdentity& b) noexcept {
  return a.root==b.root&&a.context==b.context&&a.handle==b.handle&&a.valid==b.valid&&a.player==b.player;
}
bool sameEquipped(const Equipped& a,const Equipped& b) noexcept {
  return a.token==b.token&&a.record==b.record&&a.proxy==b.proxy&&a.desc==b.desc&&
    a.alternate==b.alternate&&a.packed==b.packed&&a.alternatePacked==b.alternatePacked&&a.type==b.type&&a.ordinary==b.ordinary;
}
bool sameOrigin(const Origin& a,const Origin& b) noexcept {
  return sameLocal(a.local,b.local)&&a.controller==b.controller&&a.module==b.module&&a.active==b.active&&
    sameEquipped(a.equipped[0],b.equipped[0])&&sameEquipped(a.equipped[1],b.equipped[1])&&sameMaximum(a.maximum,b.maximum);
}
bool readEquipped(std::uintptr_t base,std::uintptr_t player,unsigned slot,Equipped& e) noexcept {
  // Exact read-only reproduction of 9FB370; no SDK/current-item virtual call.
  if(slot>1||!field(player,0x1630+slot*0x20,e.token))return false;
  if(e.token==0)return true;
  std::uintptr_t rawVptr=0;
  if(!field(player,0x1638+slot*0x20,e.record)||e.record==0||!vptrIs(base,e.record,kInventoryItemVptr)||
     !checkedAddress(e.record,0x58,e.proxy)||!vptrIs(base,e.proxy,GameLayout::proxyVtableRva)||
     !field(e.proxy,8,e.desc)||e.desc==0||!field(e.proxy,0x18,e.alternate)||
     !field(e.desc,0,rawVptr)||!field(e.desc,0x78,e.packed))return false;
  const auto type=freshRecordItemType(base,e.record);if(!type)return false;e.type=*type;
  // Original 7439E0 melee range is 10..17. Type10 is the explicit fist
  // branch in BBC2E0; this feature covers weapon records11..17, not fists.
  e.ordinary=e.type>=11&&e.type<=17&&rawVptr==base+kMeleeDescVptr;
  // The real proxy getter also considers an alternate descriptor. Keep
  // known canonical melee alternates, but reject unknown/mixed categories.
  if(e.ordinary&&e.alternate!=0){
    std::uintptr_t alternateVptr=0;
    if(!field(e.alternate,0,alternateVptr)||!field(e.alternate,0x78,e.alternatePacked))return false;
    const auto alternateType=static_cast<std::int32_t>((e.alternatePacked>>8u)&0xfffu);
    if(alternateVptr!=base+kMeleeDescVptr||alternateType<11||alternateType>17)e.ordinary=false;
  }
  return true;
}
bool readOrigin(std::uintptr_t base,std::uintptr_t controller,Origin& o) noexcept {
  std::uintptr_t current=0,owner=0,moduleOwner=0,playerVptr=0,itemGetter=0;
  float stamina=0.0f;std::uint8_t drained=0;
  if(!field(base,GameLayout::localRootRva,o.local.root)||!o.local.root||
     !field(o.local.root,0x540,o.local.context)||!o.local.context||
     !field(o.local.context,0xb8,o.local.handle)||!o.local.handle||
     !field(o.local.handle,0x50,o.local.valid)||o.local.valid==0||
     !field(o.local.handle,0x58,o.local.player)||!o.local.player||
     !field(o.local.player,0,playerVptr)||playerVptr!=base+GameLayout::playerVtableRva||
     !field(playerVptr,0x798,itemGetter)||itemGetter!=base+0x9fb370||
     !field(o.local.player,0xc10,current)||current!=controller||!vptrIs(base,controller,kControllerVptr)||
     !field(controller,8,owner)||owner!=o.local.player||
     !field(controller,0x10,o.active)||o.active!=1||!field(o.local.player,0x1340,o.module)||
     !vptrIs(base,o.module,kStaminaVptr)||
     !field(o.module,8,moduleOwner)||moduleOwner!=o.local.player||
     !field(o.module,0x10,stamina)||!std::isfinite(stamina)||stamina<0.0f||
     !field(o.module,0x20,drained)||drained>1)return false;
  o.controller=controller;
  return readEquipped(base,o.local.player,0,o.equipped[0])&&
         readEquipped(base,o.local.player,1,o.equipped[1])&&
         readMaximumIdentity(base,o.local.player,o.maximum);
}
struct MeleeFrame {
  Origin origin;
  std::uintptr_t worldObject=0;
  std::uint64_t epoch=0,generation=0;
  std::uint32_t rawPhase=0;
  std::int32_t input=0;
  bool occupied=false,valid=false;
};
thread_local MeleeFrame g_frame;
struct RawGateReceipt { MeleeFrame frame;std::uintptr_t module=0,stackToken=0;DWORD threadId=0;bool valid=false; };
SRWLOCK g_receiptLock=SRWLOCK_INIT;
std::array<RawGateReceipt,16> g_rawReceipts{};
void clearRawReceipt(std::uintptr_t token) noexcept {
  const auto tid=GetCurrentThreadId();
  hook_common::ExclusiveLock lock{g_receiptLock};
  for(auto& r:g_rawReceipts)if(r.valid&&r.threadId==tid&&r.stackToken==token)r.valid=false;
}
RawGateReceipt takeRawReceipt(std::uintptr_t token,std::uintptr_t module) noexcept {
  const auto tid=GetCurrentThreadId();
  hook_common::ExclusiveLock lock{g_receiptLock};
  for(auto& r:g_rawReceipts)if(r.valid&&r.threadId==tid&&r.stackToken==token){auto saved=r;r.valid=false;
    if(saved.module==module&&saved.frame.epoch==g_epoch.load()&&saved.frame.generation==g_generation.load())return saved;
    break;
  }
  return {};
}
bool storeRawReceipt(const MeleeFrame& frame,std::uintptr_t module,std::uintptr_t token) noexcept {
  if(token==0)return false;
  const auto tid=GetCurrentThreadId();
  hook_common::ExclusiveLock lock{g_receiptLock};
  for(auto& r:g_rawReceipts)if(r.valid&&r.threadId==tid&&r.stackToken==token)r.valid=false;
  const auto epoch=g_epoch.load(),generation=g_generation.load();
  for(auto& r:g_rawReceipts){
    if(r.valid&&(r.frame.epoch!=epoch||r.frame.generation!=generation))r.valid=false;
    if(!r.valid){r.frame=frame;r.module=module;r.stackToken=token;r.threadId=tid;r.valid=true;return true;}
  }
  return false; // Bounded nesting: no eviction of a different active native frame.
}
MeleeFrame makeFrame(void* controller,std::int32_t input) noexcept {
  if(input==0&&g_frame.occupied)input=g_frame.input;
  MeleeFrame f;f.occupied=true;f.input=input;f.epoch=g_epoch.load(std::memory_order_acquire);
  f.generation=g_generation.load(std::memory_order_acquire);
  if(!enabled()||(input!=0&&input!=0x9f&&input!=0xa0))return f;
  const auto base=g_base.load();const auto phase=sampleWorldPhase(NightBinding{base},readSelfMemory,nullptr);
  if(phase.phase==policy::WorldPhase::Unknown){g_unknown.fetch_add(1);return f;}
  if(phase.phase!=policy::WorldPhase::Night||!readOrigin(base,reinterpret_cast<std::uintptr_t>(controller),f.origin))return f;
  f.worldObject=phase.worldObject;f.rawPhase=phase.rawPhase;
  if(g_frame.occupied&&(!g_frame.valid||g_frame.epoch!=f.epoch||g_frame.generation!=f.generation||
    !sameOrigin(g_frame.origin,f.origin)||g_frame.worldObject!=f.worldObject))return f;
  f.valid=f.epoch==g_epoch.load()&&f.generation==g_generation.load()&&enabled();return f;
}
struct FrameScope {
  MeleeFrame saved;
  FrameScope(void* controller,std::int32_t input) noexcept:saved(g_frame){g_frame=makeFrame(controller,input);}
  ~FrameScope(){g_frame=saved;}
};
enum class SwingClass : unsigned { Light,Heavy,Charged,Unknown };
SwingClass swingClass(std::int32_t state) noexcept {
  if(state>=10&&state<=15)return SwingClass::Charged;
  if(state>=3&&state<=5)return SwingClass::Heavy;
  if(state>=0&&state<=9)return SwingClass::Light;
  return SwingClass::Unknown;
}
// For canonical ordinary records, BC10B0's primary 7439A0 predicate is
// false (its bitset selects18..24/32/34/37), so the original DC2D50 slot
// choice is determined solely by state and sequence below.
unsigned nativeSlot(std::int32_t state,std::int32_t sequence) noexcept {
  if((state>=3&&state<=5)||(state>=13&&state<=14))return 1;
  if(state==6&&sequence==1)return 1;
  if(state==7&&sequence==0)return 1;
  if(state==15&&((static_cast<std::uint32_t>(sequence)-1u)&0xfffffffdu)==0)return 1;
  return 0;
}
struct Decision {
  Origin origin;PhaseSample phase;std::uint64_t epoch=0,generation=0;
  std::int32_t state=-1,charge=0,sequence=0;unsigned slot=0;SwingClass kind=SwingClass::Unknown;
};
bool decision(SourceKind source,Decision& d) noexcept {
  if(!enabled())return false;
  if(!g_frame.occupied||!g_frame.valid){g_sourceRejects.fetch_add(1);return false;}
  d.epoch=g_epoch.load(std::memory_order_acquire);d.generation=g_generation.load(std::memory_order_acquire);
  if(d.epoch!=g_frame.epoch||d.generation!=g_frame.generation){g_stale.fetch_add(1);return false;}
  const auto base=g_base.load();d.phase=sampleWorldPhase(NightBinding{base},readSelfMemory,nullptr);
  if(d.phase.phase==policy::WorldPhase::Unknown){g_unknown.fetch_add(1);return false;}
  if(d.phase.phase!=policy::WorldPhase::Night||d.phase.worldObject!=g_frame.worldObject||
     d.phase.rawPhase!=g_frame.rawPhase){g_stale.fetch_add(1);return false;}
  if(!readOrigin(base,g_frame.origin.controller,d.origin)||!sameOrigin(d.origin,g_frame.origin)){
    g_sourceRejects.fetch_add(1);return false;
  }
  if(!field(d.origin.controller,0x110,d.state)||!field(d.origin.controller,0x328,d.charge)||
     !field(d.origin.controller,0x648,d.sequence)||d.state<-1||d.state>15||d.charge<0||d.charge>2){
    g_kindRejects.fetch_add(1);return false;
  }
  d.slot=nativeSlot(d.state,d.sequence);d.kind=swingClass(d.state);
  if(source==SourceKind::LightInput)d.slot=0;
  else if(source==SourceKind::HeavyInput)d.slot=1;
  else if(source==SourceKind::SelectClass&&g_frame.input!=0)
    d.slot=g_frame.input==0xa0?1u:0u;
  if(source==SourceKind::Charge){
    if(d.charge!=1){g_kindRejects.fetch_add(1);return false;}d.kind=SwingClass::Charged;
  }else if(source==SourceKind::Swing&&d.kind==SwingClass::Unknown){
    g_kindRejects.fetch_add(1);return false;
  }
  if(!d.origin.equipped[d.slot].ordinary){g_kindRejects.fetch_add(1);return false;}
  // A canonical ordinary primary cannot trigger BC10B0's special slot
  // override. If primary is another category, preserve that original route.
  if(d.slot==0&&!d.origin.equipped[0].ordinary){g_kindRejects.fetch_add(1);return false;}
  return enabled()&&d.epoch==g_epoch.load()&&d.generation==g_generation.load();
}
bool sameDecision(const Decision& before,SourceKind source) noexcept {
  Decision after;
  return decision(source,after)&&before.epoch==after.epoch&&before.generation==after.generation&&
    before.phase.worldObject==after.phase.worldObject&&before.phase.rawPhase==after.phase.rawPhase&&
    before.state==after.state&&before.charge==after.charge&&before.sequence==after.sequence&&
    before.slot==after.slot&&sameOrigin(before.origin,after.origin);
}
template<std::size_t N> const CallSite* sourceSite(std::uintptr_t ra,const CallSite(&sites)[N]) noexcept {
  const auto base=g_base.load();
  for(const auto& s:sites){std::uintptr_t expected=0;
    if(checkedAddress(base,s.site.rva+5,expected)&&ra==expected&&bytesMatch(base,s.site))return &s;
  }
  return nullptr;
}
template<class F> F original(HookIndex index) noexcept {
  void* saved=g_original[index].load(std::memory_order_acquire);std::uintptr_t fallback=0;
  if(!saved&&checkedAddress(g_base.load(),kTargets[index].rva,fallback))saved=reinterpret_cast<void*>(fallback);
  return reinterpret_cast<F>(saved);
}
float observeCost(std::uintptr_t ra,void* player,void* proxy,std::uint8_t heavy,std::uint8_t empty) {
  const auto* s=sourceSite(ra,kCostSites);Decision before;
  bool eligible=s&&decision(s->kind,before)&&reinterpret_cast<std::uintptr_t>(player)==before.origin.local.player&&
    reinterpret_cast<std::uintptr_t>(proxy)==before.origin.equipped[before.slot].proxy&&heavy<=1&&empty<=1;
  if(eligible&&s->kind==SourceKind::Swing)eligible=heavy==static_cast<std::uint8_t>(before.state>=10);
  if(eligible&&s->kind==SourceKind::Charge)eligible=heavy==0&&empty==0;
  g_originalCalls[CostIndex].fetch_add(1);
  const float baseline=original<SwingCost>(CostIndex)(player,proxy,heavy,empty);
  if(!s){if(enabled())g_sourceRejects.fetch_add(1);return baseline;}
  if(!eligible||!bytesMatch(g_base.load(),s->site)||!sameDecision(before,s->kind))return baseline;
  if(!std::isfinite(baseline)||baseline<0.0f){g_invalid.fetch_add(1);return baseline;}
  if(baseline!=0.0f){g_costOverrides.fetch_add(1);if(before.kind!=SwingClass::Unknown)g_classCostOverrides[static_cast<unsigned>(before.kind)].fetch_add(1);}
  return 0.0f;
}
void observeDebit(std::uintptr_t ra,void* player,float amount,std::int32_t reason) {
  const auto* s=sourceSite(ra,kDebitSites);Decision before;
  const bool eligible=s&&reason==0&&std::isfinite(amount)&&amount>=0.0f&&decision(s->kind,before)&&
    reinterpret_cast<std::uintptr_t>(player)==before.origin.local.player;
  if(!s&&enabled())g_sourceRejects.fetch_add(1);
  if(eligible&&amount!=0.0f)g_debitOverrides.fetch_add(1);
  g_originalCalls[DebitIndex].fetch_add(1);
  // Original BD88F0 still owns modifiers/conditions/dispatch. Its final
  // CF0070 exits before touching current stamina when amount is zero.
  original<StaminaDebit>(DebitIndex)(player,eligible?0.0f:amount,reason);
}
float observeMaximum(std::uintptr_t ra,void* module) {
  const auto* s=sourceSite(ra,kMaximumSites);Decision before;
  const bool eligible=s&&decision(s->kind,before)&&reinterpret_cast<std::uintptr_t>(module)==before.origin.module;
  g_originalCalls[MaximumIndex].fetch_add(1);
  const float baseline=original<EffectiveMaximum>(MaximumIndex)(module);
  if(!s){if(enabled())g_sourceRejects.fetch_add(1);return baseline;}
  if(!eligible||!sameDecision(before,s->kind))return baseline;
  if(!std::isfinite(baseline)||baseline<0.0f){g_invalid.fetch_add(1);return baseline;}
  if(baseline!=0.0f)g_availabilityOverrides.fetch_add(1);
  return 0.0f;
}
void __fastcall tickDetour(void* controller){CallScope call;FrameScope frame(controller,0);g_originalCalls[TickIndex].fetch_add(1);original<MeleeTick>(TickIndex)(controller);}
void __fastcall inputDetour(void* controller,std::int32_t action,float value,std::uintptr_t opaque){
  CallScope call;FrameScope frame(controller,action);g_originalCalls[InputIndex].fetch_add(1);
  original<MeleeInput>(InputIndex)(controller,action,value,opaque);
}
float dispatchNativeCost(void* player,void* proxy,std::uint8_t heavy,std::uint8_t empty,
                         std::uintptr_t ra,std::uintptr_t si,std::uintptr_t di){
  CallScope call;const auto* s=sourceSite(ra,kCostSites);
  const auto controller=s?(s->kind==SourceKind::Charge?di:si):0;
  FrameScope origin(reinterpret_cast<void*>(controller),0);
  return observeCost(ra,player,proxy,heavy,empty);
}
void dispatchNativeDebit(void* player,float amount,std::int32_t reason,std::uintptr_t ra,
                         std::uintptr_t si,std::uintptr_t di){
  CallScope call;const auto* s=sourceSite(ra,kDebitSites);
  const auto controller=s?(s->kind==SourceKind::Charge?di:si):0;
  FrameScope origin(reinterpret_cast<void*>(controller),0);
  observeDebit(ra,player,amount,reason);
}
float dispatchNativeMaximum(void* module,std::uintptr_t ra,std::uintptr_t si,std::uintptr_t di,
                            std::uintptr_t bx,std::uintptr_t bp,std::uintptr_t stackToken){
  CallScope call;const auto* s=sourceSite(ra,kMaximumSites);
  std::uintptr_t controller=0;std::int32_t input=0;RawGateReceipt receipt;
  bool captured=s!=nullptr;
  if(s){switch(s->kind){
    case SourceKind::Queue:controller=si;break;
    case SourceKind::Charge:controller=di;break;
    case SourceKind::SelectClass:
      controller=bx;captured=bp<=1;input=bp==1?0xa0:0x9f;break; // DB9B70 stores DL in EBP.
    case SourceKind::LightInput:controller=bx;input=0x9f;break;
    case SourceKind::HeavyInput:controller=bx;input=0xa0;break;
    case SourceKind::RawCharge:
      receipt=takeRawReceipt(stackToken,reinterpret_cast<std::uintptr_t>(module));
      captured=receipt.valid;
      controller=captured?receipt.frame.origin.controller:0;input=receipt.frame.input;break;
    default:captured=false;break;
  }}
  FrameScope origin(reinterpret_cast<void*>(controller),input);
  if(!captured)g_frame.valid=false;
  if(s&&s->kind==SourceKind::RawCharge&&
    (!g_frame.valid||receipt.frame.epoch!=g_frame.epoch||receipt.frame.generation!=g_frame.generation||
     receipt.frame.worldObject!=g_frame.worldObject||receipt.frame.rawPhase!=g_frame.rawPhase||
     !sameOrigin(receipt.frame.origin,g_frame.origin)))g_frame.valid=false;
  const float result=observeMaximum(ra,module);
  if(s&&s->kind==SourceKind::RawCharge)clearRawReceipt(stackToken);
  return result;
}
bool rawGate(void* module,void* controller,void* player,std::uintptr_t stackToken=0) noexcept {
  clearRawReceipt(stackToken);
  FrameScope origin(controller,0); // Exact RBX captured at the native CMP, including asynchronous callers.
  g_rawComparisons.fetch_add(1);Decision d;
  if(!decision(SourceKind::RawCharge,d)||
    reinterpret_cast<std::uintptr_t>(module)!=d.origin.module||reinterpret_cast<std::uintptr_t>(controller)!=d.origin.controller||
    reinterpret_cast<std::uintptr_t>(player)!=d.origin.local.player)return false;
  std::uint8_t drained=0;
  if(!field(d.origin.module,0x20,drained))return false;
  // RBX becomes the module before DBB3AB, so that one native maximum call
  // consumes this same-thread, generation-bound predecessor receipt.
  if(stackToken!=0&&!storeRawReceipt(g_frame,d.origin.module,stackToken)){g_sourceRejects.fetch_add(1);return false;}
  if(drained!=0)g_rawOverrides.fetch_add(1);
  return true;
}
bool guards(std::uintptr_t base) noexcept {
  for(const auto& s:kTargets)if(!bytesMatch(base,s))return false;
  for(const auto& s:kSupport)if(!bytesMatch(base,s))return false;
  for(const auto& s:kCostSites)if(!bytesMatch(base,s.site))return false;
  for(const auto& s:kDebitSites)if(!bytesMatch(base,s.site))return false;
  for(const auto& s:kMaximumSites)if(!bytesMatch(base,s.site))return false;
  return hook_common::slotMatch(base,kControllerVptr,0x20,addresses::game::player::kOwnerGetterRva)&&
    hook_common::slotMatch(base,kStaminaVptr,0x20,addresses::game::player::kOwnerGetterRva)&&
    matchesNativeGuard(base,NativeGuardSite::LocalPlayerAnchor)&&
    matchesNativeGuard(base,NativeGuardSite::RopeOwnerGetter)&&
    matchesNativeGuard(base,NativeGuardSite::RawItemType)&&matchesNativeGuard(base,NativeGuardSite::ProxyItemType);
}
void clearAllRawReceipts() noexcept {
  hook_common::ExclusiveLock lock{g_receiptLock};
  for(auto& r:g_rawReceipts)r.valid=false;
}
bool cleanOwned() noexcept {
  return hook_common::cleanOwnedReverse(g_owned.data(),g_original.data(),kTargetCount,g_lastStatus,g_ownedCount,g_enabledCount);
}
}  // namespace

bool startStaminaHooks(HMODULE game,HMODULE self) noexcept {
  if(g_lifecycle.test_and_set(std::memory_order_acquire))return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycle};
  if(g_stopping.load(std::memory_order_acquire))return false;
  if(g_started.exchange(true))return g_state.load()==StaminaHookState::Running;
  g_state.store(StaminaHookState::Starting);
  const auto base=reinterpret_cast<std::uintptr_t>(game);
  g_base.store(base);
  if(!game||!self||!guards(base)||
     !hook_common::pinModule(self,reinterpret_cast<std::uintptr_t>(&startStaminaHooks))){
    g_state.store(StaminaHookState::Failed);return false;
  }
  g_pinned.store(true);hook_common::ExclusiveLock calls{g_calls};
  if(!hook_common::initGroupMinHook("stamina",g_lastStatus)){g_state.store(StaminaHookState::Failed);return false;}
  DyingLightStaminaGateContinue=reinterpret_cast<void*>(base+addresses::game::stamina::kGateContinueRva);
  DyingLightStaminaGateReject=reinterpret_cast<void*>(base+addresses::game::stamina::kGateRejectRva);
  void* targets[kTargetCount]{};
  for(std::size_t i=0;i<kTargetCount;++i)targets[i]=reinterpret_cast<void*>(base+kTargets[i].rva);
  void* detours[]={reinterpret_cast<void*>(&tickDetour),reinterpret_cast<void*>(&inputDetour),
    reinterpret_cast<void*>(&DyingLightStaminaCostEntry),reinterpret_cast<void*>(&DyingLightStaminaDebitEntry),
    reinterpret_cast<void*>(&DyingLightStaminaMaximumEntry),reinterpret_cast<void*>(&DyingLightStaminaDrainedStub)};
  static_assert(sizeof(detours)/sizeof(detours[0])==kTargetCount);
  const bool complete=hook_common::installOwned("stamina",g_owned.data(),g_original.data(),targets,detours,kTargetCount,
                                                g_lastStatus,g_ownedCount,g_enabledCount,false);
  if(!complete||g_stopping.load(std::memory_order_acquire)){
    const auto failure=g_lastStatus.load(std::memory_order_relaxed);
    cleanOwned();
    g_lastStatus.store(failure,std::memory_order_relaxed);
    g_state.store(StaminaHookState::Failed);return false;
  }
  g_originalGuarded.store(true,std::memory_order_release);
  g_epoch.fetch_add(1);g_state.store(StaminaHookState::Running);g_active.store(g_requested.load());return true;
}
bool stopStaminaHooks() noexcept {
  g_stopping.store(true,std::memory_order_release);g_active.store(false,std::memory_order_release);g_epoch.fetch_add(1);
  clearAllRawReceipts();
  if(g_lifecycle.test_and_set(std::memory_order_acquire))return false;
  hook_common::LifecycleGuard lifecycle{g_lifecycle};
  if(g_state.load()==StaminaHookState::NeverStarted||g_state.load()==StaminaHookState::Stopped)return true;
  g_state.store(StaminaHookState::Stopping);
  if(!TryAcquireSRWLockExclusive(&g_calls))return false;
  const bool ok=cleanOwned();ReleaseSRWLockExclusive(&g_calls);
  if(ok){g_originalGuarded.store(false);g_state.store(StaminaHookState::Stopped);}return ok;
}
void setStaminaHooksActive(bool active) noexcept {
  g_requested.store(active,std::memory_order_release);g_epoch.fetch_add(1);
  clearAllRawReceipts();
  g_active.store(active&&!g_stopping.load()&&g_state.load()==StaminaHookState::Running,std::memory_order_release);
}
bool resetStaminaHookGeneration(std::uint64_t generation, GenerationChange) noexcept {
  if(g_state.load()==StaminaHookState::Stopping)return false;
  g_generation.store(generation,std::memory_order_release);g_epoch.fetch_add(1);
  clearAllRawReceipts();
  return true;
}
StaminaHookDiagnostics staminaHookDiagnostics() noexcept {
  StaminaHookDiagnostics d;
  const auto tickCalls = g_originalCalls[TickIndex].load();
  const auto inputCalls = g_originalCalls[InputIndex].load();
  const auto costCalls = g_originalCalls[CostIndex].load();
  const auto debitCalls = g_originalCalls[DebitIndex].load();
  const auto maxCalls = g_originalCalls[MaximumIndex].load();
  hook_common::fillCommonDiagnostics(d, g_state, enabled(), g_pinned, g_ownedCount, g_enabledCount,
                                     g_inFlight, g_lastStatus, tickCalls+inputCalls+costCalls+debitCalls+maxCalls);
  d.hookWired=d.state==StaminaHookState::Running&&g_originalGuarded.load()&&d.ownedTargets==kTargetCount&&d.enabledTargets==kTargetCount;
  d.costPathBound=d.hookWired;d.debitPathBound=d.hookWired;d.availabilityPathBound=d.hookWired;d.rawDrainedGateBound=d.hookWired;
  d.generation=g_generation.load();d.epoch=g_epoch.load();
  d.tickOriginalCalls=tickCalls;d.inputOriginalCalls=inputCalls;d.costOriginalCalls=costCalls;
  d.debitOriginalCalls=debitCalls;d.maximumOriginalCalls=maxCalls;
  d.costOverrides=g_costOverrides.load();d.debitOverrides=g_debitOverrides.load();d.availabilityOverrides=g_availabilityOverrides.load();
  d.rawGateComparisons=g_rawComparisons.load();d.rawGateOverrides=g_rawOverrides.load();
  d.lightCostOverrides=g_classCostOverrides[0].load();d.heavyCostOverrides=g_classCostOverrides[1].load();d.chargedCostOverrides=g_classCostOverrides[2].load();
  d.sourceRejects=g_sourceRejects.load();d.kindRejects=g_kindRejects.load();d.unknownPhaseSkips=g_unknown.load();d.staleFrameSkips=g_stale.load();d.invalidValueSkips=g_invalid.load();return d;
}
}  // namespace dying_light::runtime

extern "C" float DyingLightStaminaCostDispatch(void* player,void* proxy,std::uint8_t heavy,std::uint8_t empty,
  std::uintptr_t ra,std::uintptr_t si,std::uintptr_t di){
  using namespace dying_light::runtime;return dispatchNativeCost(player,proxy,heavy,empty,ra,si,di);
}
extern "C" void DyingLightStaminaDebitDispatch(void* player,float amount,std::int32_t reason,
  std::uintptr_t ra,std::uintptr_t si,std::uintptr_t di){
  using namespace dying_light::runtime;dispatchNativeDebit(player,amount,reason,ra,si,di);
}
extern "C" float DyingLightStaminaMaximumDispatch(void* module,std::uintptr_t ra,std::uintptr_t si,
  std::uintptr_t di,std::uintptr_t bx,std::uintptr_t bp,std::uintptr_t stackToken){
  using namespace dying_light::runtime;return dispatchNativeMaximum(module,ra,si,di,bx,bp,stackToken);
}
extern "C" void DyingLightStaminaGateBegin() noexcept {
  using namespace dying_light::runtime;
  if(g_depth++==0)AcquireSRWLockShared(&g_calls);g_inFlight.fetch_add(1);
}
extern "C" bool DyingLightStaminaGateDecision(void* module,void* controller,void* player,std::uintptr_t stackToken) noexcept {
  using namespace dying_light::runtime;return rawGate(module,controller,player,stackToken);
}
extern "C" void DyingLightStaminaGateEnd() noexcept {
  using namespace dying_light::runtime;g_inFlight.fetch_sub(1);if(--g_depth==0)ReleaseSRWLockShared(&g_calls);
}
