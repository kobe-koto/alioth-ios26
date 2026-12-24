#ifndef ALIOTH_GENI_SPI_H
#define ALIOTH_GENI_SPI_H

#include <stdbool.h>
#include <stdint.h>

#define ALIOTH_GENI_SPI_MAX_HZ 10000000u
#define ALIOTH_GENI_SPI_CS_HIGH_US 150u

struct alioth_geni_io {
	void *context;
	uint32_t (*read32)(void *context, uint32_t offset);
	void (*write32)(void *context, uint32_t offset, uint32_t value);
	void (*delay_us)(void *context, uint32_t usec);
};

struct alioth_geni_spi {
	struct alioth_geni_io io;
	uint32_t source_hz;
	uint32_t actual_hz;
	uint32_t fifo_depth;
	uint32_t clock_select;
	bool initialized;
};

bool alioth_geni_spi_init(struct alioth_geni_spi *spi,
	const struct alioth_geni_io *io, uint32_t source_hz, uint32_t clock_select);
uint32_t alioth_geni_spi_exchange(void *context, const uint8_t *tx, uint8_t *rx,
	uint32_t length);

#endif
