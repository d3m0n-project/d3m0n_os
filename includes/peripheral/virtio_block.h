#ifndef VIRTIO_BLOCK_H
#define VIRTIO_BLOCK_H

#include "types.h"

int virtio_block_init(void);
int virtio_block_read(uint32_t lba, uint32_t count, uint8_t *buffer);
int virtio_block_write(uint32_t lba, uint32_t count, const uint8_t *buffer);

#endif
