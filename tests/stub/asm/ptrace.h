/* 只用于在本机对 runtime/hue_init.c 做语法检查的桩头文件，不参与构建。
 *
 * runtime/hue_init.c 包含 <asm/ptrace.h> 是为了 aarch64 的 struct user_pt_regs；x86_64 的 asm/ptrace.h 里没有这个
 * 结构，所以在本机直接检查会报错。scripts/test_host.sh 用 -I tests/stub 让编译器改用这个文件，它只定义这个结构，
 * 字段与 aarch64 内核头文件（arch/arm64/include/asm/ptrace.h）里的相同。
 * 用它只能检查语法，不能说明 runtime/hue_init.c 在目标工具链上能编译。
 */
#ifndef HUE_TEST_STUB_ASM_PTRACE_H
#define HUE_TEST_STUB_ASM_PTRACE_H

struct user_pt_regs {
  unsigned long long regs[31];
  unsigned long long sp;
  unsigned long long pc;
  unsigned long long pstate;
};

#endif
