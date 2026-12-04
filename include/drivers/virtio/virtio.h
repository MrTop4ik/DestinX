#pragma once
#include <stdint.h>
#include <stddef.h>
#include <arch/x86_64/drivers/pci.h>
#include <arch/x86_64/drivers/timers/pit.h>
#include <arch/x86_64/tables/idt.h>
#include <arch/x86_64/drivers/pci.h>
#include <kernel/scheduler/thread.h>

#define VIRTIO_VENDOR_ID 0x1AF4
#define VIRTIO_GPU_DEVID 0x1050

#define VIRTIO_GPU_F_VIRGL      (1ULL << 0)
#define VIRTIO_RING_F_EVENT_IDX (1ULL << 29)
#define VIRTIO_F_VERSION_1      (1ULL << 32)

#define COMMON_CFG_TYPE 1
#define NOTIFY_CFG_TYPE 2
#define DEVICE_CFG_TYPE 4

#define COMMON_CFG_VIRT 0xFFFFFFFFFFFC0000
#define NOTIFY_CFG_VIRT 0xFFFFFFFFFFFD0000
#define DEVICE_CFG_VIRT 0xFFFFFFFFFFFE0000

#define VIRTIO_STATUS_RESET          0x00
#define VIRTIO_STATUS_ACKNOWLEDGE    0x01
#define VIRTIO_STATUS_DRIVER         0x02
#define VIRTIO_STATUS_FEATURES_OK    0x08
#define VIRTIO_STATUS_DRIVER_OK      0x80
#define VIRTIO_STATUS_FAILED         0x80

#define VIRTQ_DESC_F_NEXT   1
#define VIRTQ_DESC_F_WRITE  2

#define VIRTGPU_CTRLQ_MSI_VECTOR 0x0
#define VIRTGPU_CFG_MSI_VECTOR   0x1
#define VIRTGPU_CTRLQ_IDT_VECTOR 0x32
#define VIRTGPU_CFG_IDT_VECTOR   0x33

#define VIRTIO_MSI_NO_VECTOR 0xFFFF

#define VIRTIO_GPU_EVENT_DISPLAY (1 << 0)

struct virtio_pci_common_cfg {
    uint32_t device_feature_select;
    uint32_t device_feature;
    uint32_t driver_feature_select;
    uint32_t driver_feature;
    uint16_t config_msix_vector;
    uint16_t num_queues;
    uint8_t  device_status;
    uint8_t  config_generation;
    uint16_t queue_select;
    uint16_t queue_size;
    uint16_t queue_msix_vector;
    uint16_t queue_enable;
    uint16_t queue_notify_off;
    uint64_t queue_desc;
    uint64_t queue_avail;
    uint64_t queue_used;
}__attribute__((packed));

struct virtio_gpu_config {
    uint32_t events_read;
    uint32_t events_clear;
    uint32_t num_scanouts;
    uint32_t reserved;
}__attribute__((packed));

struct vring_desc {
    uint64_t addr;  
    uint32_t len;   
    uint16_t flags; 
    uint16_t next;  
};

struct vring_avail {
    uint16_t flags;
    uint16_t idx;
    uint16_t ring[];
};

struct vring_used_elem {
    uint32_t id;
    uint32_t len;
};

struct vring_used {
    uint16_t flags;
    uint16_t idx;
    struct vring_used_elem ring[];
};

typedef struct {
    struct vring_desc  *desc;
    struct vring_avail *avail;
    struct vring_used  *used;
    uint64_t raw_memory_block;
    uint16_t queue_size;
    uint16_t last_seen_used;
} virtqueue_t;

typedef struct {
    uint8_t  common_bar;
    uint32_t common_offset;
    uint64_t common_bar_addr;
    uint8_t  notify_bar;
    uint32_t notify_offset;
    uint64_t notify_bar_addr;
    uint32_t notify_multiplier;
    uint8_t  device_bar;
    uint32_t device_offset;
    uint64_t device_bar_addr;

    volatile struct virtio_pci_common_cfg *common_cfg;
    volatile struct virtio_gpu_config *device_cfg;
    volatile uint64_t *notify_cfg;
} vgpu_regions_t;

typedef struct {
    uint8_t bus;
    uint8_t dev;
    uint8_t func;
    vgpu_regions_t regions;
    virtqueue_t *controlq;
    thread_t *virtgpu_blocked_thread;
} virtio_gpu_pci_dev_t;

extern virtio_gpu_pci_dev_t virtio_gpu;;

void find_virtio_gpu(void);
void parse_virtio_gpu_capabilities(void);
void map_virtio_gpu_capablities(void);
void init_virtio_gpu_handshake(void);
void init_virtio_gpu_features(void);
virtqueue_t *create_virtio_gpu_queue(uint16_t count);
void configure_and_start_queue(void);
void virtgpu_controlq_handler(struct InterruptRegisters *regs);
void virtgpu_config_handler(struct InterruptRegisters *regs);
