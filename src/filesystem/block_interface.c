#include "filesystem/filesystem.h"
#include "peripheral/peripheral.h"
#include "time.h"
#if D3M0N_QEMU_VIRTIO_GPU
#include "peripheral/virtio_block.h"
#endif

#define EMMC_BASE		PLATFORM_EMMC_BASE

#if D3M0N_QEMU_VIRTIO_GPU

int sd_init(void)
{
	return virtio_block_init();
}

int block_read_multi(uint32_t lba, uint32_t count, uint8_t *buffer)
{
	return virtio_block_read(lba, count, buffer);
}

int block_write_multi(uint32_t lba, uint32_t count, const uint8_t *buffer)
{
	return virtio_block_write(lba, count, buffer);
}

#elif D3M0N_QEMU

#define CMD0			0
#define CMD2			2
#define CMD3			3
#define CMD7			7
#define CMD8			8
#define CMD12			12
#define CMD16			16
#define CMD17			17
#define CMD18			18
#define CMD23			23
#define CMD24			24
#define CMD25			25
#define CMD55			55
#define ACMD41			41
#define ACMD23			23

#define INT_CMD_DONE	(1 << 0)
#define INT_DATA_DONE	(1 << 1)
#define INT_WRITE_RDY	(1 << 4)
#define INT_READ_RDY	(1 << 5)
#define INT_ERROR_MASK	0xFFFF0000

#define SR_CMD_INHIBIT	(1 << 0)
#define SR_DAT_INHIBIT	(1 << 1)
#define SR_READ_AVAIL	(1 << 11)
#define SR_WRITE_AVAIL	(1 << 10)

#define C1_CLK_INTLEN	(1 << 0)
#define C1_CLK_STABLE	(1 << 1)
#define C1_CLK_EN		(1 << 2)

#define C1_SRST_HC		(1 << 24)
#define C1_SRST_CMD		(1 << 25)
#define C1_SRST_DATA	(1 << 26)

#define CMD_INDEX(a)	((a) << 24)

#define CMD_RSPNS_NONE	(0 << 16)
#define CMD_RSPNS_136	(1 << 16)
#define CMD_RSPNS_48	(2 << 16)
#define CMD_RSPNS_48B	(3 << 16)

#define CMD_CRCCHK_EN	(1 << 19)
#define CMD_IXCHK_EN	(1 << 20)
#define CMD_ISDATA		(1 << 21)

#define TM_DMA_EN		(1 << 0)
#define TM_BLKCNT_EN	(1 << 1)
#define TM_AUTO_CMD12	(1 << 2)
#define TM_DAT_DIR_READ	(1 << 4)
#define TM_MULTI_BLOCK	(1 << 5)

#define EMMC_TIMEOUT	10000000U


typedef struct
{
	volatile uint32_t	ARG2;
	volatile uint32_t	BLKSIZECNT;
	volatile uint32_t	ARG1;
	volatile uint32_t	CMDTM;
	volatile uint32_t	RESP0;
	volatile uint32_t	RESP1;
	volatile uint32_t	RESP2;
	volatile uint32_t	RESP3;
	volatile uint32_t	DATA;
	volatile uint32_t	STATUS;
	volatile uint32_t	CONTROL0;
	volatile uint32_t	CONTROL1;
	volatile uint32_t	INTERRUPT;
	volatile uint32_t	IRPT_MASK;
	volatile uint32_t	IRPT_EN;
	volatile uint32_t	CONTROL2;
}	emmc_regs_t;


typedef enum
{
	RESP_NONE,
	RESP_48,
	RESP_136,
	RESP_48_BUSY
}	response_type_t;


static volatile emmc_regs_t	*emmc = (volatile emmc_regs_t *)EMMC_BASE;

static uint32_t	rca;
static uint32_t	is_sdhc;


static int	send_cmd(uint32_t cmd, uint32_t arg, response_type_t resp);


static inline void	mmio_barrier(void)
{
	for (volatile int i = 0; i < 1; i++)
		;
}



static void	short_delay(void)
{
	for (volatile int i = 0; i < 10000; i++)
		continue;
}


static int	wait_interrupt(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		uint32_t status = emmc->INTERRUPT;

		if (status & INT_ERROR_MASK)
		{
			log("IRQ ERROR=%x STATUS=%x\n", LOG_ERROR | LOG_INDENT, status, emmc->STATUS);
			emmc->INTERRUPT = status;
			return -1;
		}

		if (status & mask)
		{
			emmc->INTERRUPT = mask;
			return 0;
		}
	}

	return -1;
}

static int wait_interrupt_only(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		uint32_t irq = emmc->INTERRUPT;

		if (irq & INT_ERROR_MASK)
		{
			emmc->INTERRUPT = irq;
			return -1;
		}

		if (irq & mask)
		{
			emmc->INTERRUPT = mask;
			return 0;
		}
	}

	return -1;
}


static int	wait_status_clear(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		if (!(emmc->STATUS & mask))
			return 0;
	}

	return -1;
}


static int	wait_status_set(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		if (emmc->STATUS & mask)
			return 0;
	}

	return -1;
}


static int	wait_control1_clear(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		if (!(emmc->CONTROL1 & mask))
			return 0;
	}

	return -1;
}


static int	wait_control1_set(uint32_t mask, uint32_t timeout)
{
	while (timeout--)
	{
		if (emmc->CONTROL1 & mask)
			return 0;
	}

	return -1;
}


static int	sd_reset_cmd(void)
{
	emmc->CONTROL1 |= C1_SRST_CMD;
	return wait_control1_clear(C1_SRST_CMD, EMMC_TIMEOUT);
}


static int	sd_reset_data(void)
{
	emmc->CONTROL1 |= C1_SRST_DATA;
	return wait_control1_clear(C1_SRST_DATA, EMMC_TIMEOUT);
}


static int	wait_cmd_inhibit(void)
{
	return wait_status_clear(SR_CMD_INHIBIT, EMMC_TIMEOUT);
}


static int	wait_dat_inhibit(void)
{
	return wait_status_clear(SR_DAT_INHIBIT, EMMC_TIMEOUT);
}


static int	sd_set_clock(uint32_t divider)
{
	uint32_t	c1;
	uint32_t	freq_select;
	uint32_t	upper_bits;


	emmc->CONTROL1 &= ~C1_CLK_EN;

	short_delay();

	freq_select = divider & 0xFF;
	upper_bits = (divider >> 8) & 0x3;
	c1 = emmc->CONTROL1;
	c1 &= ~(0xFFF << 0);
	c1 |= freq_select << 8;
	c1 |= upper_bits << 6;
	c1 |= C1_CLK_INTLEN;

	emmc->CONTROL1 = c1;
	mmio_barrier();
	if (wait_control1_set(C1_CLK_STABLE, EMMC_TIMEOUT) < 0)
		return -1;


	emmc->CONTROL1 |= C1_CLK_EN;
	mmio_barrier();
	short_delay();
	return 0;
}


static int	send_cmd(uint32_t cmd, uint32_t arg, response_type_t resp)
{
	uint32_t cmdtm = 0;


	if (wait_cmd_inhibit() < 0)
		return -1;

	if (cmd == CMD17 || cmd == CMD18 || cmd == CMD24 || cmd == CMD25)
	{
		if (wait_dat_inhibit() < 0)
			return -1;
	}
	emmc->INTERRUPT = 0xFFFFFFFF;
	emmc->ARG1 = arg;
	cmdtm |= CMD_INDEX(cmd);
	switch (resp)
	{
		case RESP_NONE:
			cmdtm |= CMD_RSPNS_NONE;
			break;

		case RESP_48:
			cmdtm |= CMD_RSPNS_48;
			break;

		case RESP_136:
			cmdtm |= CMD_RSPNS_136;
			break;

		case RESP_48_BUSY:
			cmdtm |= CMD_RSPNS_48B;
			break;
	}


	if (cmd != CMD0 && cmd != ACMD41)
		cmdtm |= CMD_CRCCHK_EN;

	if (cmd != CMD0 && cmd != CMD2 && cmd != ACMD41 && cmd != CMD12)
		cmdtm |= CMD_IXCHK_EN;

	if (cmd == CMD17 || cmd == CMD18 || cmd == CMD24 || cmd == CMD25)
	{
		cmdtm |= CMD_ISDATA;
		cmdtm |= TM_BLKCNT_EN;

		if (cmd == CMD18 || cmd == CMD25)
			cmdtm |= TM_MULTI_BLOCK;
	}


	if (cmd == CMD17 || cmd == CMD18)
		cmdtm |= TM_DAT_DIR_READ;


	mmio_barrier();
	emmc->CMDTM = cmdtm;
	if (wait_interrupt(INT_CMD_DONE, EMMC_TIMEOUT) < 0)
	{
		sd_reset_cmd();
		return -1;
	}


	return 0;
}


int	sd_init()
{
	uint32_t	timeout;
	uint32_t	app_rca = 0;

	rca = 0;
	is_sdhc = 0;
	// reset controller
	emmc->CONTROL1 |= C1_SRST_HC;

	if (wait_control1_clear(C1_SRST_HC, EMMC_TIMEOUT) < 0)
		return -1;


	short_delay();

	emmc->CONTROL0 = 0;

	// data timeout
	emmc->CONTROL1 |= (0xE << 16);

	// identification clock
	if (sd_set_clock(148) < 0)
		return -1;


	emmc->IRPT_EN = 0xFFFFFFFF;
	emmc->IRPT_MASK = 0xFFFFFFFF;
	emmc->INTERRUPT = 0xFFFFFFFF;


	// GO_IDLE_STATE
	if (send_cmd(CMD0, 0, RESP_NONE) < 0)
		return -1;


	short_delay();

	// SD 2.0 check
	if (send_cmd(CMD8, 0x1AA, RESP_48) < 0)
		return -1;

	if ((emmc->RESP0 & 0xFFF) != 0x1AA)
		return -1;

	timeout = 1000;
	while (timeout--)
	{
		if (send_cmd(CMD55, app_rca, RESP_48) < 0)
			continue;


		// ACMD41
		if (send_cmd(ACMD41, 0x40300000, RESP_48) < 0)
			continue;

		if (emmc->RESP0 & (1 << 31))
		{
			if (emmc->RESP0 & (1 << 30))
				is_sdhc = 1;

			break;
		}
		for (volatile int i = 0; i < 100000; i++)
			continue;
	}
	if (timeout == 0)
		return -1;

	// CID
	if (send_cmd(CMD2, 0, RESP_136) < 0)
		return -1;


	// get RCA
	if (send_cmd(CMD3, 0, RESP_48) < 0)
		return -1;

	rca = emmc->RESP0 >> 16;

	// select card
	if (send_cmd(CMD7, rca << 16, RESP_48_BUSY) < 0)
		return -1;

	// wait card ready
	if (wait_dat_inhibit() < 0)
		return -1;

	for (volatile int i = 0; i < 500000; i++)
		continue;

	// standard capacity card
	if (!is_sdhc)
	{
		if (send_cmd(CMD16, SECTOR_SIZE, RESP_48) < 0)
			return -1;
	}

	// safe speed: ~25MHz
	if (sd_set_clock(4) < 0) // TODO: try to improve sd clock speed
		return -1;

	return 0;
}

static void copy_from_fifo(uint8_t *buffer)
{
	volatile uint32_t *dst32 = (volatile uint32_t *)buffer;

	for (int i = 0; i < 128; i++)
		dst32[i] = emmc->DATA;
}


static void	copy_to_fifo(const uint8_t *buffer)
{
	const uint32_t *src32 = (const uint32_t *)buffer;
	for (int i = 0; i < 128; i++)
		emmc->DATA = src32[i];
}


int block_read_multi(uint32_t lba, uint32_t count, uint8_t *buffer)
{
	uint32_t addr;

	if (!buffer || count == 0 || count > 0xFFFF)
		return -1;

	addr = is_sdhc ? lba : lba * SECTOR_SIZE;

	emmc->BLKSIZECNT = (count << 16) | SECTOR_SIZE;

	if (send_cmd(CMD18, addr, RESP_48) < 0)
		return -1;

	for (uint32_t block = 0; block < count; block++)
	{
		if (wait_interrupt_only(INT_READ_RDY, EMMC_TIMEOUT) < 0)
		{
			sd_reset_data();
			sd_reset_cmd();
			return -1;
		}

		copy_from_fifo(buffer);
		buffer += SECTOR_SIZE;
	}

	if (wait_interrupt_only(INT_DATA_DONE, EMMC_TIMEOUT) < 0)
	{
		sd_reset_data();
		sd_reset_cmd();
		return -1;
	}

	if (send_cmd(CMD12, 0, RESP_48) < 0)
		return -1;

	return 0;
}


int	block_write_multi(uint32_t lba, uint32_t count, const uint8_t *buffer)
{
	uint32_t	addr;


	if (!buffer || count == 0)
		return -1;

	addr = is_sdhc?lba:lba * SECTOR_SIZE;
	emmc->BLKSIZECNT = (count << 16) | SECTOR_SIZE;
	if (send_cmd(CMD25, addr, RESP_48) < 0)
		return -1;

	for (uint32_t block = 0; block < count; block++)
	{
		if (wait_status_set(SR_WRITE_AVAIL, EMMC_TIMEOUT) < 0)
		{
			sd_reset_data();
			return -1;
		}
		copy_to_fifo(buffer);
		buffer += SECTOR_SIZE;
	}


	if (wait_interrupt(INT_DATA_DONE, EMMC_TIMEOUT) < 0)
	{
		sd_reset_data();
		return -1;
	}

	if (send_cmd(CMD12, 0, RESP_48) < 0)
		return -1;


	return 0;
}

#else

/*
 * The H616 controller is an Allwinner SDXC block, rather than the
 * Broadcom EMMC block exposed by the QEMU Raspberry Pi machine.  Keep this
 * driver polling-only for now: the filesystem performs small synchronous
 * transfers and does not need DMA to boot reliably.
 */
#define CMD0			0
#define CMD2			2
#define CMD3			3
#define CMD7			7
#define CMD8			8
#define CMD12			12
#define CMD16			16
#define CMD18			18
#define CMD25			25
#define CMD55			55
#define ACMD41			41

#define SD_GCTRL	(*(volatile uint32_t *)(EMMC_BASE + 0x00))
#define SD_CLKCR	(*(volatile uint32_t *)(EMMC_BASE + 0x04))
#define SD_TMOUT	(*(volatile uint32_t *)(EMMC_BASE + 0x08))
#define SD_WIDTH	(*(volatile uint32_t *)(EMMC_BASE + 0x0c))
#define SD_BLKSZ	(*(volatile uint32_t *)(EMMC_BASE + 0x10))
#define SD_BCNTR	(*(volatile uint32_t *)(EMMC_BASE + 0x14))
#define SD_CMDR		(*(volatile uint32_t *)(EMMC_BASE + 0x18))
#define SD_CARG		(*(volatile uint32_t *)(EMMC_BASE + 0x1c))
#define SD_RESP0	(*(volatile uint32_t *)(EMMC_BASE + 0x20))
#define SD_IMASK	(*(volatile uint32_t *)(EMMC_BASE + 0x30))
#define SD_RINTR	(*(volatile uint32_t *)(EMMC_BASE + 0x38))
#define SD_FTRGL	(*(volatile uint32_t *)(EMMC_BASE + 0x40))
#define SD_FIFO		(*(volatile uint32_t *)(EMMC_BASE + 0x200))

#define SD_GCTRL_SOFT_RESET	(1u << 0)
#define SD_GCTRL_FIFO_RESET	(1u << 1)
#define SD_GCTRL_DMA_RESET	(1u << 2)
#define SD_GCTRL_ACCESS_AHB	(1u << 31)

#define SD_CLK_CARD_ON		(1u << 16)
#define SD_CLK_LOW_POWER	(1u << 17)

#define SD_CMD_START		(1u << 31)
#define SD_CMD_UPCLK_ONLY	(1u << 21)
#define SD_CMD_SEQUENCE		(1u << 11)
#define SD_CMD_SEND_INIT	(1u << 15)
#define SD_CMD_AUTO_STOP	(1u << 12)
#define SD_CMD_WRITE		(1u << 10)
#define SD_CMD_DATA_EXPIRE	(1u << 9)
#define SD_CMD_CHK_RESP_CRC	(1u << 8)
#define SD_CMD_LONG_RESP	(1u << 7)
#define SD_CMD_RESP_EXPIRE	(1u << 6)

#define SD_INT_CMD_DONE		(1u << 2)
#define SD_INT_DATA_OVER	(1u << 3)
#define SD_INT_TX_REQ		(1u << 4)
#define SD_INT_RX_REQ		(1u << 5)
#define SD_INT_ERROR		0xBFC2u

#define SD_TIMEOUT		10000000u

static uint32_t h616_rca;
static uint32_t h616_sdhc;

static int h616_wait_interrupt(uint32_t wanted)
{
	uint32_t timeout = SD_TIMEOUT;

	while (timeout--)
	{
		uint32_t status = SD_RINTR;
		if (status & SD_INT_ERROR)
		{
			SD_RINTR = status;
			return -1;
		}
		if (status & wanted)
		{
			SD_RINTR = wanted;
			return 0;
		}
	}
	return -1;
}

static int h616_update_clock(uint32_t divider)
{
	SD_CLKCR = (divider & 0xffu) | SD_CLK_CARD_ON | SD_CLK_LOW_POWER;
	SD_RINTR = 0xffffffffu;
	SD_CMDR = SD_CMD_START | SD_CMD_UPCLK_ONLY;
	return h616_wait_interrupt(SD_INT_CMD_DONE);
}

static int h616_set_clock(uint32_t divider)
{
	SD_CLKCR = 0;
	return h616_update_clock(divider);
}

static int h616_command(uint32_t command, uint32_t argument, uint32_t flags)
{
	SD_RINTR = 0xffffffffu;
	SD_CARG = argument;
	SD_CMDR = SD_CMD_START | (command & 0x3fu) | flags;
	if (h616_wait_interrupt(SD_INT_CMD_DONE) < 0)
		return -1;
	return 0;
}

static int h616_transfer(uint8_t *buffer, uint32_t words, int write)
{
	while (words)
	{
		uint32_t batch = words > 16 ? 16 : words;
		if (h616_wait_interrupt(write ? SD_INT_TX_REQ : SD_INT_RX_REQ) < 0)
			return -1;
		for (uint32_t i = 0; i < batch; ++i)
		{
			if (write)
			{
				const uint32_t *source = (const uint32_t *)buffer;
				SD_FIFO = source[i];
			}
			else
			{
				uint32_t *destination = (uint32_t *)buffer;
				destination[i] = SD_FIFO;
			}
		}
		buffer += batch * sizeof(uint32_t);
		words -= batch;
	}
	return h616_wait_interrupt(SD_INT_DATA_OVER);
}

int sd_init(void)
{
	uint32_t response;
	uint32_t timeout;

	SD_GCTRL = SD_GCTRL_SOFT_RESET | SD_GCTRL_FIFO_RESET | SD_GCTRL_DMA_RESET;
	timeout = SD_TIMEOUT;
	while ((SD_GCTRL & (SD_GCTRL_SOFT_RESET | SD_GCTRL_FIFO_RESET | SD_GCTRL_DMA_RESET)) && timeout--)
		;
	if (!timeout)
		return -1;

	SD_GCTRL = SD_GCTRL_ACCESS_AHB;
	SD_WIDTH = 0;
	SD_TMOUT = 0xffffffffu;
	SD_FTRGL = 0x20070008u;
	SD_BLKSZ = SECTOR_SIZE;
	SD_BCNTR = 0;
	SD_IMASK = 0xffffffffu;
	if (h616_set_clock(30) < 0)
		return -1;

	if (h616_command(CMD0, 0, SD_CMD_SEND_INIT) < 0)
		return -1;

	/* CMD8 is optional on older cards. */
	h616_sdhc = 0;
	if (h616_command(CMD8, 0x1aau, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) == 0)
		h616_sdhc = 1;

	for (timeout = 1000; timeout; --timeout)
	{
		if (h616_command(CMD55, 0, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) < 0)
			return -1;
		if (h616_command(ACMD41, h616_sdhc ? 0x40ff8000u : 0x00ff8000u,
			SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) < 0)
			return -1;
		response = SD_RESP0;
		if (response & 0x80000000u)
		{
			h616_sdhc = (response & 0x40000000u) != 0;
			break;
		}
	}
	if (!timeout)
		return -1;

	if (h616_command(CMD2, 0, SD_CMD_RESP_EXPIRE | SD_CMD_LONG_RESP | SD_CMD_CHK_RESP_CRC) < 0 ||
		h616_command(CMD3, 0, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) < 0)
		return -1;
	h616_rca = SD_RESP0 >> 16;
	if (h616_command(CMD7, h616_rca << 16, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) < 0)
		return -1;
	if (!h616_sdhc && h616_command(CMD16, SECTOR_SIZE, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC) < 0)
		return -1;
	return h616_set_clock(2);
}

int block_read_multi(uint32_t lba, uint32_t count, uint8_t *buffer)
{
	uint32_t argument;
	if (!buffer || !count || count > 0xffffu)
		return -1;
	argument = h616_sdhc ? lba : lba * SECTOR_SIZE;
	SD_BLKSZ = SECTOR_SIZE;
	SD_BCNTR = count * SECTOR_SIZE;
	if (h616_command(CMD18, argument, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC |
		SD_CMD_DATA_EXPIRE | SD_CMD_SEQUENCE) < 0)
		return -1;
	if (h616_transfer(buffer, count * (SECTOR_SIZE / sizeof(uint32_t)), 0) < 0)
		return -1;
	return h616_command(CMD12, 0, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC);
}

int block_write_multi(uint32_t lba, uint32_t count, const uint8_t *buffer)
{
	uint32_t argument;
	if (!buffer || !count || count > 0xffffu)
		return -1;
	argument = h616_sdhc ? lba : lba * SECTOR_SIZE;
	SD_BLKSZ = SECTOR_SIZE;
	SD_BCNTR = count * SECTOR_SIZE;
	if (h616_command(CMD25, argument, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC |
		SD_CMD_DATA_EXPIRE | SD_CMD_WRITE | SD_CMD_SEQUENCE) < 0)
		return -1;
	if (h616_transfer((uint8_t *)buffer, count * (SECTOR_SIZE / sizeof(uint32_t)), 1) < 0)
		return -1;
	return h616_command(CMD12, 0, SD_CMD_RESP_EXPIRE | SD_CMD_CHK_RESP_CRC);
}

#endif
