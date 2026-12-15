#include "proc/watchdog.h"
#include "platform.h"

#if D3M0N_QEMU && !D3M0N_QEMU_VIRTIO_GPU
#define PM_BASE			0x20100000
#define PM_WDOG			(*(volatile uint32_t*)(PM_BASE + 0x24))
#define PM_RSTC			(*(volatile uint32_t*)(PM_BASE + 0x1c))
#define PM_PASSWORD		0x5A000000
#else
#define H616_WDT_CTRL (*(volatile uint32_t *)(H616_WDT_BASE + 0x10))
#define H616_WDT_RELOAD ((1u << 0) | (0x0A57u << 1))
#endif

void	watchdog_feed(void)
{
#if D3M0N_QEMU_VIRTIO_GPU
	return;
#elif D3M0N_QEMU
	PM_WDOG = PM_PASSWORD | 0xFFFFF; // reset timer to max
	PM_RSTC = PM_PASSWORD | (PM_RSTC & 0x30); // keep reset type, clear trigger
#else
	H616_WDT_CTRL = H616_WDT_RELOAD;
#endif
}
