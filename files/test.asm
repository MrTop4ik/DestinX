bits 64

section .text
global _start

_start:
    mov rax, 2
    mov rdi, fp
    syscall

    mov r11, rax

    mov rax, 9
    mov rdi, 0x1000
    mov rdx, 0x1 | 0x2
    mov r10, 0x1
    mov r8, r11
    mov r9, 0
    syscall
    
    mov r12, rax

    mov rax, 1
    mov rdi, 1
    mov rsi, r12
    mov rdx, 14
    syscall

    mov rax, 11
    mov rdi, rax
    syscall

    jmp $

section .rodata
fp: db "/usr/txt/test.txt", 0
reversed_hw: db "!dlroW ,olleH", 10, 0