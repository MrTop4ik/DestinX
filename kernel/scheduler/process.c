#include <kernel/scheduler/process.h>
#include <fs/dfs.h>

struct thread *create_user_thread(struct process *proc, void (*entry_point)(void), size_t kstack_size, size_t ustack_size);

const char user_exit_trampoline[10] = {
    0xB8, 0x3C, 0x00, 0x00, 0x00, 
    0x48, 0x31, 0xFF, 
    0x0F, 0x05
};

uint64_t next_process_id = 1;
spinlock_t create_proc_lock = {0};

process_t *create_user_process(const char *fp){
    process_t *p = (process_t *)kmalloc(sizeof(process_t));
    if (!p) return NULL;

    memset(p, 0, sizeof(process_t));

    uint64_t pml4_phys = pmm_alloc_page();
    if (!pml4_phys){ kfree(p); return NULL; }

    uint64_t *old_pml4 = (uint64_t *)(read_cr3() + DIRECT_OFFSET);
    uint64_t *pml4 = (uint64_t *)(pml4_phys + DIRECT_OFFSET);

    for (int i = 0; i < 256; i++) pml4[i] = 0;
    for (int i = 256; i < 512; i++) pml4[i] = old_pml4[i];

    p->cr3 = pml4_phys;
    p->pid = next_process_id++;
    if (pcid) p->cr3 |= CR3_NOFLUSH | p->pid;

    uint64_t old_pml4_phys = read_cr3();
    
    inode_t *inode = dfs_get_inode(fp);
    if (!inode) { kfree(p); pmm_free_page(pml4_phys); return NULL; }

    uint64_t pages_needed = (inode->size + PAGE_SIZE_4KB - 1) / PAGE_SIZE_4KB;

    uint64_t phys_buf = pmm_alloc_pages(pages_needed);
    uint8_t *virt_buf = (uint8_t *)(phys_buf + DIRECT_OFFSET);

    dfs_read(fp, virt_buf, 0, inode->size);

    uint64_t rflags = spin_lock_irqsave(&create_proc_lock);
    
    write_cr3(p->cr3);

    vmm_map_page(read_cr3(), pmm_alloc_page(), 0xffffffffffff0000, PAGE_SIZE_4KB, (PTE_WRITABLE | PTE_USER));
    memcpy((void*)0xffffffffffff0000, user_exit_trampoline, sizeof(user_exit_trampoline));
    
    uint64_t end = 0;
    uint64_t entry = load_elf(virt_buf, &end);
    if (!entry){
        entry = 0x400000;
        uint64_t pages_needed = (inode->size + PAGE_SIZE_4KB - 1) / PAGE_SIZE_4KB;
        uint64_t first_phys = pmm_alloc_pages(pages_needed);
        for (int i = 0; i < pages_needed; i++){ vmm_map_page(read_cr3(), first_phys + (i * PAGE_SIZE_4KB), entry + (i * PAGE_SIZE_4KB), PAGE_SIZE_4KB, (PTE_WRITABLE | PTE_USER)); end = entry + (i * PAGE_SIZE_4KB) + PAGE_SIZE_4KB; }
        memcpy((void*)entry, virt_buf, inode->size);
    }

    write_cr3(old_pml4_phys);

    p->heap_start = (end + PAGE_SIZE_4KB - 1) & PAGE_MASK_4KB;
    p->current_heap_end = p->heap_start;
    p->pages_alloced = 0;

    for (int i = 0; i < MAX_FD; i++) p->fd_table[i] = NULL;
    p->fd_table[0] = &stdin;
    p->fd_table[1] = &stdout;
    p->fd_table[2] = &stdout;

    spin_lock_irqrestore(&create_proc_lock, rflags);

    create_user_thread(p, (void*)entry, PAGE_SIZE_2MB, PAGE_SIZE_2MB);

    serial_print("[PROCESS] User Process was created\n");

    return p;
}

