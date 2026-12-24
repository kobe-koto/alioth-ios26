#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_geni_spi.h"

#define GENI_STATUS 0x040u
#define GENI_SER_M_CLK_CFG 0x048u
#define GENI_FW_REVISION_RO 0x068u
#define GENI_CLK_SEL 0x07cu
#define SPI_CPHA 0x224u
#define SPI_CPOL 0x230u
#define SPI_WORD_LEN 0x268u
#define SPI_TX_TRANS_LEN 0x26cu
#define GENI_M_CMD0 0x600u
#define GENI_M_IRQ_STATUS 0x610u
#define GENI_RX_FIFO 0x780u
#define GENI_RX_FIFO_STATUS 0x804u
#define GENI_TX_FIFO 0x700u
#define GENI_TX_FIFO_STATUS 0x800u
#define SE_HW_PARAM_0 0xe24u

#define M_CMD_DONE (1u << 0)
#define SPI_FULL_DUPLEX (3u << 27)

struct fake_geni {
	uint32_t registers[0x1000u / sizeof(uint32_t)];
	uint8_t transmitted[128];
	uint32_t tx_length;
	uint32_t tx_count;
	uint32_t received_words[64];
	uint32_t rx_head;
	uint32_t rx_tail;
	uint32_t partial_word;
	uint32_t partial_bytes;
	uint32_t final_bytes;
	uint32_t delay_total;
	bool command_started;
};

static uint32_t
fake_read32(void *context, uint32_t offset)
{
	struct fake_geni *fake = context;
	if (offset == GENI_STATUS) {
		return 0;
	}
	if (offset == GENI_TX_FIFO_STATUS) {
		return 0;
	}
	if (offset == GENI_RX_FIFO_STATUS) {
		const uint32_t words = fake->rx_tail - fake->rx_head;
		if (words == 0) {
			return 0;
		}
		return 0x80000000u | ((fake->final_bytes & 7u) << 28) | words;
	}
	if (offset == GENI_RX_FIFO) {
		assert(fake->rx_head < fake->rx_tail);
		return fake->received_words[fake->rx_head++];
	}
	if (offset == GENI_M_IRQ_STATUS && fake->command_started &&
	    fake->tx_count == fake->tx_length) {
		return M_CMD_DONE;
	}
	return fake->registers[offset / sizeof(uint32_t)];
}

static void
fake_push_tx_word(struct fake_geni *fake, uint32_t word)
{
	for (uint32_t index = 0; index < 4 && fake->tx_count < fake->tx_length; ++index) {
		const uint8_t byte = (uint8_t)(word >> (index * 8u));
		fake->transmitted[fake->tx_count++] = byte;
		fake->partial_word |= (uint32_t)byte << (fake->partial_bytes * 8u);
		++fake->partial_bytes;
		if (fake->partial_bytes == 4) {
			fake->received_words[fake->rx_tail++] = fake->partial_word;
			fake->partial_word = 0;
			fake->partial_bytes = 0;
		}
	}
	if (fake->tx_count == fake->tx_length && fake->partial_bytes != 0) {
		fake->received_words[fake->rx_tail++] = fake->partial_word;
		fake->final_bytes = fake->partial_bytes;
		fake->partial_word = 0;
		fake->partial_bytes = 0;
	}
}

static void
fake_write32(void *context, uint32_t offset, uint32_t value)
{
	struct fake_geni *fake = context;
	if (offset == SPI_TX_TRANS_LEN) {
		fake->tx_length = value;
	} else if (offset == GENI_M_CMD0) {
		assert(value == SPI_FULL_DUPLEX);
		fake->command_started = true;
	} else if (offset == GENI_TX_FIFO) {
		fake_push_tx_word(fake, value);
	} else {
		fake->registers[offset / sizeof(uint32_t)] = value;
	}
}

static void
fake_delay(void *context, uint32_t usec)
{
	struct fake_geni *fake = context;
	fake->delay_total += usec;
}

static void
prepare_fake(struct fake_geni *fake)
{
	memset(fake, 0, sizeof(*fake));
	fake->registers[GENI_FW_REVISION_RO / sizeof(uint32_t)] = 1u << 8;
	fake->registers[SE_HW_PARAM_0 / sizeof(uint32_t)] = 16u << 16;
}

int
main(void)
{
	struct fake_geni fake;
	struct alioth_geni_spi spi;
	const struct alioth_geni_io io = {
		.context = &fake,
		.read32 = fake_read32,
		.write32 = fake_write32,
		.delay_us = fake_delay
	};
	prepare_fake(&fake);
	assert(alioth_geni_spi_init(&spi, &io, 19200000u, 0));
	assert(spi.actual_hz == 9600000u);
	assert(fake.registers[GENI_SER_M_CLK_CFG / sizeof(uint32_t)] == 0x21u);
	assert(fake.registers[GENI_CLK_SEL / sizeof(uint32_t)] == 0);
	assert(fake.registers[SPI_CPHA / sizeof(uint32_t)] == 0);
	assert(fake.registers[SPI_CPOL / sizeof(uint32_t)] == 0);
	assert(fake.registers[SPI_WORD_LEN / sizeof(uint32_t)] == 4);

	uint8_t tx[71], rx[71];
	for (uint32_t index = 0; index < sizeof(tx); ++index) {
		tx[index] = (uint8_t)(index * 37u + 11u);
	}
	assert(alioth_geni_spi_exchange(&spi, tx, rx, sizeof(tx)) == sizeof(tx));
	assert(memcmp(tx, rx, sizeof(tx)) == 0);
	assert(fake.delay_total == ALIOTH_GENI_SPI_CS_HIGH_US);
	assert(fake.transmitted[sizeof(tx) - 1] == tx[sizeof(tx) - 1]);

	assert(!alioth_geni_spi_init(&spi, &io, 0, 0));
	assert(!spi.initialized);

	prepare_fake(&fake);
	fake.registers[SE_HW_PARAM_0 / sizeof(uint32_t)] = 3u << 16;
	assert(!alioth_geni_spi_init(&spi, &io, 19200000u, 0));
	assert(!spi.initialized);

	puts("alioth GENI SPI test passed");
	return 0;
}
