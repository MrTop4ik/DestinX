#pragma once
#include <stdint.h>
#include <stddef.h>
#include <arch/x86_64/drivers/serial.h>
#include <libc/string.h>
#include <mm/vmalloc.h>
#include <drivers/virtio/virtio.h>

#define VIRTIO_GPU_CMD_RESOURCE_CREATE_2D       0x0101
#define VIRTIO_GPU_CMD_RESOURCE_UNREF           0x0102
#define VIRTIO_GPU_CMD_SET_SCANOUT              0x0103
#define VIRTIO_GPU_CMD_RESOURCE_FLUSH           0x0104
#define VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D      0x0105
#define VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING  0x0106
#define VIRTIO_GPU_CMD_RESOURCE_DETACH_BACKING  0x0107

#define VIRTIO_GPU_RESP_OK_NODATA              0x1100
#define VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM       1

#define MAX_REQ_LEN     128
#define MAX_RESP_LEM    64

#define VIRTIO_GPU_FLAG_FENCE (1 << 0)

struct virtio_gpu_ctrl_hdr {
    uint32_t type;
    uint32_t flags;
    uint64_t fence_id;
    uint32_t ctx_id;
    uint32_t padding;
}__attribute__((packed));

struct virtio_gpu_resource_create_2d {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t format;
    uint32_t width;
    uint32_t height;
}__attribute__((packed));

struct virtio_gpu_ctrl_resp {
    struct virtio_gpu_ctrl_hdr hdr; 
}__attribute__((packed));

struct virtio_gpu_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
}__attribute__((packed));

struct virtio_gpu_mem_entry {
    uint64_t addr;
    uint32_t length;
    uint32_t padding;
}__attribute__((packed));

struct virtio_gpu_resource_attach_backing {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t nr_entries;
    struct virtio_gpu_mem_entry entry;
}__attribute__((packed));

struct virtio_gpu_set_scanout {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint32_t scanout_id;
    uint32_t resource_id;
}__attribute__((packed));

struct virtio_gpu_transfer_to_host_2d {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint64_t offset;
    uint32_t resource_id;
    uint32_t padding;
}__attribute__((packed));

struct virtio_gpu_resource_flush {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint32_t resource_id;
    uint32_t padding;
} __attribute__((packed));

typedef struct virtio_gpu_cmd_node {
    uint8_t  cmd_data[MAX_REQ_LEN] __attribute__((aligned(64)));
    uint32_t cmd_len;
    uint8_t  resp_data[MAX_RESP_LEM] __attribute__((aligned(64)));
    uint32_t resp_len;
    struct virtio_gpu_cmd_node *next;
    struct virtio_gpu_cmd_node *prev;
} virtio_gpu_cmd_node_t;

void virtio_gpu_push_command(void *cmd, uint32_t cmd_len, uint32_t resp_len);
void virtio_gpu_flush_commands(virtqueue_t *vq);
void virtio_gpu_create_canvas(uint32_t resource_id, uint32_t width, uint32_t height);
void virtio_gpu_attach_backing(uint32_t resource_id, uint64_t phys_addr, uint32_t size_bytes);
void virtio_gpu_set_scanout(uint32_t resource_id, uint32_t width, uint32_t height);
void virtio_gpu_transfer_to_host(uint32_t resource_id, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void virtio_gpu_flush_screen(uint32_t resource_id, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
void add_cmd_to_list(virtio_gpu_cmd_node_t *node);
