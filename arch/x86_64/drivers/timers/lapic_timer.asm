%include "utils.asm"

bits 64

section .text
extern scheduler_handler
extern lapic_eoi
extern lapic_timer_reload_oneshot
global lapic_timer_handler
lapic_timer_handler:
    push_all

    mov rdi, rsp
    
    call scheduler_handler

    mov rsp, rax

    pop_all

    call lapic_eoi
    
    push rdi

    mov rdi, 1000
    call lapic_timer_reload_oneshot

    pop rdi


    iretq