#include "platform.h"

#if D3M0N_QEMU_VIRTIO_GPU
#include "display/virtio_gpu.h"
#include "log.h"
#include "memory/memory.h"
#include "memory/mmu.h"
#include "peripheral/virtio_mmio.h"

#define VIRTIO_GPU_DEVICE_ID					16u
#define VIRTIO_GPU_RESOURCE_ID					1u
#define VIRTIO_GPU_MAX_WIDTH					640u
#define VIRTIO_GPU_MAX_HEIGHT					480u
#define VIRTIO_GPU_FORMAT_R8G8B8A8_UNORM		67u
#define VIRTIO_GPU_CMD_RESOURCE_CREATE_2D		0x0101u
#define VIRTIO_GPU_CMD_RESOURCE_UNREF			0x0102u
#define VIRTIO_GPU_CMD_SET_SCANOUT				0x0103u
#define VIRTIO_GPU_CMD_RESOURCE_FLUSH			0x0104u
#define VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D		0x0105u
#define VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING	0x0106u
#define VIRTIO_GPU_RESP_OK_NODATA				0x1100u

typedef struct
{
	uint32_t type;
	uint32_t flags;
	uint64_t fence_id;
	uint32_t context_id;
	uint32_t padding;
} __attribute__((packed))	t_virtio_gpu_header;

typedef struct
{
	uint32_t x;
	uint32_t y;
	uint32_t width;
	uint32_t height;
} __attribute__((packed))	t_virtio_gpu_rect;

typedef struct
{
	t_virtio_gpu_header header;
	uint32_t resource_id;
	uint32_t format;
	uint32_t width;
	uint32_t height;
} __attribute__((packed))	t_virtio_gpu_create;

typedef struct
{
	t_virtio_gpu_header header;
	uint32_t resource_id;
	uint32_t entries;
	uint64_t address;
	uint32_t length;
	uint32_t padding;
} __attribute__((packed))	t_virtio_gpu_attach;

typedef struct
{
	t_virtio_gpu_header header;
	t_virtio_gpu_rect rect;
	uint32_t scanout_id;
	uint32_t resource_id;
} __attribute__((packed))	t_virtio_gpu_scanout;

typedef struct
{
	t_virtio_gpu_header header;
	t_virtio_gpu_rect rect;
	uint64_t offset;
	uint32_t resource_id;
	uint32_t padding;
} __attribute__((packed))	t_virtio_gpu_transfer;

typedef struct
{
	t_virtio_gpu_header header;
	t_virtio_gpu_rect rect;
	uint32_t resource_id;
	uint32_t padding;
} __attribute__((packed))	t_virtio_gpu_flush;

typedef struct
{
	uint32_t type;
	uint32_t flags;
	uint64_t fence_id;
	uint32_t context_id;
	uint32_t padding;
} __attribute__((packed))	t_virtio_gpu_response;

static t_virtio_device	g_gpu_device;
static t_virtio_queue	g_gpu_queue __attribute__((aligned(4096)));
static uint32_t			g_framebuffer[VIRTIO_GPU_MAX_WIDTH * VIRTIO_GPU_MAX_HEIGHT]	__attribute__((aligned(4096)));
static uint32_t			g_width;
static uint32_t			g_height;

static int virtio_gpu_command(void *command, uint32_t command_size)
{
	t_virtio_gpu_response response;
	t_virtio_segment segments[2];

	memset(&response, 0, sizeof(response));
	segments[0] = (t_virtio_segment){(uint32_t)(uintptr_t)command, command_size, 0};
	segments[1] = (t_virtio_segment){(uint32_t)(uintptr_t)&response, sizeof(response), 1};
	if (virtio_mmio_submit(&g_gpu_device, segments, 2))
	{
		log("virtio-GPU command 0x%x transport failed\n", LOG_ERROR, ((t_virtio_gpu_header *)command)->type);
		return -1;
	}
	if (response.type != VIRTIO_GPU_RESP_OK_NODATA)
	{
		log("virtio-GPU command 0x%x returned 0x%x\n", LOG_ERROR, ((t_virtio_gpu_header *)command)->type, response.type);
		return -1;
	}
	return 0;
}

static int virtio_gpu_transfer_and_flush(const t_virtio_gpu_rect *rect)
{
	t_virtio_gpu_transfer transfer;
	t_virtio_gpu_flush flush;

	for (uint32_t row = 0; row < rect->height; ++row)
	{
		uint32_t *pixels = g_framebuffer + (rect->y + row) * g_width + rect->x;
		mmu_clean_invalidate_dcache_range((uint32_t)(uintptr_t)pixels, rect->width * sizeof(*pixels));
	}

	memset(&transfer, 0, sizeof(transfer));
	transfer.header.type = VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D;
	transfer.rect = *rect;
	transfer.resource_id = VIRTIO_GPU_RESOURCE_ID;
	if (virtio_gpu_command(&transfer, sizeof(transfer)))
		return -1;
	memset(&flush, 0, sizeof(flush));
	flush.header.type = VIRTIO_GPU_CMD_RESOURCE_FLUSH;
	flush.rect = *rect;
	flush.resource_id = VIRTIO_GPU_RESOURCE_ID;
	return virtio_gpu_command(&flush, sizeof(flush));
}

int virtio_gpu_init(uint32_t width, uint32_t height)
{
	t_virtio_gpu_create create;
	t_virtio_gpu_attach attach;
	t_virtio_gpu_scanout scanout;
	t_virtio_gpu_rect full_rect;

	if (!width || !height || width > VIRTIO_GPU_MAX_WIDTH || height > VIRTIO_GPU_MAX_HEIGHT)
		return -1;
	if (virtio_mmio_init(&g_gpu_device, VIRTIO_GPU_DEVICE_ID, &g_gpu_queue))
		return -1;
	g_width = width;
	g_height = height;
	memset(g_framebuffer, 0, sizeof(g_framebuffer));

	memset(&create, 0, sizeof(create));
	create.header.type = VIRTIO_GPU_CMD_RESOURCE_CREATE_2D;
	create.resource_id = VIRTIO_GPU_RESOURCE_ID;
	create.format = VIRTIO_GPU_FORMAT_R8G8B8A8_UNORM;
	create.width = width;
	create.height = height;
	if (virtio_gpu_command(&create, sizeof(create)))
	{
		log("virtio-GPU resource creation failed\n", LOG_ERROR);
		return -1;
	}

	memset(&attach, 0, sizeof(attach));
	attach.header.type = VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING;
	attach.resource_id = VIRTIO_GPU_RESOURCE_ID;
	attach.entries = 1;
	attach.address = (uint64_t)(uintptr_t)g_framebuffer;
	attach.length = width * height * sizeof(uint32_t);
	if (virtio_gpu_command(&attach, sizeof(attach)))
	{
		log("virtio-GPU framebuffer attachment failed\n", LOG_ERROR);
		return -1;
	}

	memset(&scanout, 0, sizeof(scanout));
	scanout.header.type = VIRTIO_GPU_CMD_SET_SCANOUT;
	scanout.rect.width = width;
	scanout.rect.height = height;
	scanout.resource_id = VIRTIO_GPU_RESOURCE_ID;
	if (virtio_gpu_command(&scanout, sizeof(scanout)))
	{
		log("virtio-GPU scanout setup failed\n", LOG_ERROR);
		return -1;
	}

	full_rect = (t_virtio_gpu_rect){0, 0, width, height};
	if (virtio_gpu_transfer_and_flush(&full_rect))
	{
		log("virtio-GPU initial framebuffer transfer failed\n", LOG_ERROR);
		return -1;
	}
	return 0;
}

uint32_t *virtio_gpu_framebuffer(uint32_t *pitch)
{
	if (pitch)
		*pitch = g_width * sizeof(uint32_t);
	return g_width && g_height ? g_framebuffer : 0;
}

int virtio_gpu_present_region(int x, int y, int width, int height)
{
	t_virtio_gpu_rect rect;
	int right;
	int bottom;

	if (!g_width || !g_height || width <= 0 || height <= 0)
		return -1;

	if (x < 0)
	{
		width += x;
		x = 0;
	}
	if (y < 0)
	{
		height += y;
		y = 0;
	}
	right = x + width;
	bottom = y + height;
	if (right > (int)g_width)
		right = (int)g_width;
	if (bottom > (int)g_height)
		bottom = (int)g_height;
	if (x >= right || y >= bottom)
		return 0;
	rect = (t_virtio_gpu_rect){(uint32_t)x, (uint32_t)y, (uint32_t)(right - x), (uint32_t)(bottom - y)};

	return virtio_gpu_transfer_and_flush(&rect);
}
#endif
