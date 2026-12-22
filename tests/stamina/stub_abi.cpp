#include "fixture.hpp"
#include <cstddef>
using namespace stamina_test;
struct Observation {
  std::uint64_t reg[8],flags,beforeRsp,afterRsp;
  std::uint32_t mxcsr,branch,xmm[8][4];
};
static_assert(offsetof(Observation,flags)==0x40&&offsetof(Observation,xmm)==0x60);
extern "C" void DleStaminaGateDriver(void*,void*,void*,Observation*);
extern "C" void DleStaminaGatePass();
extern "C" void DleStaminaGateReject();
__asm__(R"(
.text
.globl DleStaminaGateDriver
.def DleStaminaGateDriver; .scl 2; .type 32; .endef
.seh_proc DleStaminaGateDriver
DleStaminaGateDriver:
  pushq %rbx
  .seh_pushreg %rbx
  pushq %rbp
  .seh_pushreg %rbp
  pushq %r12
  .seh_pushreg %r12
  subq $0xa0,%rsp
  .seh_stackalloc 0xa0
  .seh_endprologue
  movdqu %xmm6,0x20(%rsp)
  movdqu %xmm7,0x30(%rsp)
  movq %r9,0x40(%rsp)
  stmxcsr 0x50(%rsp)
  ldmxcsr DleStaminaMxcsr(%rip)
  movq %rdx,%rbx
  movq %rcx,%rdx
  movq %r8,%rax
  movq %rsp,0x48(%r9)
  movdqu DleStaminaPattern(%rip),%xmm0
  movdqu DleStaminaPattern(%rip),%xmm1
  movdqu DleStaminaPattern(%rip),%xmm2
  movdqu DleStaminaPattern(%rip),%xmm3
  movdqu DleStaminaPattern(%rip),%xmm4
  movdqu DleStaminaPattern(%rip),%xmm5
  movdqu DleStaminaPattern(%rip),%xmm6
  movdqu DleStaminaPattern(%rip),%xmm7
  movl $0x22334455,%ecx
  movl $0x44556677,%r8d
  movl $0x55667788,%r9d
  movl $0x66778899,%r10d
  movl $0x778899aa,%r11d
  cmpl %eax,%eax
  jmp DyingLightStaminaDrainedStub
.globl DleStaminaGatePass
.def DleStaminaGatePass; .scl 2; .type 32; .endef
DleStaminaGatePass:
  movq %r11,0x10(%rsp)
  movq 0x40(%rsp),%r11
  movl $1,0x5c(%r11)
  jmp DleStaminaGateCapture
.globl DleStaminaGateReject
.def DleStaminaGateReject; .scl 2; .type 32; .endef
DleStaminaGateReject:
  movq %r11,0x10(%rsp)
  movq 0x40(%rsp),%r11
  movl $0,0x5c(%r11)
DleStaminaGateCapture:
  movq %rax,0x00(%r11)
  movq %rcx,0x08(%r11)
  movq %rdx,0x10(%r11)
  movq %r8,0x18(%r11)
  movq %r9,0x20(%r11)
  movq %r10,0x28(%r11)
  movq 0x10(%rsp),%rax
  movq %rax,0x30(%r11)
  movq %rbx,0x38(%r11)
  pushfq
  popq %rax
  movq %rax,0x40(%r11)
  movq %rsp,0x50(%r11)
  stmxcsr 0x58(%r11)
  movdqu %xmm0,0x60(%r11)
  movdqu %xmm1,0x70(%r11)
  movdqu %xmm2,0x80(%r11)
  movdqu %xmm3,0x90(%r11)
  movdqu %xmm4,0xa0(%r11)
  movdqu %xmm5,0xb0(%r11)
  movdqu %xmm6,0xc0(%r11)
  movdqu %xmm7,0xd0(%r11)
  movdqu 0x20(%rsp),%xmm6
  movdqu 0x30(%rsp),%xmm7
  ldmxcsr 0x50(%rsp)
  leaq 0xa0(%rsp),%rsp
  popq %r12
  popq %rbp
  popq %rbx
  ret
.seh_endproc
.section .rdata,"dr"
.balign 16
DleStaminaPattern:
  .long 0x01234567,0x89abcdef,0x10203040,0x50607080
DleStaminaMxcsr:
  .long 0x1fbf
)");
int main(){
  Fixture f;unsigned checks=0;auto check=[&](bool ok){if(!ok)std::fprintf(stderr,"stamina ASM check %u failed\n",checks+1);assert(ok);++checks;};
  const std::uint32_t pattern[]={0x01234567,0x89abcdef,0x10203040,0x50607080};
  DyingLightStaminaGateContinue=reinterpret_cast<void*>(&DleStaminaGatePass);DyingLightStaminaGateReject=reinterpret_cast<void*>(&DleStaminaGateReject);
  for(const auto phase:{6u,1u,8u})for(const std::uint8_t drained:{0u,1u,255u}){
    f.reset();put32(f.world,0x90,phase);put8(f.module,0x20,drained);putFloat(f.module,0x10,0.0f);
    std::array<std::uint8_t,40> before{};std::memcpy(before.data(),reinterpret_cast<const void*>(f.module),before.size());Observation out{};
    f.tick([&]{DleStaminaGateDriver(reinterpret_cast<void*>(f.module),reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.player),&out);});
    const bool overridden=phase==6&&drained==1;
    const bool pass=drained==0||overridden;
    check(out.branch==static_cast<unsigned>(pass));
    check(out.reg[0]==f.player&&out.reg[1]==0x22334455&&out.reg[2]==f.module&&out.reg[7]==f.controller);
    check(out.reg[3]==0x44556677&&out.reg[4]==0x55667788&&out.reg[5]==0x66778899&&out.reg[6]==0x778899aa);
    const auto arithmetic=drained==0||overridden?0x44u:drained==255?0x84u:0u;
    check((out.flags&0x8d5u)==arithmetic);check(out.beforeRsp==out.afterRsp&&(out.beforeRsp&15u)==0);
    check(out.mxcsr==0x1fbfu);
    for(unsigned i=0;i<8;++i)check(std::memcmp(out.xmm[i],pattern,16)==0);
    check(std::memcmp(before.data(),reinterpret_cast<const void*>(f.module),before.size())==0);
    check(mock.maximumCalls==0); // Raw predecessor reads only; no extra native maximum call.
  }
  // Invalid actual Max denies raw override before original CMP, including
  // a drained boolean that otherwise passes at Night.
  for(const float value:{-1.0f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
    f.reset();put8(f.module,0x20,1);putFloat(f.maxNode,8,value);Observation out{};
    f.tick([&]{DleStaminaGateDriver(reinterpret_cast<void*>(f.module),reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.player),&out);});check(out.branch==0&&(out.flags&0x8d5u)==0);
  }
  DyingLightStaminaGateContinue=nullptr;DyingLightStaminaGateReject=nullptr;
  std::printf("production drained ASM flags/GPR/XMM/MXCSR/stack assertions: %u passed; game_calls=0\n",checks);
}
