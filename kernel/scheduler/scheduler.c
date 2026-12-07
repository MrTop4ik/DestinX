#include <kernel/scheduler/scheduler.h>

extern uint64_t lapic_timer_ticks;
extern vm_area_t *mmap_list_head;

volatile int scheduler = 0;

void init_scheduler(void){
    process_t *kp = (process_t *)kmalloc(sizeof(process_t));
    memset(kp, 0, sizeof(process_t));

    kp->cr3 = read_cr3();
    if (pcid) kp->cr3 = kp->cr3 | CR3_NOFLUSH;

    thread_t *main_thread = (thread_t *)kmalloc(sizeof(thread_t));
    main_thread->sse_avx_buffer = vmalloc(sse_avx_buf_size);
    main_thread->tid = next_thread_id++;
    main_thread->state = RUNNING;
    main_thread->rsp = 0;
    main_thread->kernel_stack.bottom = NULL;

    enqueue_thread(main_thread);
    current_thread = main_thread;

    thread_t *sf_thread = create_thread(screen_flush, 4096);
    thread_t *cln_thread = create_thread(cleanup_threads, 4096);

    main_thread->process = kp;
    main_thread->next_pthread = sf_thread;
    sf_thread->process = kp;
    sf_thread->next_pthread = cln_thread;
    cln_thread->process = kp;

    kp->threads = main_thread;

    scheduler = 1;
}

uint64_t scheduler_handler(uint64_t old_rsp){
    
    __asm__ volatile(
        "mov %%cr0, %%rax\n\t"
        "or $0x8, %%rax\n\t"
        "mov %%rax, %%cr0"
        :
        :
        : "rax", "cc", "memory"
    );

    thread_t *old_thread = current_thread;
    thread_t *next_thread = current_thread->next;

    switch (old_thread->state){
        case BLOCKED:
            old_thread->rsp = old_rsp;
            dequeue_thread(old_thread);
            break;
        case DEAD:
            dequeue_thread(old_thread);
            old_thread->next = dead_list_head;
            dead_list_head = old_thread;
            break;
        default:
            old_thread->rsp = old_rsp;
            old_thread->state = READY;
            break;
    }

    if (!ready_list_head) for(;;);

    next_thread->state = RUNNING;
    current_thread = next_thread;

    if (old_thread->process != next_thread->process){
        if (old_thread->process){
            old_thread->process->ustacks_infos = us_list_head;
            old_thread->process->mmap_infos = mmap_list_head;
        }

        if (next_thread->process){
            us_list_head = next_thread->process->ustacks_infos;
            mmap_list_head = next_thread->process->mmap_infos;
            if (read_cr3() != next_thread->process->cr3) {
                write_cr3(next_thread->process->cr3);
            }
        } else {
            us_list_head = NULL;
            mmap_list_head = NULL;
        }
    }

    if (next_thread->process) init_kernel_gs_base();

    tss.rsp0 = (uint64_t)current_thread->kernel_stack.top;
    sstacks.kernel_rsp = (uint64_t)current_thread->kernel_stack.top;
    
    return next_thread->rsp;
}