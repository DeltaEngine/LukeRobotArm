.section .start,"ax"
.globl _start
_start:
.option push
.option norelax
	la gp, __global_pointer$
.option pop
	li t0, 0x6000
	csrs mstatus, t0
	la t0, fault
	csrw mtvec, t0
	la sp, stack_top
	call main
	j finish
.align 2
fault:
	csrr a0, mcause
	csrr a1, mepc
	csrr a2, mtval
	la sp, stack_top
	call broken
	li a0, 99
finish:
	li t0, 0x100000
	slli a0, a0, 16
	li t1, 0x3333
	or a0, a0, t1
	sw a0, 0(t0)
1:	j 1b
