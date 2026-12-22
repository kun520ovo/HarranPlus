.text
.globl NightThrowCall
.def NightThrowCall; .scl 2; .type 32; .endef
.seh_proc NightThrowCall
NightThrowCall:
  pushq %rsi
  .seh_pushreg %rsi
  pushq %r14
  .seh_pushreg %r14
  pushq %rbp
  .seh_pushreg %rbp
  subq $0x20,%rsp
  .seh_stackalloc 0x20
  .seh_endprologue
  movq %rcx,%rsi
  movq %rdx,%r14
  leaq 0xb0(%rsp),%rbp
  movl $0,(%rsp)
  movq (%rcx),%rax
  jmp *%r8
.globl NightThrowReturn
.def NightThrowReturn; .scl 2; .type 32; .endef
NightThrowReturn:
  leaq 0x20(%rsp),%rsp
  popq %rbp
  popq %r14
  popq %rsi
  ret
.seh_endproc

.globl NightRopeRecharge
.def NightRopeRecharge; .scl 2; .type 32; .endef
.seh_proc NightRopeRecharge
NightRopeRecharge:
  pushq %rbx
  .seh_pushreg %rbx
  pushq %rdi
  .seh_pushreg %rdi
  subq $0x48,%rsp
  .seh_stackalloc 0x48
  movdqu %xmm6,0x20(%rsp)
  .seh_savexmm %xmm6,0x20
  movdqu %xmm8,0x30(%rsp)
  .seh_savexmm %xmm8,0x30
  .seh_endprologue
  movq %rdx,%rbx
  movq %r9,%rdi
  movl $0x3f800000,%eax
  movd %eax,%xmm8
  jmp *%r8
.globl NightRopeReturn
.def NightRopeReturn; .scl 2; .type 32; .endef
NightRopeReturn:
  movss %xmm0,(%rdi)
  movdqu 0x20(%rsp),%xmm6
  movdqu 0x30(%rsp),%xmm8
  leaq 0x48(%rsp),%rsp
  popq %rdi
  popq %rbx
  ret
.seh_endproc
