#include "types.h"
#include "log.h"
#include "memory/memory.h"

typedef struct block
{
    uint32_t			magic;
    uint8_t			free;
	uint32_t		size;
    struct block	*next;
}	block_t;

#define BLOCK_MAGIC 0xB10C4A11u

static block_t	*heap = (block_t *)HEAP_START;

int heap_init(void)
{
	if (HEAP_SIZE <= sizeof(block_t))
		return 1;

	heap->size = HEAP_SIZE - sizeof(block_t);
	heap->free = 1;
	heap->magic = BLOCK_MAGIC;
	heap->next = 0;

	return 0;
}

void	*kmalloc(uint32_t size)
{
	if (size > UINT32_MAX - 7)
		return 0;
	size = (size + 7) & ~7; // align to 8 bytes

	block_t *current = heap;
	while (current)
	{
		if (current->free && current->size >= size)
		{
			// check if we can split the block
			if (current->size >= size + sizeof(block_t) + 8)
			{
				block_t *new_block = (block_t *)((uint8_t *)current + sizeof(block_t) + size);
				new_block->size = current->size - size - sizeof(block_t);
				new_block->free = 1;
				new_block->magic = BLOCK_MAGIC;
				new_block->next = current->next;

				current->next = new_block;
				current->size = size;
			}
			current->free = 0;
			#if TRACK_MEMORY_USAGE
			uint64_t	used = 0;
			uint64_t	total = 0;
			get_memory_usage(&used, &total);
			float percentage = (100.0f * (float)used) / (float)total;
			int integer_part = (int)percentage;
			int decimal_part = (int)((percentage - integer_part) * 100.0f + 0.5f);
			log("MEMORY USAGE: %llu/%llu [%d.%d%%]\n", LOG_INFO | LOG_INDENT, used, total, integer_part, decimal_part);
			#endif
			return (void *)((uint8_t *)current + sizeof(block_t));
		}
		current = current->next;
	}
	return 0;
}

int kfree(void *ptr)
{
	block_t	*block = 0;
	block_t	*current;

	if (!ptr)
		return 1;

	if ((uint8_t *)ptr < HEAP_START || (uint8_t *)ptr >= HEAP_END)
	{
		log("FREE INVALID POINTER 0x%p\n", LOG_WARNING, ptr);
		return 1;
	}

	current = heap;
	while (current)
	{
		uintptr_t address = (uintptr_t)current;
		if (address < (uintptr_t)HEAP_START || address >= (uintptr_t)HEAP_END ||
			current->magic != BLOCK_MAGIC || current->size > (uintptr_t)HEAP_END - address - sizeof(block_t))
			return 1;
		if (ptr == (void *)((uint8_t *)current + sizeof(block_t)))
		{
			block = current;
			break;
		}
		current = current->next;
	}
	if (!block)
		return 1;
	if (block->free)
	{
		log("DOUBLE FREE 0x%p\n", LOG_WARNING, ptr);
		return 1;
	}
	block->free = 1;
	if (block->next && block->next->free)
	{
		block->size += sizeof(block_t) + block->next->size;
		block->next = block->next->next;
	}
	current = heap;
	while (current && current->next != block)
		current = current->next;
	if (current && current->free)
	{
		current->size += sizeof(block_t) + block->size;
		current->next = block->next;
	}
	return 0;
}

void	*memcpy(void *dst, const void *src, uint32_t size)
{
	for (uint32_t i=0; i<size; i++)
		((unsigned char *)dst)[i] = ((unsigned char *)src)[i];
	return dst;
}

void	*calloc(uint32_t count, uint32_t size)
{
	uint32_t total;
	void	*ptr;

	if (size && count > UINT32_MAX / size)
		return (0);
	total = count * size;
	ptr = kmalloc(total);
	if (!ptr)
		return (0);
	memset(ptr, 0, total);
	return (ptr);
}

void	*malloc(uint32_t size)
{
	return (kmalloc(size));
}

void	free(void *ptr)
{
	if (ptr)
		kfree(ptr);
}

void	*memset(void *dst, int c, uint32_t size)
{
	for (uint32_t i=0; i<size; i++)
		((unsigned char *)dst)[i] = (unsigned char)c;
	return dst;
}

void	get_memory_usage(uint64_t *used, uint64_t *total)
{
	block_t	*block = heap;
	*used = 0;
	*total = 0;
	while (block)
	{
		if (!block->free)
			*used += block->size;
		*total += block->size;
		block = block->next;
	}
}
