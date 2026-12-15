#include "proc/interrupts.h"


void timer_init(void)
{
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
	#if !D3M0N_QEMU
	H616_TIMER_IRQ_STA = 1;
	return;
	#endif
	// clear the interrupt
	ST_CS = SYSTEM_TIMER_1_IRQ;

	// schedule next tick
	ST_C1 = ST_CLO + TIMER_TICK_US;
}
