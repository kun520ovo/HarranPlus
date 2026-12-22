#pragma once
// Execute the original five-byte CALL and its guarded post-call window in a
// self-owned image. No outer Tick/Input frame is seeded. The production entry
// stubs must obtain their controller from actual native nonvolatile registers.
extern "C" float DleStaminaInvokeCostSource(void*,void*,std::uint8_t,std::uint8_t,void*,void*);
extern "C" void DleStaminaCostSourceReturn();
extern "C" void DleStaminaInvokeDebitSource(void*,float,std::int32_t,void*,void*);
extern "C" void DleStaminaDebitSourceReturn();
extern "C" float DleStaminaInvokeMaximumSource(void*,void*,void*,std::uintptr_t,std::uintptr_t);
extern "C" void DleStaminaMaximumSourceReturn();
__asm__(R"(
.text
.globl DleStaminaInvokeCostSource
.def DleStaminaInvokeCostSource; .scl 2; .type 32; .endef
.seh_proc DleStaminaInvokeCostSource
DleStaminaInvokeCostSource:
  pushq %rsi
  .seh_pushreg %rsi
  pushq %rdi
  .seh_pushreg %rdi
  subq $0x48,%rsp
  .seh_stackalloc 0x48
  movdqu %xmm6,0x20(%rsp)
  .seh_savexmm %xmm6,0x20
  movdqu %xmm7,0x30(%rsp)
  .seh_savexmm %xmm7,0x30
  .seh_endprologue
  movq 0x80(%rsp),%rsi
  movq %rsi,%rdi
  movq 0x88(%rsp),%rax
  jmp *%rax
.globl DleStaminaCostSourceReturn
.def DleStaminaCostSourceReturn; .scl 2; .type 32; .endef
DleStaminaCostSourceReturn:
  movdqu 0x20(%rsp),%xmm6
  movdqu 0x30(%rsp),%xmm7
  leaq 0x48(%rsp),%rsp
  popq %rdi
  popq %rsi
  ret
.seh_endproc
.globl DleStaminaInvokeDebitSource
.def DleStaminaInvokeDebitSource; .scl 2; .type 32; .endef
.seh_proc DleStaminaInvokeDebitSource
DleStaminaInvokeDebitSource:
  pushq %rsi
  .seh_pushreg %rsi
  pushq %rdi
  .seh_pushreg %rdi
  subq $0x48,%rsp
  .seh_stackalloc 0x48
  movdqu %xmm8,0x20(%rsp)
  .seh_savexmm %xmm8,0x20
  .seh_endprologue
  movq %r9,%rsi
  movq %rsi,%rdi
  movq 0x80(%rsp),%rax
  jmp *%rax
.globl DleStaminaDebitSourceReturn
.def DleStaminaDebitSourceReturn; .scl 2; .type 32; .endef
DleStaminaDebitSourceReturn:
  movdqu 0x20(%rsp),%xmm8
  leaq 0x48(%rsp),%rsp
  popq %rdi
  popq %rsi
  ret
.seh_endproc
.globl DleStaminaInvokeMaximumSource
.def DleStaminaInvokeMaximumSource; .scl 2; .type 32; .endef
.seh_proc DleStaminaInvokeMaximumSource
DleStaminaInvokeMaximumSource:
  pushq %rsi
  .seh_pushreg %rsi
  pushq %rdi
  .seh_pushreg %rdi
  pushq %rbx
  .seh_pushreg %rbx
  pushq %rbp
  .seh_pushreg %rbp
  subq $0x58,%rsp
  .seh_stackalloc 0x58
  movdqu %xmm6,0x20(%rsp)
  .seh_savexmm %xmm6,0x20
  movdqu %xmm7,0x30(%rsp)
  .seh_savexmm %xmm7,0x30
  movdqu %xmm8,0x40(%rsp)
  .seh_savexmm %xmm8,0x40
  .seh_endprologue
  movq %r8,%r11
  movq 0xa0(%rsp),%rbp
  movq %rdx,%rsi
  movq %rdx,%rdi
  movq %rcx,%rbx
  testq %r9,%r9
  jz 1f
  movq %rdx,%rbx
  movq %rcx,%rdi
1:
  xorps %xmm6,%xmm6
  xorps %xmm7,%xmm7
  jmp *%r11
.globl DleStaminaMaximumSourceReturn
.def DleStaminaMaximumSourceReturn; .scl 2; .type 32; .endef
DleStaminaMaximumSourceReturn:
  movdqu 0x20(%rsp),%xmm6
  movdqu 0x30(%rsp),%xmm7
  movdqu 0x40(%rsp),%xmm8
  leaq 0x58(%rsp),%rsp
  popq %rbp
  popq %rbx
  popq %rdi
  popq %rsi
  ret
.seh_endproc
)");

namespace stamina_test {
inline void prepareEntrySources(Fixture& f){
  jump(f.base+0xbbc2e0,reinterpret_cast<void*>(&DyingLightStaminaCostEntry));
  jump(f.base+0xbd88f0,reinterpret_cast<void*>(&DyingLightStaminaDebitEntry));
  jump(f.base+0xcefed0,reinterpret_cast<void*>(&DyingLightStaminaMaximumEntry));
  for(const auto& s:kCostSites){std::memcpy(f.image+s.site.rva,s.site.bytes,s.site.size);jump(f.base+s.site.rva+s.site.size,reinterpret_cast<void*>(&DleStaminaCostSourceReturn));}
  for(const auto& s:kDebitSites){std::memcpy(f.image+s.site.rva,s.site.bytes,s.site.size);jump(f.base+s.site.rva+s.site.size,reinterpret_cast<void*>(&DleStaminaDebitSourceReturn));}
  for(const auto& s:kMaximumSites){std::memcpy(f.image+s.site.rva,s.site.bytes,s.site.size);jump(f.base+s.site.rva+s.site.size,reinterpret_cast<void*>(&DleStaminaMaximumSourceReturn));}
  // Some original branch destinations are only five/eight bytes apart.
  // Use compact rel32 jumps, not overlapping twelve-byte absolute stubs.
  jump(f.base+0x2000,reinterpret_cast<void*>(&DleStaminaMaximumSourceReturn));
  for(const std::uintptr_t rva:{0xdc816bu,0xdc813cu,0xdbfb8du,0xdbfb85u,0xdbfcd4u,0xdbfcd9u,
      0xdb9c7eu,0xdb9c14u,0xdbb3c8u,0xdc6723u,0xdc6994u}){
    std::uint8_t code[5]={0xe9};const auto displacement=static_cast<std::int32_t>(0x2000-rva-5);
    std::memcpy(code+1,&displacement,4);std::memcpy(f.image+rva,code,5);
  }
  FlushInstructionCache(GetCurrentProcess(),f.image,0x1c20000);
}
inline float actualCostSource(Fixture& f,bool charge,std::uint8_t heavy=0,std::uint8_t empty=0,void* controller=nullptr,void* player=nullptr,void* proxy=nullptr){
  return DleStaminaInvokeCostSource(player?player:reinterpret_cast<void*>(f.player),proxy?proxy:f.proxy(),heavy,empty,
    controller?controller:reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.base+(charge?0xdbfb01:0xdc80db)));
}
inline void actualDebitSource(Fixture& f,float amount,bool charge=false,std::int32_t reason=0,void* controller=nullptr,void* player=nullptr){
  DleStaminaInvokeDebitSource(player?player:reinterpret_cast<void*>(f.player),amount,reason,
    controller?controller:reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.base+(charge?0xdbfb45:0xdc80fa)));
}
inline float actualMaximumSource(Fixture& f,std::size_t index,void* controller=nullptr,std::uintptr_t heavy=0,void* module=nullptr){
  assert(index<7);const auto kind=kMaximumSites[index].kind;
  const auto bxController=kind==SourceKind::SelectClass||kind==SourceKind::LightInput||kind==SourceKind::HeavyInput;
  return DleStaminaInvokeMaximumSource(module?module:reinterpret_cast<void*>(f.module),controller?controller:reinterpret_cast<void*>(f.controller),
    reinterpret_cast<void*>(f.base+kMaximumSites[index].site.rva),bxController?1u:0u,heavy);
}
}
