#include "proc/interrupts.h"


void timer_init(void)
{
	#if D3M0N_QEMU_VIRTIO_GPU
	uint32_t frequency;
	uint32_t interval;
	uint32_t control = 1;
	volatile uint32_t *gicd = (volatile uint32_t *)(uintptr_t)0x08000000u;
	volatile uint32_t *gicc = (volatile uint32_t *)(uintptr_t)0x08010000u;

	__asm__ volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(frequency));
	if (!frequency)
		frequency = 24000000u;
	interval = frequency / 1000u;
	gicd[0x100 / 4] = 1u << 30;
	gicc[0x004 / 4] = 0xFF;
	gicc[0x000 / 4] = 1;
	gicd[0x000 / 4] = 1;
	__asm__ volatile(
		"mcr p15, 0, %0, c14, c2, 0\n"
		"mcr p15, 0, %1, c14, c2, 1\n"
		"isb\n"
		:
		: "r"(interval), "r"(control)
		: "memory"
	);
	return;
	#endif
	#if !D3M0N_QEMU
	H616_TIMER_IRQ_STA = 1;
	H616_TIMER_IRQ_EN = 1;
	H616_TIMER0_INTV = 24000; /* 24 MHz oscillator, one millisecond */
	H616_TIMER0_CTRL = 0x03; /* enable and reload */
	GICD_IPRIORITY12 = 0xA0A0A0A0;
	GICD_ITARGETSR12 = 0x01010101;
	GICD_ISENABLER1 = (1u << (H616_TIMER_IRQ - 32));
	GICD_CTLR = 1;
	GICC_PMR = 0xFF;
	GICC_CTLR = 1;
	return;
	#endif
	// clear old pending
	ST_CS = SYSTEM_TIMER_1_IRQ;


	// program first timer event
	ST_C1 = ST_CLO + TIMER_TICK_US;
	IRQ_ENABLE_1 = SYSTEM_TIMER_1_IRQ;
}



void timer_ack(void)
{
	#if D3M0N_QEMU_VIRTIO_GPU
	uint32_t interval;
	uint32_t frequency;
	__asm__ volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(frequency));
	if (!frequency)
		frequency = 24000000u;
	interval = frequency / 1000u;
	__asm__ volatile("mcr p15, 0, %0, c14, c2, 0\nisb" :: "r"(interval) : "memory");
	return;
	#endif
	#if !D3M0N_QEMU
	H616_TIMER_IRQ_STA = 1;
	return;
	#endif
	// clear the interrupt
	ST_CS = SYSTEM_TIMER_1_IRQ;

	// schedule next tick
	ST_C1 = ST_CLO + TIMER_TICK_US;
}
