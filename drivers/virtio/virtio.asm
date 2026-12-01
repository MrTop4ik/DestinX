%include "utils.asm"

bits 64
section .text

extern virtgpu_controlq_handler
extern lapic_eoi
global virtgpu_handler_stub
virtgpu_handler_stub:
    push_all

    mov rdi, rsp
    
    call virtgpu_controlq_handler

    pop_all

    call lapic_eoi
    iretq