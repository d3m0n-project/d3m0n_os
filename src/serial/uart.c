#include "protocol/uart.h"
#include "types.h"
#include "math.h"
#include "d3m0n.h"
#include "time.h"
#include "proc/proc.h"
#include "filesystem/filesystem.h"
#include "random.h"
#include "platform.h"
#include "peripheral/gpio.h"

#define UART0_BASE			PLATFORM_UART0_BASE

#if D3M0N_QEMU
# define UART0_DR			(*(volatile unsigned int*)(UART0_BASE + 0x00))
# define UART0_FR			(*(volatile unsigned int*)(UART0_BASE + 0x18))
# define UART0_RX_EMPTY()		(UART0_FR & (1u << 4))
# define UART0_TX_FULL()		(UART0_FR & (1u << 5))
#else
/* H616 UARTs are 16550-compatible. */
# define UART0_DR			(*(volatile unsigned int*)(UART0_BASE + 0x00))
# define UART0_IER			(*(volatile unsigned int*)(UART0_BASE + 0x04))
# define UART0_FCR			(*(volatile unsigned int*)(UART0_BASE + 0x08))
# define UART0_LCR			(*(volatile unsigned int*)(UART0_BASE + 0x0C))
# define UART0_MCR			(*(volatile unsigned int*)(UART0_BASE + 0x10))
# define UART0_DLL			(*(volatile unsigned int*)(UART0_BASE + 0x00))
# define UART0_DLH			(*(volatile unsigned int*)(UART0_BASE + 0x04))
# define UART0_FR			(*(volatile unsigned int*)(UART0_BASE + 0x14))
# define UART0_RX_EMPTY()		(!(UART0_FR & (1u << 0)))
# define UART0_TX_FULL()		(!(UART0_FR & (1u << 5)))
#endif

#if !D3M0N_QEMU
static bool uart_initialized;

static void uart_init(void)
{
	if (uart_initialized)
		return;
	gpio_set_alt(H616_UART0_TX_PIN, 2);
	gpio_set_alt(H616_UART0_RX_PIN, 2);
	/* 24 MHz H616 UART clock, 115200 baud (divisor 13). */
	UART0_IER = 0;
	UART0_LCR = 0x80;
	UART0_DLL = 13;
	UART0_DLH = 0;
	UART0_LCR = 0x03;
	UART0_FCR = 0x07;
	UART0_MCR = 0x03;
	uart_initialized = true;
}
#endif


void	uart_putc(char c)
{
	#if !D3M0N_QEMU
	uart_init();
	#endif
	if (c == '\n')
		uart_putc('\r');

	while (UART0_TX_FULL()) // TX not ready
		continue;

	UART0_DR = c;
}

int	uart_getc(void)
{
	while (UART0_RX_EMPTY())
		continue;
	return (int)(UART0_DR & 0xFFu);
}

int	uart_getc_nb(void)
{
	if (UART0_RX_EMPTY())
		return -1;
	return (int)(UART0_DR & 0xFFu);
}

void	uart_clear(void)
{
	uart_print("\033[H\033[2J\033[3J");
}

void	uart_print_n(const char* str, size_t n)
{
	rng_add_entropy(time_us() / 3);

	size_t  i = 0;
	while(i < n)
	{
		uart_putc(str[i]);
		i++;
	}
}

void	uart_print(const char* str)
{
	rng_add_entropy(time_us() / 3);

	size_t  i = 0;
	while(str[i])
	{
		uart_putc(str[i]);
		i++;
	}
}

void	uart_putnbr_i(int nb)
{
	if (nb == 0)
	{
		uart_print("0");
		return;
	}
	if (nb < 0)
		uart_print("-");
	uart_putnbr_llu((unsigned long long)ABS(nb));
}

void	uart_putnbr_u(unsigned int nb)
{
	if (nb == 0)
	{
		uart_print("0");
		return;
	}
	uart_putnbr_llu((unsigned long long)nb);
}


void	uart_putnbr_llu(unsigned long long nb)
{
	if (nb == 0)
		uart_putc('0');
	else if (nb > 0)
	{
		if (nb / 10 > 0)
			uart_putnbr_llu(nb / 10);
		uart_putc('0' + (nb % 10));
	}
}

void	uart_putnbr_llu_hex(unsigned long long nb)
{
	char	set[17] = "0123456789ABCDEF";
	if (nb == 0)
	{
		uart_putc('0');
	}
	else if (nb > 0)
	{
		if (nb / 16 > 0)
			uart_putnbr_llu_hex(nb / 16);
		uart_putc(set[nb % 16]);
	}
}
