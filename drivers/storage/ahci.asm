%include "utils.asm"

bits 64
section .text

extern lapic_eoi
extern ahci_handler
global ahci_handler_stub
ahci_handler_stub:
    push_all

    mov rdi, rsp
    
    call ahci_handler

    pop_all

    call lapic_eoi
    iretq