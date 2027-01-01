#include <kernel/scheduler/thread.h>
#include <drivers/virtio/virtgpu.h>

void munmap_by_info(vm_area_t *i, uint64_t pml4);

uint64_t next_thread_id = 0;

thread_t *current_thread = NULL;
thread_t *ready_list_head = NULL;
thread_t *dead_list_head = NULL;

spinlock_t create_thread_lock = {0};
spinlock_t destroy_thread_lock = {0};
spinlock_t sched_lock = {0};

thread_t *create_thread(void (*entry_point)(void), size_t stack_size){
    thread_t *t = (thread_t *)kmalloc(sizeof(thread_t));
    if (!t) return NULL;

    memset(t, 0, sizeof(thread_t));

    if (sse_avx_buf_size){
        t->sse_avx_buffer = vmalloc(sse_avx_buf_size);
        if (!t->sse_avx_buffer){
            kfree(t);
            return NULL;
        }
        memset(t->sse_avx_buffer, 0, sse_avx_buf_size);
    }

    void *stack_mem = kernel_alloc_stack(stack_size);
    if (!stack_mem){
        kfree(t->sse_avx_buffer);
        kfree(t);
        return NULL;
    }

    t->kernel_stack.bottom = stack_mem;
    t->kernel_stack.top = (void *)((uint64_t)stack_mem + stack_size);
    t->kernel_stack.size = stack_size;

    uint64_t *stack_top = (uint64_t*)((uint64_t)stack_mem + stack_size);
    stack_top = (uint64_t*)((uint64_t)stack_top & ~15UL);

    stack_top--; *stack_top = (uint64_t)&thread_exit;

    uint64_t *clean_stack_top = stack_top;

    stack_top--; *stack_top = 0x10;
    stack_top--; *stack_top = (uint64_t)clean_stack_top;
    stack_top--; *stack_top = 0x202;
    stack_top--; *stack_top = 0x08;
    stack_top--; *stack_top = (uint64_t)entry_point;

    for (int i = 0; i < 15; i++){
        stack_top--; *stack_top = 0;
    }

    t->rsp = (uint64_t)stack_top;
    t->tid = next_thread_id++;
    t->state = READY;
    t->next = NULL;
    t->prev = NULL;

    serial_print("[THREAD] Kernel Thread was created\n");

    enqueue_thread(t);
    return t;
}

thread_t *create_user_thread(struct process *proc, void (*entry_point)(void), size_t kstack_size, size_t ustack_size){
    thread_t *t = (thread_t *)kmalloc(sizeof(thread_t));
    if (!t) return NULL;

    memset(t, 0, sizeof(thread_t));

    if (sse_avx_buf_size){
        t->sse_avx_buffer = vmalloc(sse_avx_buf_size);
        if (!t->sse_avx_buffer){
            kfree(t);
            return NULL;
        }
        memset(t->sse_avx_buffer, 0, sse_avx_buf_size);
    }

    void *kernel_stack_mem = kernel_alloc_stack(kstack_size);
    if (!kernel_stack_mem){ 
        kfree(t->sse_avx_buffer);
        kfree(t); 
        return NULL; 
    }

    t->process = proc;
    t->next_pthread = t->process->threads;
    if (t->process->threads) t->process->threads->prev = t;
    t->process->threads = t;

    vm_area_t *old_list = us_list_head;
    uint64_t old_cr3 = read_cr3();

    uint64_t rflags = spin_lock_irqsave(&create_thread_lock);

    us_list_head = proc->ustacks_infos;
    write_cr3(proc->cr3);

    void *user_stack_mem = user_alloc_stack(ustack_size);
    if (!user_stack_mem){
        us_list_head = old_list;
        write_cr3(old_cr3);

        kfree(t->sse_avx_buffer);
        kfree(t);
        return NULL; 
    }

    uint64_t *stack_top = (uint64_t*)((uint64_t)user_stack_mem);
    stack_top = (uint64_t*)((uint64_t)stack_top & ~15UL);

    stack_top--; *stack_top = 0xffffffffffff0000;

    uint64_t *clean_stack_top = stack_top;

    stack_top--; *stack_top = 0x1B;
    stack_top--; *stack_top = (uint64_t)clean_stack_top;
    stack_top--; *stack_top = 0x202;
    stack_top--; *stack_top = 0x23;
    stack_top--; *stack_top = (uint64_t)entry_point;

    for (int i = 0; i < 15; i++){
        stack_top--; *stack_top = 0;
    }

    proc->ustacks_infos = us_list_head;
    us_list_head = old_list;
    write_cr3(old_cr3);

    spin_lock_irqrestore(&create_thread_lock, rflags);

    t->kernel_stack.bottom = kernel_stack_mem;
    t->kernel_stack.top = kernel_stack_mem + kstack_size;
    t->kernel_stack.size = kstack_size;

    t->user_stack.bottom = (void *)((uint64_t)user_stack_mem - ustack_size);
    t->user_stack.top = user_stack_mem;
    t->user_stack.size = ustack_size;

    t->page_guard_max = (uint64_t)t->user_stack.top - PAGE_SIZE_4KB;
    t->page_guard_min = t->page_guard_max - PAGE_SIZE_4KB;

    t->rsp = (uint64_t)stack_top;
    t->tid = next_thread_id++;
    t->state = READY;
    t->next = NULL;
    t->prev = NULL;

    serial_print("[THREAD] User Thread was created\n");

    enqueue_thread(t);
    return t;
}

void destroy_thread(thread_t *t){
    if (t){
        if (t->kernel_stack.bottom) kfree(t->kernel_stack.bottom);
        if (t->user_stack.bottom && t->process){
            vm_area_t *old_list = us_list_head;
            uint64_t old_cr3 = read_cr3();

            uint64_t rflagas = spin_lock_irqsave(&destroy_thread_lock);

            us_list_head = t->process->ustacks_infos;
            write_cr3(t->process->cr3);

            user_free_stack(t->user_stack.bottom);

            t->process->ustacks_infos = us_list_head;
            us_list_head = old_list;
            write_cr3(old_cr3);

            spin_lock_irqrestore(&destroy_thread_lock, rflagas);

            if (t->next_pthread) t->next_pthread->prev = t->prev;
            if (t->prev_pthread) t->prev_pthread->next = t->next;
            if (t == t->process->threads) t->process->threads == t->next; 

            if (!t->process->threads){
                vm_area_t *cur = t->process->mmap_infos;
                while (cur){
                    munmap_by_info(cur, t->process->cr3);
                    cur = cur->next;
                }
                for (int i = 0; i < t->process->pages_alloced; i++){
                    uint64_t paddr = vmm_unmap_page(t->process->cr3, t->process->heap_start + (i * PAGE_SIZE_4KB));
                    pmm_free_page(paddr);
                }

                for (int i = 3; i < MAX_FD; i++){
                    if (current_thread->process->fd_table[i]) kfree(current_thread->process->fd_table[i]);
                }

                kfree(t->process);
                pmm_free_page(t->process->cr3);
            }
        }
        kfree(t);
    }
}

void thread_exit(void){
    cli();
    serial_print("[THREAD %d] Done\n", current_thread->tid);
    current_thread->state = DEAD;
    yield(0);
}

void enqueue_thread(thread_t *t){
    uint64_t rflags = spin_lock_irqsave(&sched_lock);
    if (!ready_list_head){
        t->next = t;
        t->prev = t;
        ready_list_head = t;
    } else {
        thread_t *tail = ready_list_head->prev;
        tail->next = t;
        t->prev = tail;
        t->next = ready_list_head;
        ready_list_head->prev = t;
    }
    spin_lock_irqrestore(&sched_lock, rflags);
}

void dequeue_thread(thread_t *t){
    uint64_t rflags = spin_lock_irqsave(&sched_lock);
    if (t->next == t) ready_list_head = NULL;
    else {
        t->prev->next = t->next;
        t->next->prev = t->prev;
        if (ready_list_head == t) ready_list_head = t->next;
    } 
    t->next = t->prev = NULL;
    spin_lock_irqrestore(&sched_lock, rflags);
}

void cleanup_dead_threads(void){
    cli();

    thread_t *t = dead_list_head;
    dead_list_head = NULL;
    
    sti();

    while (t){
        thread_t *next_dead = t->next;
        destroy_thread(t);
        t = next_dead;
    }
}

void cleanup_threads(void){
    while (1){
        cleanup_dead_threads();
        hlt();
    }
}

void screen_flush(void){
    while (1){
        kring_flush_to_screen();
        virtio_gpu_flush_commands(virtio_gpu.controlq);
        hlt();
    }
}