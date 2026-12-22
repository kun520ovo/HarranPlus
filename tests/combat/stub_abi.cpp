#include "../../src/runtime/combat_hooks.cpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstddef>
struct Observation {
  std::uint64_t rax,rcx,rdx,r8,r9,r10,r11,flags;
  float scalar,elapsed;
  std::uint64_t padding;
  std::uint32_t xmm[8][4];
};
static_assert(offsetof(Observation,xmm)==0x50);
extern "C" void DleUvAcceptedDriver(void*,void*,float,std::uint32_t,Observation*);
extern "C" void DleUvAcceptedReturn();
__asm__(R"(
.text
.globl DleUvAcceptedDriver
.def DleUvAcceptedDriver; .scl 2; .type 32; .endef
DleUvAcceptedDriver:
  pushq %rbp
  pushq %rdi
  pushq %r14
  subq $0x60, %rsp
  movdqu %xmm6, 0x20(%rsp)
  movdqu %xmm7, 0x30(%rsp)
  movq 0xa0(%rsp), %rax
  movq %rax, 0x40(%rsp)
  movq %rcx, %rdi
  movq %rdx, %rbp
  movl %r9d, %r14d
  movdqu DleUvAcceptedPattern(%rip), %xmm0
  movss %xmm2, %xmm0
  movdqu DleUvAcceptedPattern(%rip), %xmm1
  movdqu DleUvAcceptedPattern(%rip), %xmm2
  movdqu DleUvAcceptedPattern(%rip), %xmm3
  movdqu DleUvAcceptedPattern(%rip), %xmm4
  movdqu DleUvAcceptedPattern(%rip), %xmm5
  movdqu DleUvAcceptedPattern(%rip), %xmm6
  movdqu DleUvAcceptedPattern(%rip), %xmm7
  movl $0x11223344, %eax
  movl $0x22334455, %ecx
  movl $0x33445566, %edx
  movl $0x44556677, %r8d
  movl $0x55667788, %r9d
  movl $0x66778899, %r10d
  movl $0x778899aa, %r11d
  cmpl %eax, %eax
  jmp DyingLightUvAcceptedStub
.globl DleUvAcceptedReturn
.def DleUvAcceptedReturn; .scl 2; .type 32; .endef
DleUvAcceptedReturn:
  movq %r11, 0x10(%rsp)
  movq 0x40(%rsp), %r11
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
  movss %xmm0, 0x40(%r11)
  movdqu %xmm0, 0x50(%r11)
  movss 0x4bc(%rdi), %xmm0
  movss %xmm0, 0x44(%r11)
  movdqu %xmm1, 0x60(%r11)
  movdqu %xmm2, 0x70(%r11)
  movdqu %xmm3, 0x80(%r11)
  movdqu %xmm4, 0x90(%r11)
  movdqu %xmm5, 0xa0(%r11)
  movdqu %xmm6, 0xb0(%r11)
  movdqu %xmm7, 0xc0(%r11)
  movdqu 0x20(%rsp), %xmm6
  movdqu 0x30(%rsp), %xmm7
  leaq 0x60(%rsp), %rsp
  popq %r14
  popq %rdi
  popq %rbp
  ret
.section .rdata,"dr"
.balign 16
DleUvAcceptedPattern:
  .long 0x01234567,0x89abcdef,0x10203040,0x50607080
)");
int main(){
  using namespace dying_light::runtime;
  unsigned checks=0;auto check=[&](bool v){assert(v);++checks;};
  DyingLightUvAcceptedContinuation=reinterpret_cast<void*>(&DleUvAcceptedReturn);
  const std::uint32_t pattern[]={0x01234567,0x89abcdef,0x10203040,0x50607080};
  std::array<unsigned char,0x600> module{},packet{};
  for(const float scalar:{0.0f,2.25f}){
    float elapsed=3.0f;std::memcpy(module.data()+0x4bc,&elapsed,4);Observation out{};
    DleUvAcceptedDriver(module.data(),packet.data(),scalar,1u<<22,&out);
    float stored=0;std::memcpy(&stored,module.data()+0x4c0,4);
    check(stored==scalar);check(out.scalar==scalar);check(out.elapsed==0.0f);
    check(out.rax==0x11223344&&out.rcx==0x22334455&&out.rdx==0x33445566);
    check(out.r8==0x44556677&&out.r9==0x55667788&&out.r10==0x66778899&&out.r11==0x778899aa);
    check((out.flags&0x8d5)==0x44);
    check(std::memcmp(out.xmm[0]+1,pattern+1,12)==0);
    for(unsigned i=1;i<8;++i)check(std::memcmp(out.xmm[i],pattern,16)==0);
    check(g_depth==0&&g_inFlight.load()==0);check(g_uvNativeWrites.load()==0); // 无producer/hit TLS，只有原STORE无归因。
  }
  DyingLightUvAcceptedContinuation=nullptr;
  std::printf("actual native-write ASM stores/register/flags/XMM assertions: %u passed; synthetic only\n",checks);
}
