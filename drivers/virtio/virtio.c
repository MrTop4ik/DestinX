#include <drivers/virtio/virtio.h>

extern void virtgpu_controlq_stub(void);
extern void virtgpu_config_stub(void);

virtio_gpu_pci_dev_t virtio_gpu;

void find_virtio_gpu(void){
    for (uint16_t bus = 0; bus < 256; bus++){
        for (uint8_t dev = 0; dev < 32; dev++){
            uint32_t reg_id = pci_read_dword((uint8_t)bus, dev, 0, 0x00);
            uint16_t vendor_id = reg_id & 0xFFFF;

            if (vendor_id == 0xFFFF) continue;
            
            uint8_t header_type = (pci_read_dword(bus, dev, 0, 0x0C) >> 16) & 0xFF;
            uint8_t max_func = (header_type & 0x80) ? 8 : 1;

            for (uint8_t func = 0; func < max_func; func++){
                if (func > 0){
                    reg_id = pci_read_dword((uint8_t)bus, dev, func, 0x00);
                    vendor_id = reg_id & 0xFFFF;
                    if (vendor_id == 0xFFFF) continue;
                }

                if (vendor_id == VIRTIO_VENDOR_ID){
                    uint16_t device_id = reg_id >> 16;

                    if (device_id == VIRTIO_GPU_DEVID){
                        virtio_gpu.bus = bus;
                        virtio_gpu.dev = dev;
                        virtio_gpu.func = func;
                        serial_print("[VIRTIO] Virtio GPU Was Found\n");
                        return;
                    }
                }
            }
        }
    }

    serial_print("[VIRTIO] Virtio GPU Was Found\n");
}

void parse_virtio_gpu_capabilities(void){
    uint32_t cap_reg = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, 0x34);
    uint8_t cap_ptr = cap_reg & 0xFF;

    while (cap_ptr != 0){
        uint32_t cap_header = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, cap_ptr);
        uint8_t cap_id = (uint8_t)(cap_header & 0xFF);
        uint8_t next_ptr = (uint8_t)((cap_header >> 8) & 0xFF);

        if (cap_id == 0x09){
            uint8_t cfg_type = (uint8_t)((cap_header >> 24) & 0xFF);
            
            uint8_t bar_num = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, cap_ptr + 4) & 0xFF;
            uint32_t bar_offset = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, cap_ptr + 8);

            uint32_t bar_info = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, 0x10 + bar_num * 4);
            uint8_t bar_flags = bar_info & 0x0F;
            uint64_t bar_address = bar_info & 0xFFFFFFF0;
            if (bar_flags & (1 << 2)) bar_address |= (uint64_t)(pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, 0x10 + bar_num * 4 + 4)) << 32;

            switch (cfg_type){
                case COMMON_CFG_TYPE:
                    serial_print("[VIRTIO] Found Common Config\n");
                    virtio_gpu.regions.common_bar = bar_num;
                    virtio_gpu.regions.common_offset = bar_offset;
                    virtio_gpu.regions.common_bar_addr = bar_address;
                    break;
                case NOTIFY_CFG_TYPE:
                    serial_print("[VIRTIO] Found Notify Config\n");
                    uint32_t multiplier = pci_read_dword(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, cap_ptr + 12);
                    virtio_gpu.regions.notify_bar = bar_num;
                    virtio_gpu.regions.notify_offset = bar_offset;
                    virtio_gpu.regions.notify_multiplier = multiplier;
                    virtio_gpu.regions.notify_bar_addr = bar_address;
                    break;
                case DEVICE_CFG_TYPE:
                    serial_print("[VIRTIO] Found Device Config\n");
                    virtio_gpu.regions.device_bar = bar_num;
                    virtio_gpu.regions.device_offset = bar_offset;
                    virtio_gpu.regions.device_bar_addr = bar_address;
                    break;
            }
        }

        cap_ptr = next_ptr;
    }
}

void map_virtio_gpu_capablities(void){
    vmm_map_page(read_cr3(), virtio_gpu.regions.common_bar_addr + virtio_gpu.regions.common_offset, COMMON_CFG_VIRT, PAGE_SIZE_4KB, PTE_WRITABLE | PTE_WT | PTE_CD);
    vmm_map_page(read_cr3(), virtio_gpu.regions.device_bar_addr + virtio_gpu.regions.device_offset, DEVICE_CFG_VIRT, PAGE_SIZE_4KB, PTE_WRITABLE | PTE_WT | PTE_CD);
    vmm_map_page(read_cr3(), virtio_gpu.regions.notify_bar_addr + virtio_gpu.regions.notify_offset, NOTIFY_CFG_VIRT, PAGE_SIZE_4KB, PTE_WRITABLE | PTE_WT | PTE_CD);

    virtio_gpu.regions.common_cfg = (volatile struct virtio_pci_common_cfg *)COMMON_CFG_VIRT;
    virtio_gpu.regions.device_cfg = (volatile struct virtio_gpu_config *)DEVICE_CFG_VIRT;
    virtio_gpu.regions.notify_cfg = (volatile uint64_t *)NOTIFY_CFG_VIRT;
}

void init_virtio_gpu_handshake(void){
    virtio_gpu.regions.common_cfg->device_status = VIRTIO_STATUS_RESET;
    pit_wait_ms(10);

    virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_ACKNOWLEDGE;
    virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_DRIVER;
    serial_print("[VIRTIO] Handshake\n");
}

void init_virtio_gpu_features(void){
    virtio_gpu.regions.common_cfg->device_feature_select = 0;
    mfence();
    pit_wait_ms(3);

    uint32_t device_features_low = virtio_gpu.regions.common_cfg->device_feature;
    mfence();

    virtio_gpu.regions.common_cfg->device_feature_select = 1;
    mfence();
    pit_wait_ms(3);

    uint32_t device_features_high = virtio_gpu.regions.common_cfg->device_feature;

    uint64_t device_features = (uint64_t)(device_features_high) << 32 | device_features_low;

    uint64_t driver_features = 0;

    if (device_features & VIRTIO_F_VERSION_1) driver_features |= VIRTIO_F_VERSION_1;
    else {
        virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_FAILED;
        mfence();
        serial_print("[VIRTIO] Modern 1.x Not Supported\n");
        return;
    }
    
    if (device_features & VIRTIO_RING_F_EVENT_IDX) driver_features |= VIRTIO_RING_F_EVENT_IDX;
    else {
        virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_FAILED;
        mfence();
        serial_print("[VIRTIO] Event Idx Not Supported\n");
        return;
    } 

    virtio_gpu.regions.common_cfg->driver_feature_select = 0;
    mfence();
    virtio_gpu.regions.common_cfg->driver_feature = (uint32_t)(driver_features & 0xFFFFFFFF);
    mfence();

    virtio_gpu.regions.common_cfg->driver_feature_select = 1;
    mfence();
    virtio_gpu.regions.common_cfg->driver_feature = (uint64_t)(driver_features >> 32);
    mfence();

    virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_FEATURES_OK;
    mfence();

    pit_wait_ms(6);

    if (!(virtio_gpu.regions.common_cfg->device_status & VIRTIO_STATUS_FEATURES_OK)){
        virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_FAILED;
        mfence();
        serial_print("[VIRTIO] Smth went wrong during features init\n");
        return;
    }

    serial_print("[VIRTIO] Feautes init success\n");    
}

virtqueue_t *create_virtio_gpu_queue(uint16_t count){
    virtqueue_t *vq = kmalloc(sizeof(virtqueue_t));

    uint64_t paddr = pmm_alloc_pages(3); 
    memset((void*)(paddr + DIRECT_OFFSET), 0, PAGE_SIZE_4KB * 3);

    vq->raw_memory_block = paddr;
    vq->queue_size = count;

    vq->desc = (struct vring_desc *)(paddr + DIRECT_OFFSET);
    vq->avail = (struct vring_avail *)(paddr + PAGE_SIZE_4KB + DIRECT_OFFSET);
    vq->used = (struct vring_used *)(paddr + PAGE_SIZE_4KB * 2 + DIRECT_OFFSET);

    return vq;
}

void configure_and_start_queue(void){
    setIDTGate(VIRTGPU_CTRLQ_IDT_VECTOR, (uint64_t)virtgpu_controlq_stub, 0x8E, 0);
    setIDTGate(VIRTGPU_CFG_IDT_VECTOR, (uint64_t)virtgpu_config_stub, 0x8E, 0);

    pci_enable_bus_master(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func);
    pci_set_msix_vector(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, VIRTGPU_CTRLQ_IDT_VECTOR, VIRTGPU_CTRLQ_MSI_VECTOR, 0);
    pci_set_msix_vector(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func, VIRTGPU_CFG_IDT_VECTOR, VIRTGPU_CFG_MSI_VECTOR, 0);
    pci_enable_msix(virtio_gpu.bus, virtio_gpu.dev, virtio_gpu.func);

    virtio_gpu.regions.common_cfg->config_msix_vector = VIRTGPU_CFG_MSI_VECTOR;
    mfence();

    virtio_gpu.regions.common_cfg->queue_select = 0;
    mfence();

    virtio_gpu.regions.common_cfg->queue_msix_vector = 0;
    mfence();

    uint16_t hardware_queue_size = virtio_gpu.regions.common_cfg->queue_size;

    virtio_gpu.controlq = create_virtio_gpu_queue(hardware_queue_size);

    virtio_gpu.regions.common_cfg->queue_size = hardware_queue_size;
    virtio_gpu.regions.common_cfg->queue_desc  = (uint64_t)virtio_gpu.controlq->desc - DIRECT_OFFSET;
    virtio_gpu.regions.common_cfg->queue_avail = (uint64_t)virtio_gpu.controlq->avail - DIRECT_OFFSET;
    virtio_gpu.regions.common_cfg->queue_used  = (uint64_t)virtio_gpu.controlq->used - DIRECT_OFFSET;
    mfence();

    virtio_gpu.regions.common_cfg->queue_enable = 1;
    mfence();

    virtio_gpu.regions.common_cfg->device_status |= VIRTIO_STATUS_DRIVER_OK;
    mfence();

    serial_print("[VIRTIO] Controlq Successfully Activated with qsize %d\n", hardware_queue_size);
}

void virtgpu_controlq_handler(struct InterruptRegisters *regs){
    virtio_gpu.virtgpu_blocked_thread->state = READY;
    enqueue_thread(virtio_gpu.virtgpu_blocked_thread);
}

void virtgpu_config_handler(struct InterruptRegisters *regs){
    serial_print("[VIRTIO] Config Change\n");
    uint32_t read = virtio_gpu.regions.device_cfg->events_clear;
    virtio_gpu.regions.device_cfg->events_clear = read;
}