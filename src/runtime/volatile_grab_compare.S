// Original site D23212: COMISS XMM6,XMM0; MOVAPS XMM6,[RSP+20].
// Gate stack is 16-byte aligned here. Preserve volatile registers around the
// C++ helper and return to the ORIGINAL JA so its exact comparison survives.
.text
.globl DyingLightVolatileGrabCompareStub
.def DyingLightVolatileGrabCompareStub; .scl 2; .type 32; .endef
.seh_proc DyingLightVolatileGrabCompareStub
DyingLightVolatileGrabCompareStub:
  leaq -0xc0(%rsp), %rsp
  .seh_stackalloc 0xc0
  .seh_endprologue
  movq %rax, 0x20(%rsp)
  movq %rcx, 0x28(%rsp)
  movq %rdx, 0x30(%rsp)
  movq %r8, 0x38(%rsp)
  movq %r9, 0x40(%rsp)
  movq %r10, 0x48(%rsp)
  movq %r11, 0x50(%rsp)
  movdqu %xmm0, 0x60(%rsp)
  movdqu %xmm1, 0x70(%rsp)
  movdqu %xmm2, 0x80(%rsp)
  movdqu %xmm3, 0x90(%rsp)
  movdqu %xmm4, 0xa0(%rsp)
  movdqu %xmm5, 0xb0(%rsp)
  movq %rbx, %rcx
  movaps %xmm0, %xmm1
  movaps %xmm6, %xmm2
  call DyingLightVolatileGrabThreshold
  movdqu 0xb0(%rsp), %xmm5
  movss %xmm0, 0x60(%rsp)
  movdqu 0x60(%rsp), %xmm0
  movdqu 0x70(%rsp), %xmm1
  movdqu 0x80(%rsp), %xmm2
  movdqu 0x90(%rsp), %xmm3
  movdqu 0xa0(%rsp), %xmm4
  movq 0x20(%rsp), %rax
  movq 0x28(%rsp), %rcx
  movq 0x30(%rsp), %rdx
  movq 0x38(%rsp), %r8
  movq 0x40(%rsp), %r9
  movq 0x48(%rsp), %r10
  movq 0x50(%rsp), %r11
  leaq 0xc0(%rsp), %rsp
  comiss %xmm0, %xmm6
  movaps 0x20(%rsp), %xmm6
  jmp *DyingLightVolatileGrabCompareContinue(%rip)
.seh_endproc
