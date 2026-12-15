#include "protocol/spi.h"
#include "peripheral/peripheral.h"
#include "peripheral/gpio.h"

#define SPI0_BASE PLATFORM_SPI0_BASE

#if D3M0N_QEMU
# define SPI0_CS (*(volatile uint32_t *)(SPI0_BASE + 0x00))
# define SPI0_FIFO (*(volatile uint32_t *)(SPI0_BASE + 0x04))
# define SPI0_CLK (*(volatile uint32_t *)(SPI0_BASE + 0x08))
# define SPI_CS_RXD (1u << 17)
# define SPI_CS_TXD (1u << 18)
# define SPI_CS_DONE (1u << 16)
# define SPI_CS_TA (1u << 7)
# define SPI_CS_CLEAR_RX (1u << 5)
# define SPI_CS_CLEAR_TX (1u << 4)
# define SPI_CS_CPOL (1u << 3)
# define SPI_CS_CPHA (1u << 2)
# define SPI_CORE_CLOCK 250000000u
#else
/* Allwinner sun6i-compatible SPI0 register layout. */
# define SPI0_GBL_CTL (*(volatile uint32_t *)(SPI0_BASE + 0x04))
# define SPI0_TFR_CTL (*(volatile uint32_t *)(SPI0_BASE + 0x08))
# define SPI0_INT_STA (*(volatile uint32_t *)(SPI0_BASE + 0x14))
# define SPI0_FIFO_CTL (*(volatile uint32_t *)(SPI0_BASE + 0x18))
# define SPI0_CLK_CTL (*(volatile uint32_t *)(SPI0_BASE + 0x24))
# define SPI0_BURST_CNT (*(volatile uint32_t *)(SPI0_BASE + 0x30))
# define SPI0_XMIT_CNT (*(volatile uint32_t *)(SPI0_BASE + 0x34))
# define SPI0_BURST_CTL (*(volatile uint32_t *)(SPI0_BASE + 0x38))
# define SPI0_TXDATA (*(volatile uint8_t *)(SPI0_BASE + 0x200))
# define SPI0_RXDATA (*(volatile uint8_t *)(SPI0_BASE + 0x300))
# define H616_CCU_SPI0_CLK (*(volatile uint32_t *)(H616_CCU_BASE + 0x940))
# define H616_CCU_SPI_BGR (*(volatile uint32_t *)(H616_CCU_BASE + 0x96c))
# define SPI_GBL_BUS_ENABLE (1u << 0)
# define SPI_GBL_MASTER (1u << 1)
# define SPI_GBL_RESET (1u << 31)
# define SPI_TFR_XCH (1u << 31)
# define SPI_TFR_CS_MANUAL (1u << 6)
# define SPI_TFR_CS_LEVEL (1u << 7)
# define SPI_INT_TC (1u << 12)
# define SPI_FIFO_RX_RESET (1u << 15)
# define SPI_FIFO_TX_RESET (1u << 31)
# define SPI_INT_TIMEOUT 10000000u
#endif

static uint8_t spi_active;

#define SPI0_CS1_PIN 7
#define SPI0_CS0_PIN 8
#define SPI0_MISO_PIN 9
#define SPI0_MOSI_PIN 10
#define SPI0_SCLK_PIN 11

void spi_init(uint32_t baudrate)
{
	uint32_t divider;

	if (baudrate == 0)
		baudrate = 1000000;
#if D3M0N_QEMU
	gpio_set_alt(SPI0_CS1_PIN, GPIO_ALT0);
	gpio_set_alt(SPI0_CS0_PIN, GPIO_ALT0);
	gpio_set_alt(SPI0_MISO_PIN, GPIO_ALT0);
	gpio_set_alt(SPI0_MOSI_PIN, GPIO_ALT0);
	gpio_set_alt(SPI0_SCLK_PIN, GPIO_ALT0);
	divider = SPI_CORE_CLOCK / baudrate;
	if (divider < 2)
		divider = 2;
	if (divider > 65534)
		divider = 65534;
	divider &= ~1u;
	SPI0_CS = SPI_CS_CLEAR_RX | SPI_CS_CLEAR_TX;
	SPI0_CS &= ~(SPI_CS_CPOL | SPI_CS_CPHA);
	SPI0_CLK = divider;
#else
	gpio_set_alt(H616_SPI0_SCLK_PIN, H616_SPI0_SCLK_MUX);
	gpio_set_alt(H616_SPI0_MOSI_PIN, H616_SPI0_SCLK_MUX);
	gpio_set_alt(H616_SPI0_CS0_PIN, H616_SPI0_SCLK_MUX);
	gpio_set_alt(H616_SPI0_MISO_PIN, H616_SPI0_SCLK_MUX);
	/* Enable the H616 bus gate/reset and use the 24 MHz oscillator. */
	H616_CCU_SPI0_CLK = (1u << 31);
	H616_CCU_SPI_BGR |= (1u << 0) | (1u << 16);
	/* SPI0 is clocked from the 24 MHz oscillator. */
	divider = 24000000u / baudrate;
	if (divider < 2)
		divider = 2;
	divider = (divider + 1) / 2;
	if (divider > 256)
		divider = 256;
	SPI0_GBL_CTL = SPI_GBL_RESET;
	SPI0_GBL_CTL = SPI_GBL_MASTER | SPI_GBL_BUS_ENABLE;
	SPI0_CLK_CTL = (divider - 1) & 0xFFu;
	SPI0_TFR_CTL = SPI_TFR_CS_MANUAL | SPI_TFR_CS_LEVEL;
#endif
	spi_active = 0;
}

void spi_begin(void)
{
#if D3M0N_QEMU
	SPI0_CS = SPI_CS_CLEAR_RX | SPI_CS_CLEAR_TX;
	SPI0_CS |= SPI_CS_TA;
#else
	SPI0_FIFO_CTL = SPI_FIFO_RX_RESET | SPI_FIFO_TX_RESET;
	/* CS is active low and is held for the complete LCD command/data burst. */
	SPI0_TFR_CTL &= ~SPI_TFR_CS_LEVEL;
#endif
	spi_active = 1;
}

void spi_end(void)
{
#if D3M0N_QEMU
	while (!(SPI0_CS & SPI_CS_DONE))
		;
	while (SPI0_CS & SPI_CS_RXD)
		(void)SPI0_FIFO;
	SPI0_CS &= ~SPI_CS_TA;
#else
	SPI0_TFR_CTL |= SPI_TFR_CS_LEVEL;
	uint32_t timeout = SPI_INT_TIMEOUT;
	while ((SPI0_INT_STA & SPI_INT_TC) && timeout--)
		SPI0_INT_STA = SPI_INT_TC;
#endif
	spi_active = 0;
}

uint8_t spi_transfer(uint8_t data)
{
#if D3M0N_QEMU
	while (!(SPI0_CS & SPI_CS_TXD))
		;
	SPI0_FIFO = data;
	while (!(SPI0_CS & SPI_CS_RXD))
		;
	return (uint8_t)SPI0_FIFO;
#else
	if (!spi_active)
		spi_begin();
	SPI0_BURST_CNT = 1;
	SPI0_XMIT_CNT = 1;
	SPI0_BURST_CTL = 1;
	SPI0_TXDATA = data;
	SPI0_TFR_CTL |= SPI_TFR_XCH;
	uint32_t timeout = SPI_INT_TIMEOUT;
	while (!(SPI0_INT_STA & SPI_INT_TC) && timeout--)
		;
	SPI0_INT_STA = SPI_INT_TC;
	return SPI0_RXDATA;
#endif
}

void spi_write_buffer(const void *buffer, uint32_t len)
{
	const uint8_t *p = buffer;
	spi_begin();
	while (len--)
		spi_transfer(*p++);
	spi_end();
}
