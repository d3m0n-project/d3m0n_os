#ifndef IRQ_H
#define IRQ_H

#include "types.h"
#include "platform.h"

#define ST_BASE					PLATFORM_TIMER_BASE
#define ST_CS					(*(volatile uint32_t *)(ST_BASE + 0x00))
#define ST_CLO					(*(volatile uint32_t *)(ST_BASE + 0x04))
#define ST_CHI					(*(volatile uint32_t *)(ST_BASE + 0x08))
#define ST_C0					(*(volatile uint32_t *)(ST_BASE + 0x0C))
#define ST_C1					(*(volatile uint32_t *)(ST_BASE + 0x10))
#define ST_C2					(*(volatile uint32_t *)(ST_BASE + 0x14))
#define ST_C3					(*(volatile uint32_t *)(ST_BASE + 0x18))

#define IRQ_BASE				PLATFORM_IRQ_BASE
#define IRQ_PENDING_BASIC		(*(volatile uint32_t *)(IRQ_BASE + 0x00))
#define IRQ_PENDING_1			(*(volatile uint32_t *)(IRQ_BASE + 0x04))
#define IRQ_PENDING_2			(*(volatile uint32_t *)(IRQ_BASE + 0x08))

#define IRQ_ENABLE_BASIC		(*(volatile uint32_t *)(IRQ_BASE + 0x18))
#define IRQ_ENABLE_1			(*(volatile uint32_t *)(IRQ_BASE + 0x10))
#define IRQ_ENABLE_2			(*(volatile uint32_t *)(IRQ_BASE + 0x14))

#define IRQ_DISABLE_1			(*(volatile uint32_t *)(IRQ_BASE + 0x1C))
#define IRQ_DISABLE_2			(*(volatile uint32_t *)(IRQ_BASE + 0x20))
#define SYSTEM_TIMER_1_IRQ		(1 << 1)


#define TIMER_TICK_US			1000

#if !D3M0N_QEMU
// H616 timer 0 and GIC-400 register layout
# define H616_TIMER_IRQ_EN		(*(volatile uint32_t *)(ST_BASE + 0x00))
# define H616_TIMER_IRQ_STA		(*(volatile uint32_t *)(ST_BASE + 0x04))
# define H616_TIMER0_CTRL		(*(volatile uint32_t *)(ST_BASE + 0x10))
# define H616_TIMER0_INTV		(*(volatile uint32_t *)(ST_BASE + 0x14))
# define H616_TIMER0_CUR		(*(volatile uint32_t *)(ST_BASE + 0x18))
# define GICD_CTLR				(*(volatile uint32_t *)(H616_GICD_BASE + 0x000))
# define GICD_ISENABLER1		(*(volatile uint32_t *)(H616_GICD_BASE + 0x104))
# define GICD_IPRIORITY12		(*(volatile uint32_t *)(H616_GICD_BASE + 0x430))
# define GICD_ITARGETSR12		(*(volatile uint32_t *)(H616_GICD_BASE + 0x830))
# define GICC_CTLR				(*(volatile uint32_t *)(H616_GICC_BASE + 0x000))
# define GICC_PMR				(*(volatile uint32_t *)(H616_GICC_BASE + 0x004))
# define GICC_IAR				(*(volatile uint32_t *)(H616_GICC_BASE + 0x00C))
# define GICC_EOIR				(*(volatile uint32_t *)(H616_GICC_BASE + 0x010))
# define H616_TIMER_IRQ			48u
#endif


void 		timer_init(void);
void		timer_ack(void);

void		irq_dispatch(void);

extern void	enable_irq(void);
extern void	disable_irq(void);

static inline uint32_t disable_interrupts(void)
{
	uint32_t cpsr, tmp;
	__asm__ volatile(
		"mrs %0, cpsr\n\t"
		"orr %1, %0, #0xC0\n\t"
		"msr cpsr_c, %1"
		: "=r"(cpsr), "=r"(tmp)
		:
		: "memory"
	);
	return cpsr;
}

static inline void	restore_interrupts(uint32_t cpsr)
{
	__asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr));
}

#endif