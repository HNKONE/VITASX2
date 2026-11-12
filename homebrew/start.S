/* SPDX-License-Identifier: GPL-3.0-or-later */
.set noreorder
.set noat
.section .text.start,"ax",@progbits
.globl _start
.ent _start
_start:
    lui $sp, 0x01f0
    jal main
    nop
    break
1:  b 1b
    nop
.end _start
