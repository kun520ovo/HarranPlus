.text
.extern DyingLightRopeDebitStub
.extern DyingLightRopeDebitTrampoline
.globl TestRopeBridge
.def TestRopeBridge; .scl 2; .type 32; .endef
TestRopeBridge:
  pushq %rdi
  subq $0x40, %rsp
  movdqu %xmm6, 0x20(%rsp)
  movdqu %xmm7, 0x30(%rsp)
  movq %rcx, %rdi
  xorps %xmm6, %xmm6
  movss %xmm1, %xmm7
  leaq test_rope_trampoline(%rip), %rax
  movq %rax, DyingLightRopeDebitTrampoline(%rip)
  jmp DyingLightRopeDebitStub

test_rope_trampoline:
  movss 0x40(%rdi), %xmm0
  subss %xmm7, %xmm0
  comiss %xmm6, %xmm0
  movss %xmm0, 0x40(%rdi)
  # 后续模拟原JA，使bridge重放后的浮点比较flags进入真实分支。
  ja test_rope_positive
  movl $0, %eax
  jmp test_rope_exit
test_rope_positive:
  movl $1, %eax
test_rope_exit:
  movdqu 0x20(%rsp), %xmm6
  movdqu 0x30(%rsp), %xmm7
  addq $0x40, %rsp
  popq %rdi
  ret
