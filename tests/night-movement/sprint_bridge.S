.text
.extern DyingLightMovementSprintStub
.extern MovementTestState
.globl MovementTestSprint
.def MovementTestSprint; .scl 2; .type 32; .endef
MovementTestSprint:
  pushq %rbx
  pushq %r15
  subq $0x28, %rsp
  movq %rcx, %rbx
  movq %r9, %r15
  movss %xmm2, 0x20(%rsp)
  pcmpeqd %xmm0, %xmm0
  movdqa %xmm0, %xmm1
  movdqa %xmm0, %xmm2
  movdqa %xmm0, %xmm3
  movdqa %xmm0, %xmm4
  movdqa %xmm0, %xmm5
  movss 0x20(%rsp), %xmm0
  # MOVSS from memory clears high bits; restore the sentinel via register form.
  movss %xmm0, %xmm1
  movdqa %xmm1, %xmm0
  pcmpeqd %xmm1, %xmm1
  movabsq $0x123456789abcdef0, %rax
  movabsq $0x23456789abcdef01, %rcx
  movabsq $0x3456789abcdef012, %r8
  movabsq $0x456789abcdef0123, %r9
  movabsq $0x56789abcdef01234, %r10
  movabsq $0x6789abcdef012345, %r11
  cmpq %rax, %rax
  jmp DyingLightMovementSprintStub
.globl MovementTestSprintReplay
.def MovementTestSprintReplay; .scl 2; .type 32; .endef
MovementTestSprintReplay:
  movq %rax, MovementTestState(%rip)
  movq %rcx, MovementTestState+8(%rip)
  movq %rdx, MovementTestState+16(%rip)
  movq %r8, MovementTestState+24(%rip)
  movq %r9, MovementTestState+32(%rip)
  movq %r10, MovementTestState+40(%rip)
  movq %r11, MovementTestState+48(%rip)
  pushfq
  popq MovementTestState+56(%rip)
  movdqu %xmm0, MovementTestState+64(%rip)
  movdqu %xmm1, MovementTestState+80(%rip)
  movdqu %xmm2, MovementTestState+96(%rip)
  movdqu %xmm3, MovementTestState+112(%rip)
  movdqu %xmm4, MovementTestState+128(%rip)
  movdqu %xmm5, MovementTestState+144(%rip)
  addq $0x28, %rsp
  popq %r15
  popq %rbx
  ret
