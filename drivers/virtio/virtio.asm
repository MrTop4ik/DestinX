%include "utils.asm"

bits 64
section .text

extern virtgpu_controlq_handler
extern virtgpu_config_handler
extern lapic_eoi

global virtgpu_controlq_stub
virtgpu_controlq_stub:
    push_all

    mov rdi, rsp
    
    call virtgpu_controlq_handler

    pop_all

    call lapic_eoi
    iretq

global virtgpu_config_stub
virtgpu_config_stub:
    pop_all

    mov rdi, rsp
    
    call virtgpu_config_handler

    pop_all

    call lapic_eoi
    iretq