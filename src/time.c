#include "time.h"
#include "types.h"
#include "platform.h"

#define TIMER_BASE      PLATFORM_TIMER_BASE
#define TIMER_CLO       (*(volatile uint32_t*)(TIMER_BASE + 0x04))

#if !D3M0N_QEMU
# define H616_TIMER1_CTRL (*(volatile uint32_t *)(H616_TIMER_BASE + 0x20))
# define H616_TIMER1_INTV (*(volatile uint32_t *)(H616_TIMER_BASE + 0x24))
# define H616_TIMER1_CUR  (*(volatile uint32_t *)(H616_TIMER_BASE + 0x28))
# define H616_TIMER_CLOCK_HZ 24000000ULL
static uint32_t h616_timer_start;
static bool h616_timer_ready;

static void h616_time_init(void)
{
	if (h616_timer_ready)
		return;
	/* Timer 1 is reserved as a free-running time source; timer 0 is used by
	 * the scheduler and generates the H616 timer interrupt. */
	H616_TIMER1_CTRL = 0;
	H616_TIMER1_INTV = 0xFFFFFFFFu;
	H616_TIMER1_CTRL = 0x03; /* reload and enable */
	h616_timer_start = H616_TIMER1_CUR;
	h616_timer_ready = true;
}
#endif

static  uint64_t        current_time_delta = 0;

static inline uint32_t read_timer(void)
{
#if !D3M0N_QEMU
	h616_time_init();
#endif
    return TIMER_CLO;
}

void    set_time(uint64_t time)
{
    current_time_delta = time;
}

uint64_t    time_from_boot(void)
{
    return time_us();
}

uint64_t time_us(void)
{
#if !D3M0N_QEMU
	h616_time_init();
	uint32_t elapsed_ticks = h616_timer_start - H616_TIMER1_CUR;
	return current_time_delta + ((uint64_t)elapsed_ticks * 1000000ULL) / H616_TIMER_CLOCK_HZ;
#else
    return current_time_delta + (uint64_t)read_timer();
#endif
}

uint64_t    time_s(void)
{
    return time_us() / (1000 * 1000);
}

void sleep(uint64_t seconds)
{
    uint64_t start = time_us();
    uint64_t target = seconds * 1000000ULL;

    while ((time_us() - start) < target)
        asm volatile("nop");
}

void usleep(uint64_t microseconds)
{
    uint64_t start = time_us();

    while ((time_us() - start) < microseconds)
        asm volatile("nop");
}
