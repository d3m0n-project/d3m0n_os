#include "platform.h"

#if D3M0N_QEMU_VIRTIO_GPU
#include "peripheral/virtio_mmio.h"
#include "memory/memory.h"
#include "log.h"

#define VIRTIO_MMIO_BASE			0x0A000000u
#define VIRTIO_MMIO_SLOT_SIZE		0x200u
#define VIRTIO_MMIO_SLOT_COUNT		32u

#define VIRTIO_MMIO_MAGIC			0x000u
#define VIRTIO_MMIO_VERSION			0x004u
#define VIRTIO_MMIO_DEVICE_ID		0x008u
#define VIRTIO_MMIO_STATUS			0x070u
#define VIRTIO_MMIO_DEVICE_FEATURES_SEL	0x014u
#define VIRTIO_MMIO_DEVICE_FEATURES	0x010u
#define VIRTIO_MMIO_DRIVER_FEATURES_SEL	0x024u
#define VIRTIO_MMIO_DRIVER_FEATURES	0x020u
#define VIRTIO_MMIO_QUEUE_SEL		0x030u
#define VIRTIO_MMIO_QUEUE_NUM_MAX	0x034u
#define VIRTIO_MMIO_QUEUE_NUM		0x038u
#define VIRTIO_MMIO_QUEUE_READY		0x044u
#define VIRTIO_MMIO_QUEUE_NOTIFY	0x050u
#define VIRTIO_MMIO_QUEUE_DESC_LOW	0x080u
#define VIRTIO_MMIO_QUEUE_DESC_HIGH	0x084u
#define VIRTIO_MMIO_QUEUE_AVAIL_LOW	0x090u
#define VIRTIO_MMIO_QUEUE_AVAIL_HIGH	0x094u
#define VIRTIO_MMIO_QUEUE_USED_LOW	0x0A0u
#define VIRTIO_MMIO_QUEUE_USED_HIGH	0x0A4u

#define VIRTIO_STATUS_ACKNOWLEDGE	1u
#define VIRTIO_STATUS_DRIVER		2u
#define VIRTIO_STATUS_DRIVER_OK		4u
#define VIRTIO_STATUS_FEATURES_OK	8u
#define VIRTIO_STATUS_FAILED		128u
#define VIRTIO_FEATURE_VERSION_1	0u
#define VIRTIO_DESC_NEXT			1u
#define VIRTIO_DESC_WRITE			2u
#define VIRTIO_TIMEOUT				10000000u

static volatile uint32_t *virtio_register(uint32_t base, uint32_t offset)
{
	return (volatile uint32_t *)(uintptr_t)(base + offset);
}

static uint32_t virtio_read(uint32_t base, uint32_t offset)
{
	return *virtio_register(base, offset);
}

static void virtio_write(uint32_t base, uint32_t offset, uint32_t value)
{
	*virtio_register(base, offset) = value;
}

static void virtio_memory_barrier(void)
{
	__asm__ volatile("dmb ish" ::: "memory");
}

static int virtio_negotiate_features(uint32_t base, uint32_t version)
{
	uint32_t host_features;
	uint32_t guest_features = 0;

	virtio_write(base, VIRTIO_MMIO_DEVICE_FEATURES_SEL, 0);
	host_features = virtio_read(base, VIRTIO_MMIO_DEVICE_FEATURES);
	(void)host_features;
	if (version >= 2)
	{
		virtio_write(base, VIRTIO_MMIO_DEVICE_FEATURES_SEL, 1);
		host_features = virtio_read(base, VIRTIO_MMIO_DEVICE_FEATURES);
		if (host_features & (1u << VIRTIO_FEATURE_VERSION_1))
			guest_features = (1u << VIRTIO_FEATURE_VERSION_1);
		else
			return -1;
		virtio_write(base, VIRTIO_MMIO_DRIVER_FEATURES_SEL, 1);
		virtio_write(base, VIRTIO_MMIO_DRIVER_FEATURES, guest_features);
	}
	virtio_write(base, VIRTIO_MMIO_DRIVER_FEATURES_SEL, 0);
	virtio_write(base, VIRTIO_MMIO_DRIVER_FEATURES, 0);
	return 0;
}

int virtio_mmio_init_instance(t_virtio_device *device, uint32_t device_id,
	uint32_t instance, t_virtio_queue *queue, uint32_t queue_size)
{
	uint32_t slot;
	uint32_t version = 0;
	uint32_t queue_max;
	uintptr_t address;
	uint32_t matching_devices = 0;

	if (!device || !queue || !queue_size || queue_size > VIRTIO_QUEUE_CAPACITY)
		return -1;
	for (slot = 0; slot < VIRTIO_MMIO_SLOT_COUNT; ++slot)
	{
		uint32_t base = VIRTIO_MMIO_BASE + slot * VIRTIO_MMIO_SLOT_SIZE;
		if (virtio_read(base, VIRTIO_MMIO_MAGIC) != 0x74726976u)
			continue;
		if (virtio_read(base, VIRTIO_MMIO_DEVICE_ID) != device_id)
			continue;
		if (matching_devices++ != instance)
			continue;
		version = virtio_read(base, VIRTIO_MMIO_VERSION);
		if (version < 2)
		{
			log("virtio-mmio device %u has unsupported version %u\n", LOG_ERROR, device_id, version);
			return -1;
		}
		device->base = base;
		device->device_id = device_id;
		break;
	}
	if (slot == VIRTIO_MMIO_SLOT_COUNT)
	{
		log("virtio-mmio device %u not found\n", LOG_ERROR, device_id);
		return -1;
	}

	virtio_write(device->base, VIRTIO_MMIO_STATUS, 0);
	virtio_write(device->base, VIRTIO_MMIO_STATUS, VIRTIO_STATUS_ACKNOWLEDGE);
	virtio_write(device->base, VIRTIO_MMIO_STATUS,
		VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);
	if (virtio_negotiate_features(device->base, version))
	{
		log("virtio-mmio device %u lacks VERSION_1 feature\n", LOG_ERROR, device_id);
		goto failed;
	}
	virtio_write(device->base, VIRTIO_MMIO_STATUS,
		VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK);
	if (!(virtio_read(device->base, VIRTIO_MMIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))
	{
		log("virtio-mmio device %u rejected negotiated features\n", LOG_ERROR, device_id);
		goto failed;
	}

	memset(queue, 0, sizeof(*queue));
	device->queue = queue;
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_SEL, 0);
	queue_max = virtio_read(device->base, VIRTIO_MMIO_QUEUE_NUM_MAX);
	if (queue_max < queue_size)
	{
		log("virtio-mmio device %u queue max %u is smaller than requested %u\n",
			LOG_ERROR, device_id, queue_max, queue_size);
		goto failed;
	}
	device->queue_size = queue_size;
	device->async_next_desc = 0;
	device->async_busy = 0;
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_NUM, device->queue_size);

	address = (uintptr_t)queue->descriptors;
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_DESC_LOW, (uint32_t)address);
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_DESC_HIGH, 0);
	address = (uintptr_t)&queue->available;
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_AVAIL_LOW, (uint32_t)address);
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_AVAIL_HIGH, 0);
	address = (uintptr_t)&queue->used;
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_USED_LOW, (uint32_t)address);
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_USED_HIGH, 0);
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_READY, 1);
	if (!virtio_read(device->base, VIRTIO_MMIO_QUEUE_READY))
	{
		log("virtio-mmio device %u queue did not become ready\n", LOG_ERROR, device_id);
		goto failed;
	}
	device->last_used = queue->used.index;
	virtio_write(device->base, VIRTIO_MMIO_STATUS,
		VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER |
		VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK);
	virtio_memory_barrier();
	return 0;

failed:
	virtio_write(device->base, VIRTIO_MMIO_STATUS,
		virtio_read(device->base, VIRTIO_MMIO_STATUS) | VIRTIO_STATUS_FAILED);
	device->queue = 0;
	return -1;
}

int virtio_mmio_init(t_virtio_device *device, uint32_t device_id, t_virtio_queue *queue)
{
	return virtio_mmio_init_instance(device, device_id, 0, queue, VIRTIO_QUEUE_SIZE);
}

int virtio_mmio_submit_async(t_virtio_device *device,
	const t_virtio_segment *segment, uint16_t *descriptor_id)
{
	t_virtio_queue *queue;
	uint16_t available_index;
	uint16_t desc;
	uint32_t scanned;
	uint64_t bit;

	if (!device || !device->queue || !segment || !segment->address ||
		!segment->length || !descriptor_id || !device->queue_size)
		return -1;
	queue = device->queue;
	desc = device->async_next_desc;
	for (scanned = 0; scanned < device->queue_size; ++scanned)
	{
		bit = (uint64_t)1 << desc;
		if (!(device->async_busy & bit))
			break;
		desc = (uint16_t)((desc + 1) % device->queue_size);
	}
	if (scanned == device->queue_size)
		return -1;
	bit = (uint64_t)1 << desc;
	queue->descriptors[desc].address = segment->address;
	queue->descriptors[desc].length = segment->length;
	queue->descriptors[desc].flags = segment->device_writable ? VIRTIO_DESC_WRITE : 0;
	queue->descriptors[desc].next = 0;
	virtio_memory_barrier();
	available_index = queue->available.index;
	queue->available.ring[available_index % device->queue_size] = desc;
	virtio_memory_barrier();
	queue->available.index = (uint16_t)(available_index + 1);
	device->async_busy |= bit;
	device->async_next_desc = (uint16_t)((desc + 1) % device->queue_size);
	virtio_memory_barrier();
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_NOTIFY, 0);
	*descriptor_id = desc;
	return 0;
}

int virtio_mmio_poll(t_virtio_device *device, uint16_t *descriptor_id)
{
	t_virtio_queue *queue;
	uint16_t used_index;
	t_virtio_used_element used;
	uint64_t bit;

	if (!device || !device->queue || !descriptor_id)
		return -1;
	queue = device->queue;
	virtio_memory_barrier();
	used_index = queue->used.index;
	if (used_index == device->last_used)
		return 0;
	used = queue->used.ring[device->last_used % device->queue_size];
	device->last_used = (uint16_t)(device->last_used + 1);
	if (used.id >= device->queue_size)
		return -1;
	bit = (uint64_t)1 << used.id;
	if (!(device->async_busy & bit))
		return -1;
	device->async_busy &= ~bit;
	*descriptor_id = (uint16_t)used.id;
	return 1;
}

int virtio_mmio_submit(t_virtio_device *device, const t_virtio_segment *segments, uint32_t count)
{
	t_virtio_queue *queue;
	uint16_t available_index;
	uint16_t used_index;
	uint32_t timeout;

	if (!device || !device->queue || !segments || !count ||
		count > device->queue_size || count > VIRTIO_MAX_SEGMENTS || device->async_busy)
		return -1;
	queue = device->queue;
	for (uint32_t i = 0; i < count; ++i)
	{
		if (!segments[i].address || !segments[i].length)
			return -1;
		queue->descriptors[i].address = segments[i].address;
		queue->descriptors[i].length = segments[i].length;
		queue->descriptors[i].flags = (i + 1 < count ? VIRTIO_DESC_NEXT : 0) |
			(segments[i].device_writable ? VIRTIO_DESC_WRITE : 0);
		queue->descriptors[i].next = (uint16_t)(i + 1);
	}
	virtio_memory_barrier();
	available_index = queue->available.index;
	queue->available.ring[available_index % device->queue_size] = 0;
	virtio_memory_barrier();
	queue->available.index = (uint16_t)(available_index + 1);
	virtio_memory_barrier();
	virtio_write(device->base, VIRTIO_MMIO_QUEUE_NOTIFY, 0);

	for (timeout = VIRTIO_TIMEOUT; timeout; --timeout)
	{
		virtio_memory_barrier();
		used_index = queue->used.index;
		if (used_index != device->last_used)
		{
			t_virtio_used_element used = queue->used.ring[device->last_used % device->queue_size];
			device->last_used = (uint16_t)(device->last_used + 1);
			return used.id == 0 ? 0 : -1;
		}
	}
	return -1;
}
#endif
