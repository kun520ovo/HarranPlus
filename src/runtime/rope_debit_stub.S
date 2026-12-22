.text
.extern DyingLightAdjustRopeCost
.extern DyingLightRopeDebitTrampoline
.globl DyingLightRopeDebitStub
.def DyingLightRopeDebitStub; .scl 2; .type 32; .endef
.seh_proc DyingLightRopeDebitStub
DyingLightRopeDebitStub:
  # 此处是已核验的函数中段：原 RSP 16-byte 对齐。使用固定帧与 .seh_proc 确保 Win64 SEH 栈展开完整。
  leaq -0xe0(%rsp), %rsp
  .seh_stackalloc 0xe0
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
  movq %rdi, %rcx
  movss %xmm7, %xmm1
  call DyingLightAdjustRopeCost
  # 仅低 32-bit 成本改变；其他 XMM7 数据与原 flags 保持。
  movss %xmm0, %xmm7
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
  leaq 0xe0(%rsp), %rsp
  # 重放原 MOVSS/SUBSS/COMISS/MOVSS，后续 JA 使用原 COMISS 产生的新 flags。
  jmp *DyingLightRopeDebitTrampoline(%rip)
.seh_endproc
