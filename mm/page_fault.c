#include <mm/page_fault.h>

extern volatile int scheduler;

void page_fault_handler(struct InterruptRegisters *regs){
    uint64_t fault_address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(fault_address) : : "memory");
    if (scheduler){
        if (current_thread->page_guard_max > fault_address && current_thread->page_guard_min <= fault_address){
            if (current_thread->page_guard_max != current_thread->user_stack.bottom){
                uint64_t paddr = pmm_alloc_page();
                vmm_map_page(read_cr3(), paddr, current_thread->page_guard_min, PAGE_SIZE_4KB, (PTE_WRITABLE | PTE_USER));

                current_thread->page_guard_max -= PAGE_SIZE_4KB;
                current_thread->page_guard_min -= PAGE_SIZE_4KB;

                serial_print("[THREAD %d] User Stack Expand\n", current_thread->tid);
                return;
            } else {
                serial_print("[THREAD %d] User Stack Overflow\n", current_thread->tid);
                thread_exit();
            }
        } else if (current_thread->process->heap_start <= fault_address && fault_address < current_thread->process->current_heap_end){
            vmm_map_page(read_cr3(), pmm_alloc_page(), (fault_address & PAGE_MASK_4KB), PAGE_SIZE_4KB, (PTE_WRITABLE | PTE_USER));
            current_thread->process->pages_alloced++;
            serial_print("[THREAD %d] User Heap Expand (Pages Allocated: %d)\n", current_thread->tid, current_thread->process->pages_alloced);
            return;
        }

        vm_area_t *cur = current_thread->process->mmap_infos;
        while (cur){
            if ((fault_address >= (uint64_t)cur->base - cur->size) && (fault_address < (uint64_t)cur->base)){
                uint64_t flags = 0;
                flags |= PTE_USER;
                if (cur->flags & PROT_WRITE) flags |= PTE_WRITABLE;
                if (cur->flags & MAP_ANONYMOUS) vmm_map_page(read_cr3(), pmm_alloc_page(), fault_address & PAGE_MASK_4KB, PAGE_SIZE_4KB, flags);
                else {
                    if (cur->flags & MAP_PRIVATE){
                        uint64_t paddr = pmm_alloc_page();
                        vmm_map_page(read_cr3(), paddr, (fault_address & PAGE_MASK_4KB), PAGE_SIZE_4KB, flags);
                        dfs_read(
                            cur->file->fp,
                            (uint8_t *)(fault_address & PAGE_MASK_4KB),
                            cur->file_pgoff + (fault_address & PAGE_MASK_4KB) - ((uint64_t)cur->base - cur->size),
                            PAGE_SIZE_4KB
                        );
                    } else if (cur->flags & MAP_SHARED){
                        inode_t *inode = (inode_t *)cur->file->private_data;
                        page_cache_t *cache = get_page_cache(inode->inode_num, (cur->file_pgoff + (fault_address & PAGE_MASK_4KB) - ((uint64_t)cur->base - cur->size)) / PAGE_SIZE_4KB);
                        uint64_t paddr = 0;
                        if (cache) paddr = cache->addr;
                        if (!paddr){
                            serial_print("[MMAP] Cache Miss\n");
                            paddr = pmm_alloc_page();
                            int status = ahci_read(&ahci_regs->ports[0], (cur->file_pgoff + (fault_address & PAGE_MASK_4KB) - ((uint64_t)cur->base - cur->size)) / 512 + inode->extent.start_block * 8, 8, &paddr, 1);
                            if (status != 0){
                                pmm_free_page(paddr);
                                serial_print("[THREAD %d] Couldn't Expand MMAP Area\n", current_thread->tid);
                                return;
                            }
                            vmm_map_page(read_cr3(), paddr, fault_address & PAGE_MASK_4KB, PAGE_SIZE_4KB, flags);
                            add_page_to_cache(inode->inode_num, (cur->file_pgoff + (fault_address & PAGE_MASK_4KB) - ((uint64_t)cur->base - cur->size)) / PAGE_SIZE_4KB, paddr, 0);

                        }
                    }
                    serial_print("[THREAD %d] MMAP Area Expand\n", current_thread->tid);
                    return;
                }
            cur = cur->next;
            }
        }
    }
    serial_print("[ISR %x] %s | ERR CODE: %x | FAULT ADDRESS: %llx\n", regs->int_no, exceptions[regs->int_no], regs->err_code, fault_address);
    serial_print("REGISTERS:\n      RAX: %llx | RBX: %llx | RCX: %llx | RDX: %llx | RDI: %llx | RSI: %llx | RBP: %llx\n      R8: %llx | R9: %llx | R10: %llx | R11: %llx | R12: %llx | R13: %llx | R14: %llx | R15: %llx\n      RIP: %llx | RFLAGS: %llx | CS: %llx | SS: %llx | RSP: %llx\n", regs->rax, regs->rbx, regs->rcx, regs->rdx, regs->rdi, regs->rsi, regs->rbp, regs->r8, regs->r9, regs->r10, regs->r11, regs->r12, regs->r13, regs->r14, regs->r15, regs->rip, regs->rflags, regs->cs, regs->ss, regs->rsp);
    for (;;);
}