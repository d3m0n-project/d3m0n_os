#ifndef VIRTIO_GPU_H
#define VIRTIO_GPU_H

#include "types.h"

int virtio_gpu_init(uint32_t width, uint32_t height);
uint32_t *virtio_gpu_framebuffer(uint32_t *pitch);
int virtio_gpu_present_region(int x, int y, int width, int height);

#endif
