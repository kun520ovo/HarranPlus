#include "../../src/runtime/volatile_grab_hooks.cpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstddef>
#include <limits>

struct Observation {std::uint64_t regs[7],flags,rbx,rdi;std::uint32_t xmm[8][4];};
static_assert(offsetof(Observation,xmm)==0x50);
extern "C" void VolatileCompareDriver(void*,float,float,Observation*);
extern "C" void VolatileCompareReturn();
__asm__(R"(
.text
.globl VolatileCompareDriver
.def VolatileCompareDriver; .scl 2; .type 32; .endef
VolatileCompareDriver:
  pushq %rbx
  pushq %rdi
  subq $0x88, %rsp
  movdqu %xmm6, 0x30(%rsp)
  movdqu %xmm7, 0x40(%rsp)
  movq %r9, 0x50(%rsp)
  movss %xmm1, 0x60(%rsp)
  movss %xmm2, 0x64(%rsp)
  movq %rcx, %rbx
  movl $0x12345678, %edi
  movdqu VolatilePattern(%rip), %xmm0
  movss %xmm1, %xmm0
  movdqu VolatilePattern(%rip), %xmm1
  movdqu VolatilePattern(%rip), %xmm2
  movdqu VolatilePattern(%rip), %xmm3
  movdqu VolatilePattern(%rip), %xmm4
  movdqu VolatilePattern(%rip), %xmm5
  movdqu VolatilePattern(%rip), %xmm6
  movdqu %xmm6, 0x20(%rsp)
  movss 0x64(%rsp), %xmm6
  movdqu VolatilePattern(%rip), %xmm7
  movl $0x11223344, %eax
  movl $0x22334455, %ecx
  movl $0x33445566, %edx
  movl $0x44556677, %r8d
  movl $0x55667788, %r9d
  movl $0x66778899, %r10d
  movl $0x778899aa, %r11d
  jmp DyingLightVolatileGrabCompareStub
.globl VolatileCompareReturn
.def VolatileCompareReturn; .scl 2; .type 32; .endef
VolatileCompareReturn:
  movq %r11, 0x10(%rsp)
  movq 0x50(%rsp), %r11
  movq %rax, 0x00(%r11)
  movq %rcx, 0x08(%r11)
  movq %rdx, 0x10(%r11)
  movq %r8, 0x18(%r11)
  movq %r9, 0x20(%r11)
  movq %r10, 0x28(%r11)
  movq 0x10(%rsp), %rax
  movq %rax, 0x30(%r11)
  pushfq
  popq %rax
  movq %rax, 0x38(%r11)
  movq %rbx, 0x40(%r11)
  movq %rdi, 0x48(%r11)
  movdqu %xmm0, 0x50(%r11)
  movdqu %xmm1, 0x60(%r11)
  movdqu %xmm2, 0x70(%r11)
  movdqu %xmm3, 0x80(%r11)
  movdqu %xmm4, 0x90(%r11)
  movdqu %xmm5, 0xa0(%r11)
  movdqu %xmm6, 0xb0(%r11)
  movdqu %xmm7, 0xc0(%r11)
  movdqu 0x30(%rsp), %xmm6
  movdqu 0x40(%rsp), %xmm7
  leaq 0x88(%rsp), %rsp
  popq %rdi
  popq %rbx
  ret
.section .rdata,"dr"
.balign 16
VolatilePattern:
  .long 0x01234567,0x89abcdef,0x10203040,0x50607080
)");

int main(){
  using namespace dying_light::runtime;
  unsigned checks=0;auto check=[&](bool v){if(!v)std::fprintf(stderr,"ABI failed check=%u\n",checks);assert(v);++checks;};
  constexpr std::uint64_t regs[]={0x11223344,0x22334455,0x33445566,0x44556677,0x55667788,0x66778899,0x778899aa};
  constexpr std::uint32_t pattern[]={0x01234567,0x89abcdef,0x10203040,0x50607080};
  DyingLightVolatileGrabCompareContinue=reinterpret_cast<void*>(&VolatileCompareReturn);
  void* player=reinterpret_cast<void*>(0x12345000);
  for(unsigned mode=0;mode<5;++mode){
    g_state.store(mode==4?VolatileGrabHookState::Stopped:VolatileGrabHookState::Running);
    g_active.store(mode!=3);g_stopping.store(mode==4);g_generation.store(10);
    g_context={mode==0?nullptr:player,mode==2?9u:10u};
    for(float threshold:{0.5f,0.4f,0.0f,-0.5f,1.0f,std::numeric_limits<float>::quiet_NaN()}){
      float expected=threshold;if(mode==1&&std::isfinite(threshold))expected=threshold>=0.5f?1.0f:threshold+0.5f;
      for(float sample:{0.0f,0.4f,0.5f,0.9f,1.0f}){
        Observation out{};VolatileCompareDriver(player,threshold,sample,&out);
        for(unsigned i=0;i<7;++i)check(out.regs[i]==regs[i]);
        check(out.rbx==reinterpret_cast<std::uintptr_t>(player));check(out.rdi==0x12345678);
        float actual=0;std::memcpy(&actual,&out.xmm[0][0],4);check(std::isnan(expected)?std::isnan(actual):actual==expected);
        for(unsigned j=1;j<4;++j)check(out.xmm[0][j]==pattern[j]);
        for(unsigned i=1;i<8;++i)for(unsigned j=0;j<4;++j)check(out.xmm[i][j]==pattern[j]);
        const std::uint64_t flags=std::isnan(expected)?0x45:sample<expected?1:sample==expected?0x40:0;
        check((out.flags&0x8d5)==flags); // OF,SF,AF=0 and ZF/PF/CF from original COMISS.
      }
    }
  }
  std::printf("PASS volatile_grab_compare_abi checks=%u actual_production_stub=1 gpr_xmm_flags=1 stale_disabled_stopped_no_outer_scope=1\n",checks);
}
