/*
 * Zhaoxin GMI instruction wrappers from OpenSSL-ZX-GMI 1.1.0e/1.2.
 * Licensed under the OpenSSL license. See COPYING.OpenSSL-1.1.
 *
 * Copyright 2016 Shanghai Zhaoxin Semiconductor Co., Ltd.
 * Written by Yun Shen and Kai Li, based on work by Andy Polyakov.
 */
.text
.globl	gmi_reload_key
.type	gmi_reload_key,@function
.align	16
gmi_reload_key:
	pushf
	popf
	.byte	0xf3,0xc3
.size	gmi_reload_key,.-gmi_reload_key

.globl	gmi_sm3_oneshot
.type	gmi_sm3_oneshot,@function
.align	16
gmi_sm3_oneshot:
	movq	%rbx,%r11
	movq	%rdx,%rcx
	movq	%rdi,%rdx
	movups	(%rdi),%xmm0
	subq	$128+8,%rsp
	movups	16(%rdi),%xmm1
	movaps	%xmm0,(%rsp)
	movq	%rsp,%rdi
	movaps	%xmm1,16(%rsp)
	movq	$0x20,%rbx
	xorq	%rax,%rax
.byte	0xf3,0x0f,0xa6,0xe8
	movaps	(%rsp),%xmm0
	movaps	16(%rsp),%xmm1
	addq	$128+8,%rsp
	movups	%xmm0,(%rdx)
	movups	%xmm1,16(%rdx)
	movq	%r11,%rbx
	.byte	0xf3,0xc3
.size	gmi_sm3_oneshot,.-gmi_sm3_oneshot

.globl	gmi_sm3_blocks
.type	gmi_sm3_blocks,@function
.align	16
gmi_sm3_blocks:
	movq	%rbx,%r11
	movq	%rdx,%rcx
	movq	%rdi,%rdx
	movups	(%rdi),%xmm0
	subq	$128+8,%rsp
	movups	16(%rdi),%xmm1
	movaps	%xmm0,(%rsp)
	movq	%rsp,%rdi
	movaps	%xmm1,16(%rsp)
	movq	$0x20,%rbx
	movq	$-1,%rax
.byte	0xf3,0x0f,0xa6,0xe8
	movaps	(%rsp),%xmm0
	movaps	16(%rsp),%xmm1
	addq	$128+8,%rsp
	movups	%xmm0,(%rdx)
	movups	%xmm1,16(%rdx)
	movq	%r11,%rbx
	.byte	0xf3,0xc3
.size	gmi_sm3_blocks,.-gmi_sm3_blocks



.globl	gmi_sm4_encrypt
.type	gmi_sm4_encrypt,@function
.align	16
gmi_sm4_encrypt:

	pushq	%rbp
	pushq	%rbx
	pushq	%rdi
	pushq	%rsi


	leaq	32(%rdx),%rbx
	shrq	$0x04,%rcx
	movq	16(%rdx),%rax

.byte	0xf3,0x0f,0xa7,0xf0

	popq	%rsi
	popq	%rdi
	popq	%rbx
	popq	%rbp
	.byte	0xf3,0xc3
.size	gmi_sm4_encrypt,.-gmi_sm4_encrypt

.globl	gmi_sm4_ecb_enc
.type	gmi_sm4_ecb_enc,@function
.align	16
gmi_sm4_ecb_enc:

	pushq	%rbp
	pushq	%rbx
	pushq	%rdi
	pushq	%rsi

	movq	%rsi,%rax
	movq	%rdi,%rsi
	movq	%rax,%rdi

	movq	%rdx,%rbx
	movq	$1,%rcx
	movq	$0x60,%rax

.byte	0xf3,0x0f,0xa7,0xf0

	popq	%rsi
	popq	%rdi
	popq	%rbx
	popq	%rbp
	.byte	0xf3,0xc3
.size	gmi_sm4_ecb_enc,.-gmi_sm4_ecb_enc



.section .note.GNU-stack,"",@progbits
