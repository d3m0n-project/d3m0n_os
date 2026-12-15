#ifndef VIRTIO_MMIO_H
#define VIRTIO_MMIO_H

#include "types.h"

#define VIRTIO_QUEUE_SIZE 8
#define VIRTIO_QUEUE_CAPACITY 64
#define VIRTIO_MAX_SEGMENTS 8

typedef struct
{
	uint64_t address;
	uint32_t length;
	uint16_t flags;
	uint16_t next;
} __attribute__((packed)) t_virtio_desc;

typedef struct
{
	uint16_t flags;
	volatile uint16_t index;
	volatile uint16_t ring[VIRTIO_QUEUE_CAPACITY];
	uint16_t used_event;
} __attribute__((aligned(2))) t_virtio_avail;

typedef struct
{
	uint32_t id;
	uint32_t length;
} __attribute__((packed)) t_virtio_used_element;

typedef struct
{
	uint16_t flags;
	volatile uint16_t index;
	volatile t_virtio_used_element ring[VIRTIO_QUEUE_CAPACITY];
	uint16_t avail_event;
} __attribute__((aligned(4))) t_virtio_used;

typedef struct
{
	t_virtio_desc descriptors[VIRTIO_QUEUE_CAPACITY] __attribute__((aligned(16)));
	t_virtio_avail available;
	t_virtio_used used;
} __attribute__((aligned(16))) t_virtio_queue;

typedef struct
{
	uint32_t address;
	uint32_t length;
	int device_writable;
} t_virtio_segment;

typedef struct
{
	uint32_t base;
	uint32_t device_id;
	uint32_t queue_size;
	uint16_t last_used;
	uint16_t async_next_desc;
	uint64_t async_busy;
	t_virtio_queue *queue;
} t_virtio_device;

int virtio_mmio_init(t_virtio_device *device, uint32_t device_id, t_virtio_queue *queue);
int virtio_mmio_init_instance(t_virtio_device *device, uint32_t device_id,
	uint32_t instance, t_virtio_queue *queue, uint32_t queue_size);
int virtio_mmio_submit(t_virtio_device *device, const t_virtio_segment *segments, uint32_t count);
int virtio_mmio_submit_async(t_virtio_device *device,
	const t_virtio_segment *segment, uint16_t *descriptor_id);
int virtio_mmio_poll(t_virtio_device *device, uint16_t *descriptor_id);

#endif
