%include "utils.asm"

bits 64

section .text
extern scheduler_handler
extern lapic_timer_reload_oneshot
global yield_handler
yield_handler:

    push rax

    sub rsp, 40
    
    mov rax, qword [rsp + 48]
    mov [rsp], rax

    mov rax, cs
    mov [rsp + 8], rax

    pushfq
    pop rax
    mov [rsp + 16], rax
    
    cmp rdi, 0
    je .skip_sti
    
    or qword [rsp + 16], (1 << 9)

.skip_sti:
    lea rax, [rsp + 56]
    mov [rsp + 24], rax

    mov rax, ss
    mov [rsp + 32], rax

    mov rax, qword [rsp + 40]

    push_all

    mov rdi, rsp
    call scheduler_handler

    mov rdi, 1000
    call lapic_timer_reload_oneshot

    mov rsp, rax

    pop_all

    iretq