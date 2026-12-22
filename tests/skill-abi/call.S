.text
.globl SkillAbiCall
.def SkillAbiCall; .scl 2; .type 32; .endef
.seh_proc SkillAbiCall
SkillAbiCall:
  pushq %rbx
  .seh_pushreg %rbx
  pushq %rsi
  .seh_pushreg %rsi
  pushq %rdi
  .seh_pushreg %rdi
  pushq %r12
  .seh_pushreg %r12
  pushq %r13
  .seh_pushreg %r13
  subq $0x30, %rsp
  .seh_stackalloc 0x30
  .seh_endprologue
  movq %rcx, %r12
  movq %r9, %r13
  movq %rdx, %rbx
  movl %r8d, %esi
  movq 0x80(%rsp), %r10
  movq 0x88(%rsp), %r11
  pcmpeqd %xmm0, %xmm0
  movdqa %xmm0, %xmm1
  movdqa %xmm0, %xmm2
  movdqa %xmm0, %xmm3
  movdqa %xmm0, %xmm4
  movdqa %xmm0, %xmm5
  movabsq $0x1111222233334444, %rax
  movabsq $0x5555666677778888, %r8
  movabsq $0x9999aaaabbbbcccc, %r9
  movq %rbx, %rcx
  movl %esi, %edx
  cmpq %rax, %rax
  call *%r12
  movq %rax, 0x00(%r13)
  movq %rcx, 0x08(%r13)
  movq %rdx, 0x10(%r13)
  movq %r8,  0x18(%r13)
  movq %r9,  0x20(%r13)
  movq %r10, 0x28(%r13)
  movq %r11, 0x30(%r13)
  pushfq
  popq 0x38(%r13)
  movdqu %xmm0, 0x40(%r13)
  movdqu %xmm1, 0x50(%r13)
  movdqu %xmm2, 0x60(%r13)
  movdqu %xmm3, 0x70(%r13)
  movdqu %xmm4, 0x80(%r13)
  movdqu %xmm5, 0x90(%r13)
  stmxcsr 0xa0(%r13)
  addq $0x30, %rsp
  popq %r13
  popq %r12
  popq %rdi
  popq %rsi
  popq %rbx
  ret
.seh_endproc

.globl SkillSaveCaller
.def SkillSaveCaller; .scl 2; .type 32; .endef
.seh_proc SkillSaveCaller
SkillSaveCaller:
  pushq %rbx
  .seh_pushreg %rbx
  subq $0x20, %rsp
  .seh_stackalloc 0x20
  .seh_endprologue
  movq %rcx, %rbx
  movq %rdx, %rcx
  movl %r8d, %edx
  movq %r9, %r10
  call *%rbx
  cvttss2si %xmm0, %rax
  movl %eax, 0x10(%r10)
  addq $0x20, %rsp
  popq %rbx
  ret
.seh_endproc
