// x64 SEH register-preserving assembly bridges for SkillReader (C58E40) and
// MovementSprint inline store. Included at file scope by game_hooks.cpp.

// The game's internal callers keep R10/R11 and other live machine state across
// the leaf reader at C58E40. An ordinary Win64 C++ detour can clobber it even on
// passthrough (the save-level caller at C44C39 stores through R10 afterwards).
// Capture the exact ORIGINAL post-call state, adjust only XMM0.low, and restore
// that state after the C++ CallScope has released its lifetime lock.
struct DyingLightSkillFrame {
  std::uint64_t rax, rcx, rdx, r8, r9, r10, r11, flags;
  std::array<std::array<std::uint64_t, 2>, 6> xmm;
  std::uint32_t mxcsr, padding;
  std::uintptr_t inputTable, inputId, caller, trampoline;
};
static_assert(offsetof(DyingLightSkillFrame, xmm) == 0x40);
static_assert(offsetof(DyingLightSkillFrame, mxcsr) == 0xa0);
static_assert(offsetof(DyingLightSkillFrame, inputTable) == 0xa8);
static_assert(offsetof(DyingLightSkillFrame, trampoline) == 0xc0);
static_assert(sizeof(DyingLightSkillFrame) == 0xc8);
extern "C" float __fastcall hookSkillFloat(void*, std::int32_t);
extern "C" void DyingLightSkillFloatDispatch(DyingLightSkillFrame*);
extern "C" void DyingLightSkillFloatInvoke(DyingLightSkillFrame*);
#if defined(__clang__) || defined(__GNUC__)
__asm__(R"(
.text
.globl hookSkillFloat
.def hookSkillFloat; .scl 2; .type 32; .endef
.seh_proc hookSkillFloat
hookSkillFloat:
  leaq -0x108(%rsp), %rsp
  .seh_stackalloc 0x108
  .seh_endprologue
  movq %rax, 0x20(%rsp)
  movq %rcx, 0x28(%rsp)
  movq %rdx, 0x30(%rsp)
  movq %r8, 0x38(%rsp)
  movq %r9, 0x40(%rsp)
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
  movq %rcx, 0xc8(%rsp)
  movq %rdx, 0xd0(%rsp)
  movq 0x108(%rsp), %rax
  movq %rax, 0xd8(%rsp)
  leaq 0x20(%rsp), %rcx
  call DyingLightSkillFloatDispatch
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
  leaq 0x108(%rsp), %rsp
  ret
.seh_endproc

.globl DyingLightSkillFloatInvoke
.def DyingLightSkillFloatInvoke; .scl 2; .type 32; .endef
.seh_proc DyingLightSkillFloatInvoke
DyingLightSkillFloatInvoke:
  pushq %rbx
  .seh_pushreg %rbx
  leaq -0x20(%rsp), %rsp
  .seh_stackalloc 0x20
  .seh_endprologue
  movq %rcx, %rbx
  movdqu 0x40(%rbx), %xmm0
  movdqu 0x50(%rbx), %xmm1
  movdqu 0x60(%rbx), %xmm2
  movdqu 0x70(%rbx), %xmm3
  movdqu 0x80(%rbx), %xmm4
  movdqu 0x90(%rbx), %xmm5
  ldmxcsr 0xa0(%rbx)
  movq 0x00(%rbx), %rax
  movq 0x08(%rbx), %rcx
  movq 0x10(%rbx), %rdx
  movq 0x18(%rbx), %r8
  movq 0x20(%rbx), %r9
  movq 0x28(%rbx), %r10
  movq 0x30(%rbx), %r11
  pushq 0x38(%rbx)
  popfq
  call *0xc0(%rbx)
  movq %rax, 0x00(%rbx)
  movq %rcx, 0x08(%rbx)
  movq %rdx, 0x10(%rbx)
  movq %r8, 0x18(%rbx)
  movq %r9, 0x20(%rbx)
  movq %r10, 0x28(%rbx)
  movq %r11, 0x30(%rbx)
  pushfq
  popq 0x38(%rbx)
  movdqu %xmm0, 0x40(%rbx)
  movdqu %xmm1, 0x50(%rbx)
  movdqu %xmm2, 0x60(%rbx)
  movdqu %xmm3, 0x70(%rbx)
  movdqu %xmm4, 0x80(%rbx)
  movdqu %xmm5, 0x90(%rbx)
  stmxcsr 0xa0(%rbx)
  leaq 0x20(%rsp), %rsp
  popq %rbx
  ret
.seh_endproc
)");
#endif

extern "C" {
void* DyingLightRopeDebitTrampoline = nullptr;
void* DyingLightMovementSprintContinue = nullptr;
float DyingLightAdjustMovementSprint(void*, void*, float) noexcept;
void DyingLightMovementSprintStub();
}

#if defined(__clang__) || defined(__GNUC__)
// Inside the speed selector: RBX=MoveController, RDX=original ID625 entry,
// XMM0=the native speed after its original modifier. RSP is 16-byte aligned.
// The outer selector detour holds CallScope through the complete bridge replay.
__asm__(R"(
.text
.globl DyingLightMovementSprintStub
.def DyingLightMovementSprintStub; .scl 2; .type 32; .endef
.seh_proc DyingLightMovementSprintStub
DyingLightMovementSprintStub:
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
  movq %rbx, %rcx
  movss %xmm0, %xmm2
  call DyingLightAdjustMovementSprint
  movss %xmm0, 0x60(%rsp)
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
  # Exactly the five overwritten bytes; continuation is in the pinned game,
  # so even a pre-install native frame never depends on a freed trampoline.
  movss %xmm0, (%r15)
  jmp *DyingLightMovementSprintContinue(%rip)
.seh_endproc
)");
#endif
