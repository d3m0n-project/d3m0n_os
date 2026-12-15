#include "platform.h"

#if D3M0N_QEMU_VIRTIO_GPU
#include "peripheral/virtio_block.h"
#include "peripheral/virtio_mmio.h"

#define VIRTIO_BLOCK_DEVICE_ID 2u
#define VIRTIO_BLOCK_SECTOR_SIZE 512u
#define VIRTIO_BLOCK_MAX_SECTORS (UINT32_MAX / VIRTIO_BLOCK_SECTOR_SIZE)

typedef struct
{
	uint32_t type;
	uint32_t reserved;
	uint64_t sector;
} __attribute__((packed)) t_virtio_block_request;

static t_virtio_device g_block_device;
static t_virtio_queue g_block_queue __attribute__((aligned(4096)));
static uint64_t g_block_capacity;
static t_virtio_block_request g_block_request;
static uint8_t g_block_status;

static int virtio_block_transfer(uint32_t type, uint32_t lba, uint32_t count, void *buffer, int device_reads)
{
	t_virtio_segment segments[3];
	uint32_t byte_count;

	if (!g_block_device.queue || !buffer || !count || count > VIRTIO_BLOCK_MAX_SECTORS ||
		(uint64_t)lba + count > g_block_capacity)
		return -1;
	byte_count = count * VIRTIO_BLOCK_SECTOR_SIZE;
	g_block_request.type = type;
	g_block_request.reserved = 0;
	g_block_request.sector = lba;
	g_block_status = 0xFF;
	segments[0] = (t_virtio_segment){(uint32_t)(uintptr_t)&g_block_request,
		sizeof(g_block_request), 0};
	segments[1] = (t_virtio_segment){(uint32_t)(uintptr_t)buffer,
		byte_count, !device_reads};
	segments[2] = (t_virtio_segment){(uint32_t)(uintptr_t)&g_block_status, 1, 1};
	if (virtio_mmio_submit(&g_block_device, segments, 3))
		return -1;
	return g_block_status == 0 ? 0 : -1;
}

int virtio_block_init(void)
{
	volatile uint32_t *config;

	if (virtio_mmio_init(&g_block_device, VIRTIO_BLOCK_DEVICE_ID, &g_block_queue))
		return -1;
	config = (volatile uint32_t *)(uintptr_t)(g_block_device.base + 0x100u);
	g_block_capacity = (uint64_t)config[0] | ((uint64_t)config[1] << 32);
	if (!g_block_capacity)
		return -1;
	return 0;
}

int virtio_block_read(uint32_t lba, uint32_t count, uint8_t *buffer)
{
	return virtio_block_transfer(0, lba, count, buffer, 0);
}

int virtio_block_write(uint32_t lba, uint32_t count, const uint8_t *buffer)
{
	return virtio_block_transfer(1, lba, count, (void *)buffer, 1);
}
#endif
