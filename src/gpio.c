#include "peripheral/gpio.h"
#include "types.h"
#include "peripheral/peripheral.h"

#define GPFSEL0 ((volatile uint32_t*)(GPIO_BASE + 0x00))
#define GPFSEL1 ((volatile uint32_t*)(GPIO_BASE + 0x04))
#define GPFSEL2 ((volatile uint32_t*)(GPIO_BASE + 0x08))

#define GPSET0  ((volatile uint32_t*)(GPIO_BASE + 0x1C))
#define GPSET1  ((volatile uint32_t*)(GPIO_BASE + 0x20))

#define GPCLR0  ((volatile uint32_t*)(GPIO_BASE + 0x28))
#define GPCLR1  ((volatile uint32_t*)(GPIO_BASE + 0x2C))

#define GPLEV0  ((volatile uint32_t*)(GPIO_BASE + 0x34))
#define GPLEV1  ((volatile uint32_t*)(GPIO_BASE + 0x38))


void	gpio_pinMode(int pin, int mode)
{
	#if !D3M0N_QEMU
	if (pin < 0 || pin >= 288)
		return;
	volatile uint32_t *reg = (volatile uint32_t *)(GPIO_BASE + (pin / 32) * 0x30 + ((pin % 32) / 8) * 4);
	int shift = (pin % 8) * 4;
	uint32_t val = *reg;
	val = (val & ~(0xFu << shift)) | ((mode == GPIO_OUT ? 1u : 0u) << shift);
	*reg = val;
	return;
	#else
	volatile uint32_t *reg = (volatile uint32_t *)(GPIO_BASE + (pin / 10) * 4);
	int shift = (pin % 10) * 3;

	uint32_t val = *reg;
	val &= ~(7 << shift);   // clear function bits
	val |= (mode << shift); // set mode
	*reg = val;
	#endif
}


void	gpio_digitalWrite(int pin, int value)
{
	#if !D3M0N_QEMU
	if (pin < 0 || pin >= 288)
		return;
	volatile uint32_t *data = (volatile uint32_t *)(GPIO_BASE + (pin / 32) * 0x30 + 0x10);
	uint32_t mask = 1u << (pin % 32);
	if (value)
		*data |= mask;
	else
		*data &= ~mask;
	return;
	#else
	if (value)
	{
		if (pin < 32)
			*GPSET0 = (1 << pin);
		else
			*GPSET1 = (1 << (pin - 32));
	}
	else
	{
		if (pin < 32)
			*GPCLR0 = (1 << pin);
		else
			*GPCLR1 = (1 << (pin - 32));
	}
	#endif
}

int		gpio_digitalRead(int pin)
{
	#if !D3M0N_QEMU
	if (pin < 0 || pin >= 288)
		return 0;
	volatile uint32_t *data = (volatile uint32_t *)(GPIO_BASE + (pin / 32) * 0x30 + 0x10);
	return ((*data) >> (pin % 32)) & 1;
	#else
	if (pin < 32)
		return ((*GPLEV0) >> pin) & 1;
	else
		return ((*GPLEV1) >> (pin - 32)) & 1;
	#endif
}

void	gpio_set_alt(int pin, int alt)
{
	#if !D3M0N_QEMU
	if (pin < 0 || pin >= 288)
		return;
	volatile uint32_t* reg = (volatile uint32_t*)(GPIO_BASE + (pin / 32) * 0x30 + ((pin % 32) / 8) * 4);
	uint32_t shift = (pin % 8) * 4;
	uint32_t value = *reg;
	value = (value & ~(0xFu << shift)) | ((uint32_t)alt << shift);
	*reg = value;
	return;
	#else
	volatile uint32_t* fsel = (volatile uint32_t*)(GPIO_BASE + (pin / 10) * 4);

	uint32_t shift = (pin % 10) * 3;

	uint32_t value = *fsel;

	value &= ~(7 << shift);
	value |= (alt << shift);

	*fsel = value;
	#endif
}
