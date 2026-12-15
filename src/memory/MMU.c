#include "types.h"
#include "memory/mmu.h"
#include  "memory/memory.h"
#include "proc/elf.h"
#include "proc/proc.h"
#include "platform.h"

#define L1_ENTRIES				4096
#define L1_ALIGNMENT			0x4000

#define L2_ENTRIES				256
#define L2_ALIGNMENT			0x400

#define SECTION					0x2
#define COARSE_PAGE_TABLE		0x1
#define SMALL_PAGE				0x2

#define AP_PRIV_RW_USER_NONE	(1u << 10)
#define AP_PRIV_RW_USER_RW		(3u << 10)
#define AP_PRIV_RO_USER_RO		((1u << 15) | (2u << 10))
#define AP_FULL_ACCESS			(3u << 10)
#define DOMAIN0					(0u << 5)

#define L2_APX					(1u << 9)
#define L2_AP_SHIFT				4
#define L2_XN					(1u << 0)

#define L2_AP_PRIV_RW_USER_NONE	(1u << L2_AP_SHIFT)
#define L2_AP_PRIV_RW_USER_RW	(3u << L2_AP_SHIFT)
#define L2_AP_PRIV_RO_USER_RO	(L2_APX | (2u << L2_AP_SHIFT))

#define CACHEABLE		 		(1u << 3)
#define BUFFERABLE				(1u << 2)

#define XN						(1u << 4)

#define MMU_PAGE_SIZE		0x1000u
#define L1_INDEX(address)	((address) >> 20)
#define L2_INDEX(address)	(((address) >> 12) & 0xFFu)



static uint32_t	mmu_table[L1_ENTRIES] __attribute__((aligned(L1_ALIGNMENT), section(".mmu_table")));

extern	void	*stack_top;


void	mmu_write_ttbr0(uint32_t value)
{
	asm volatile(
		"mcr p15, 0, %0, c2, c0, 0"
		:
		: "r"(value)
		: "memory"
	);
}

static inline void mmu_write_ttbcr(uint32_t value)
{
	asm volatile(
		"mcr p15, 0, %0, c2, c0, 2"
		:
		: "r"(value)
		: "memory"
	);
}


static inline void	mmu_write_dacr(uint32_t value)
{
	asm volatile(
		"mcr p15, 0, %0, c3, c0, 0"
		:
		: "r"(value)
		: "memory"
	);
}


static inline uint32_t	mmu_read_sctlr(void)
{
	uint32_t value;
	asm volatile(
		"mrc p15, 0, %0, c1, c0, 0"
		: "=r"(value)
		:
		: "memory"
	);
	return value;
}


static inline void	mmu_write_sctlr(uint32_t value)
{
	asm volatile(
		"mcr p15, 0, %0, c1, c0, 0"
		:
		: "r"(value)
		: "memory"
	);
}


void	mmu_invalidate_tlb(void)
{
	uint32_t zero = 0;
	asm volatile(
		"mcr p15, 0, %0, c8, c7, 0"
		:
		: "r"(zero)
		: "memory"
	);
}


void	mmu_barrier(void)
{
	uint32_t zero = 0;
	asm volatile(
		"mcr p15, 0, %0, c7, c10, 4\n"
		"mcr p15, 0, %0, c7, c5, 4\n"
		:
		: "r"(zero)
		: "memory"
	);
}

void	mmu_cache_enable(void)
{
	uint32_t zero = 0;
	// invalidate instruction cache (ICIALLU)
	asm volatile(
		"mcr p15, 0, %0, c7, c5, 0\n"
		:
		: "r"(zero)
		: "memory"
	);
	// invalidate data cache (DCIALL, 2-way set-assoc)
	asm volatile(
		"mcr p15, 0, %0, c7, c6, 0\n"
		:
		: "r"(zero)
		: "memory"
	);
	// invalidate BTB (BTIMALL)
	asm volatile(
		"mcr p15, 0, %0, c7, c5, 6\n"
		:
		: "r"(zero)
		: "memory"
	);
	mmu_write_dacr(1);
	mmu_invalidate_tlb();
	mmu_barrier();

	uint32_t sctlr = mmu_read_sctlr();
	sctlr |= (1u << 0);    // MMU enabled
	sctlr |= (1u << 23);   // extended short-descriptor page-table format
	sctlr |= (1u << 2);    // data cache (C) enabled
	sctlr |= (1u << 12);   // instruction cache (I) enabled
	mmu_write_sctlr(sctlr);
	/* Enabling the MMU changes instruction and data translation.  Cortex-A53
	 * requires an instruction synchronization barrier before continuing. */
	asm volatile("isb" ::: "memory");
	mmu_barrier();
}

// clean (write back) the D-cache line containing addr (DCCMVAC)
void	mmu_clean_dcache_addr(uint32_t addr)
{
	uint32_t zero = 0;
	asm volatile(
		"mcr p15, 0, %0, c7, c10, 1\n"
		"mcr p15, 0, %1, c7, c10, 4\n"
		:
		: "r"(addr), "r"(zero)
		: "memory"
	);
}

// clean + invalidate the D-cache line containing addr (DCCIMVAC)
void	mmu_clean_invalidate_dcache_addr(uint32_t addr)
{
	uint32_t zero = 0;
	asm volatile(
		"mcr p15, 0, %0, c7, c14, 1\n"
		"mcr p15, 0, %1, c7, c10, 4\n"
		:
		: "r"(addr), "r"(zero)
		: "memory"
	);
}

// write back and invalidate every D-cache line covered by [base, base+size)
void	mmu_clean_invalidate_dcache_range(uint32_t base, uint32_t size)
{
	uint32_t line;
	uint32_t end = base + size;
	for (line = base & ~(uint32_t)31u; line < end; line += 32)
		mmu_clean_invalidate_dcache_addr(line);
	mmu_barrier();
}

static inline uint32_t	coarse_descriptor(uint32_t l2_address)
{
	uint32_t descriptor;
	descriptor = l2_address & 0xFFFFFC00u;
	descriptor |= COARSE_PAGE_TABLE;
	descriptor |= DOMAIN0;
	return descriptor;
}


static inline uint32_t	section_descriptor(uint32_t physical_address, uint32_t ap, uint32_t cacheable, uint32_t bufferable, uint32_t xn)
{
	uint32_t descriptor = physical_address & 0xFFF00000u;

	descriptor |= SECTION;
	descriptor |= ap;
	descriptor |= DOMAIN0;
	if (cacheable)
		descriptor |= CACHEABLE;

	if (bufferable)
		descriptor |= BUFFERABLE;

	if (xn)
		descriptor |= XN;

	return descriptor;
}

static inline uint32_t	small_page_descriptor(uint32_t physical_address, uint32_t ap, uint32_t cacheable, uint32_t bufferable, uint32_t xn)
{
	uint32_t descriptor = physical_address & 0xFFFFF000u;
	descriptor |= SMALL_PAGE;
	descriptor |= ap;

	if (cacheable)
		descriptor |= (1u << 3);

	if (bufferable)
		descriptor |= (1u << 2);

	if (xn)
		descriptor |= L2_XN;
	return descriptor;
}

static uint32_t	*alloc_aligned_table(size_t entries, size_t alignment)
{
	size_t	 total;
	uintptr_t  raw;
	uintptr_t  aligned;
	void	  **header;

	total = sizeof(void *) + alignment + entries * sizeof(uint32_t);
	raw   = (uintptr_t)calloc(total, 1);
	if (!raw)
		return 0;

	aligned = (raw + sizeof(void *) + alignment - 1) & ~(uintptr_t)(alignment - 1);
	if (aligned + entries * sizeof(uint32_t) > raw + total)
		return 0;

	header  = (void **)(aligned - sizeof(void *));
	*header = (void *)raw;

	return (uint32_t *)aligned;
}

void	free_aligned_table(uint32_t *table)
{
	void **header;
	if (!table)
		return;
	header = (void **)((uintptr_t)table - sizeof(void *));
	kfree(*header);
}

static uint32_t	*alloc_l2_table(void)
{
	return alloc_aligned_table(L2_ENTRIES, L2_ALIGNMENT);
}

static uint32_t *alloc_l1_table(void)
{
	return alloc_aligned_table(L1_ENTRIES, L1_ALIGNMENT);
}

static uint32_t	*ensure_l2(uint32_t *l1, uint32_t address)
{
	uint32_t  *table;
	uint32_t  index = L1_INDEX(address);

	if ((l1[index] & 3u) == COARSE_PAGE_TABLE)
		return (uint32_t *)(uintptr_t)(l1[index] & 0xFFFFFC00u);
	table = alloc_l2_table();
	if (!table)
		return 0;
	if ((l1[index] & 3u) == SECTION)
	{
		uint32_t section = l1[index] & 0xFFF00000u;
		uint32_t ap = (l1[index] >> 10) & 3u;
		uint32_t page_ap = ap == 3 ? L2_AP_PRIV_RW_USER_RW : L2_AP_PRIV_RW_USER_NONE;
		uint32_t xn = (l1[index] & XN) ? 1 : 0;
		for (unsigned i = 0; i < L2_ENTRIES; ++i)
			table[i] = small_page_descriptor(section + i * MMU_PAGE_SIZE, page_ap, (l1[index] & CACHEABLE) != 0, (l1[index] & BUFFERABLE) != 0, xn);
	}
	else
	{
		for (unsigned i = 0; i < L2_ENTRIES; ++i)
			table[i] = 0;
	}
	l1[index] = coarse_descriptor((uint32_t)(uintptr_t)table);
	return table;
}

static int	map_range(uint32_t *l1, uintptr_t vaddr, uintptr_t paddr, size_t size, uint32_t ap, uint32_t xn)
{
	uintptr_t	vend = vaddr + size;
	uintptr_t	pend = paddr + size;

	if (vend < vaddr || pend < paddr)
		return 1;
	for (uintptr_t va = vaddr & ~((uintptr_t)MMU_PAGE_SIZE - 1), pa = paddr & ~((uintptr_t)MMU_PAGE_SIZE - 1);
		 va < vend;
		 va += MMU_PAGE_SIZE, pa += MMU_PAGE_SIZE)
	{
		uint32_t *l2 = ensure_l2(l1, (uint32_t)va);
		uint32_t index = L2_INDEX((uint32_t)va);
		uint32_t old = l2 ? l2[index] : 0;
		uint32_t old_ap = old & (L2_APX | (3u << L2_AP_SHIFT));
		uint32_t default_ap = L2_AP_PRIV_RW_USER_NONE;
		uint32_t merged_ap = ap;
		uint32_t merged_xn = xn;

		if (!l2)
			return 1;
		if (old & 3u)
		{
			if (ap == default_ap)
			{
				merged_ap = default_ap;
				merged_xn = 1;
			}
			else if (old_ap == L2_AP_PRIV_RW_USER_RW || ap == L2_AP_PRIV_RW_USER_RW)
			{
				merged_ap = L2_AP_PRIV_RW_USER_RW;
				merged_xn = ((old & L2_XN) != 0) && (xn != 0);
			}
			else
			{
				merged_ap = L2_AP_PRIV_RO_USER_RO;
				merged_xn = ((old & L2_XN) != 0) && (xn != 0);
			}
		}
		l2[index] = small_page_descriptor((uint32_t)pa, merged_ap, 1, 1, merged_xn);
	}
	return 0;
}


void	mmu_setup(void)
{
	#if D3M0N_QEMU
	 uint32_t boot_sctlr = mmu_read_sctlr();
	 boot_sctlr &= ~((1u << 0) | (1u << 2) | (1u << 12));
	 asm volatile(
		 "mcr p15, 0, %0, c1, c0, 0\n"
		 "isb\n"
		 :
		 : "r"(boot_sctlr)
		 : "memory"
	 );
	#endif
	// all unmaped
	for (unsigned i = 0; i < L1_ENTRIES; ++i)
		mmu_table[i] = 0;


	/* Keep the kernel and heap identity mapped.  Raspberry Pi starts RAM at
	 * zero, while H616 boards normally expose DRAM at 0x40000000. */
	unsigned ram_section = PLATFORM_DRAM_BASE >> 20;
	unsigned ram_sections = PLATFORM_DRAM_SIZE >> 20;
	for (unsigned i = 0; i < ram_sections; ++i)
	{
		uint32_t address = (ram_section + i) << 20;
		mmu_table[ram_section + i] = section_descriptor(
			address,
			AP_PRIV_RW_USER_NONE,
			1,	  // cacheable
			1,	  // bufferable
			0	  // executable
		);
	}


	/* Keep SoC MMIO uncached. H616 uses several blocks below 0x06000000;
	 * the QEMU compatibility board places them at 0x3F000000. */
	unsigned peripheral_section = PLATFORM_PERIPHERAL_BASE >> 20;
	/* QEMU's Raspberry Pi 2 model exposes the peripheral bus from
	 * 0x3f000000 through 0x3fffffff.  Keep the whole window mapped so that
	 * UART, timer, GPIO, USB, and framebuffer accesses all remain valid. */
	unsigned peripheral_sections = D3M0N_QEMU ? 16 : 6;
	for (unsigned i = peripheral_section; i < peripheral_section + peripheral_sections; ++i)
	{
		uint32_t address = i << 20;
		mmu_table[i] = section_descriptor(
			address,
			AP_PRIV_RW_USER_NONE,
			0,	  // not cacheable
			0,	  // not bufferable
			1	  // no execute
		);
	}
	mmu_write_dacr(1);

	// Use the short-descriptor format expected by the tables below.
	mmu_write_ttbcr(0);

	// set table ptr
	mmu_write_ttbr0((uint32_t)mmu_table);


	mmu_invalidate_tlb(); // cleanup
	mmu_barrier();

	#if D3M0N_QEMU
	uint32_t sctlr = mmu_read_sctlr();
	sctlr |= (1u << 0); // MMU enabled
	sctlr |= (1u << 23); // extended short-descriptor page-table format
	sctlr &= ~((1u << 2) | (1u << 12)); // keep QEMU caches disabled
	asm volatile(
		"mcr p15, 0, %0, c1, c0, 0\n"
		"isb\n"
		:
		: "r"(sctlr)
		: "memory"
	);
	#else
	// enable MMU + data + instruction caches with proper Arm11 warm-up
	mmu_cache_enable();
	#endif
}

void	mmu_switch_table(uint32_t *table)
{
	if (!table)
		return;
	mmu_barrier();
	mmu_invalidate_tlb();
	mmu_barrier();
	mmu_write_ttbr0((uint32_t)(uintptr_t)table);
	mmu_barrier();
	mmu_invalidate_tlb();
	mmu_barrier();
}

int	mmu_map_user_range(t_address_space *space, void *address, size_t size, int writable, int executable)
{
	uint32_t ap = writable ? L2_AP_PRIV_RW_USER_RW : L2_AP_PRIV_RO_USER_RO;
	uintptr_t addr = (uintptr_t)address;

	if (!space || !space->l1 || !address || !size || ((uintptr_t)address & (MMU_PAGE_SIZE - 1)) || (size & (MMU_PAGE_SIZE - 1)))
		return 1;
	return map_range(space->l1, addr, addr, size, ap, executable ? 0 : 1);
}

int	mmu_map_kernel_range(t_address_space *space, void *address, size_t size)
{
	uintptr_t addr = (uintptr_t)address;

	if (!space || !space->l1 || !address || !size || ((uintptr_t)address & (MMU_PAGE_SIZE - 1)) || (size & (MMU_PAGE_SIZE - 1)))
		return 1;
	return map_range(space->l1, addr, addr, size, L2_AP_PRIV_RW_USER_NONE, 1);
}

int	mmu_unmap_range(t_address_space *space, void *address, size_t size)
{
	uintptr_t start = (uintptr_t)address & ~((uintptr_t)MMU_PAGE_SIZE - 1);
	uintptr_t end = (uintptr_t)address + size;
	if (!space || !space->l1 || end < (uintptr_t)address)
		return 1;
	for (uintptr_t va = start; va < end; va += MMU_PAGE_SIZE)
	{
		uint32_t descriptor = space->l1[L1_INDEX((uint32_t)va)];
		if ((descriptor & 3u) == COARSE_PAGE_TABLE)
		{
			uint32_t *l2 = (uint32_t *)(uintptr_t)(descriptor & 0xFFFFFC00u);
			l2[L2_INDEX((uint32_t)va)] = 0;
		}
	}
	mmu_invalidate_tlb();
	mmu_barrier();
	return 0;
}

uint32_t	*mmu_kernel_table(void)
{
	return mmu_table;
}

t_address_space	address_space_create(void *image_ptr, size_t size, uint32_t vaddr_base, t_section_info *sections)
{
	uint32_t	*proc_mmu_table = alloc_l1_table();
	uintptr_t	image = (uintptr_t)image_ptr;
	uint64_t	image_end;
	uint32_t	clear_start;
	uint32_t	clear_end;
	if (!proc_mmu_table)
		return (t_address_space){0};
	for (unsigned i = 0; i < L1_ENTRIES; ++i)
		proc_mmu_table[i] = mmu_table[i];
	image_end = (uint64_t)vaddr_base + size;
	clear_start = vaddr_base & ~(uint32_t)0xFFFFF;
	clear_end = (uint32_t)((image_end + 0xFFFFF) & ~(uint64_t)0xFFFFF);
	for (uint32_t address = clear_start; address < clear_end; address += 0x100000)
		proc_mmu_table[address >> 20] = 0;
	
	// Check if we have any allocated sections
	int has_allocated_sections = 0;
	if (sections != NULL)
	{
		for (t_section_info *s = sections; s->size != 0; ++s)
		{
			if (s->flags & SHF_ALLOC)
			{
				has_allocated_sections = 1;
				//log("MMU: found allocated section: %s at offset 0x%x size 0x%x flags 0x%x\n", 0, s->name ? s->name : "(null)", s->start_offset, s->size, s->flags);
				break;
			}
		}
	}
	
	if (has_allocated_sections)
	{
		for (t_section_info *s = sections; s->size != 0; ++s)
		{
			if (!(s->flags & SHF_ALLOC))
				continue;
			uint32_t ap = (s->flags & SHF_WRITE) ? L2_AP_PRIV_RW_USER_RW : L2_AP_PRIV_RO_USER_RO;
			uint32_t xn = (s->flags & SHF_EXECINSTR) ? 0 : 1;
			//log("MMU: mapping section %s vaddr=0x%x paddr=0x%x size=0x%x ap=%d xn=%d\n", 0,
			//	s->name ? s->name : "(null)", vaddr_base + s->start_offset, (uint32_t)(image + s->start_offset), 
			//	s->size, ap, xn);
			if (map_range(proc_mmu_table, (uintptr_t)(vaddr_base + s->start_offset), image + s->start_offset, s->size, ap, xn))
			{
				t_address_space failed = {.l1 = proc_mmu_table};
				address_space_destroy(&failed);
				return (t_address_space){0};
			}
		}
		if (size > USER_HEAP_RESERVED + 8)
		{
			size_t image_span = size - USER_HEAP_RESERVED - 8;
			if (map_range(proc_mmu_table, (uintptr_t)(vaddr_base + image_span), image + image_span, size - image_span, L2_AP_PRIV_RW_USER_RW, 1))
			{
				t_address_space failed = {.l1 = proc_mmu_table};
				address_space_destroy(&failed);
				return (t_address_space){0};
			}
		}
	}
	else
	{
		// no allocated sections or no section info available, map the entire image with RW permissions
		//log("MMU: mapping entire image vaddr=0x%x paddr=0x%x size=0x%x\n", 0, vaddr_base, (uint32_t)image, size);
		if (map_range(proc_mmu_table, (uintptr_t)vaddr_base, image, size, L2_AP_PRIV_RW_USER_RW, 1))
		{
			t_address_space failed = {.l1 = proc_mmu_table};
			address_space_destroy(&failed);
			return (t_address_space){0};
		}
	}

	return (t_address_space){.l1 = proc_mmu_table};
}

void address_space_destroy(t_address_space *space)
{
	uint32_t *kernel_table = mmu_kernel_table();
	if (!space || !space->l1)
		return;
	for (unsigned i = 0; i < L1_ENTRIES; ++i)
	{
		uint32_t descriptor = space->l1[i];
		if (descriptor != kernel_table[i] && (descriptor & 3u) == COARSE_PAGE_TABLE)
			free_aligned_table((uint32_t *)(uintptr_t)(descriptor & 0xFFFFFC00u));
	}
	free_aligned_table(space->l1);
	space->l1 = 0;
}
