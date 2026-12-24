#include "alioth_geni_spi.h"

#define GENI_FORCE_DEFAULT 0x020u
#define GENI_OUTPUT_CTRL 0x024u
#define GENI_CGC_CTRL 0x028u
#define GENI_STATUS 0x040u
#define GENI_SER_M_CLK_CFG 0x048u
#define GENI_IF_DISABLE_RO 0x064u
#define GENI_FW_REVISION_RO 0x068u
#define GENI_CLK_SEL 0x07cu
#define SPI_CPHA 0x224u
#define SPI_LOOPBACK 0x22cu
#define SPI_CPOL 0x230u
#define SPI_DEMUX_OUTPUT_INV 0x24cu
#define SPI_DEMUX_SEL 0x250u
#define GENI_BYTE_GRAN 0x254u
#define GENI_DMA_MODE_EN 0x258u
#define SPI_TRANS_CFG 0x25cu
#define GENI_TX_PACKING_CFG0 0x260u
#define GENI_TX_PACKING_CFG1 0x264u
#define SPI_WORD_LEN 0x268u
#define SPI_TX_TRANS_LEN 0x26cu
#define SPI_RX_TRANS_LEN 0x270u
#define SPI_DELAY_COUNTERS 0x278u
#define GENI_RX_PACKING_CFG0 0x284u
#define GENI_RX_PACKING_CFG1 0x288u
#define GENI_M_CMD0 0x600u
#define GENI_M_CMD_CTRL 0x604u
#define GENI_M_IRQ_STATUS 0x610u
#define GENI_M_IRQ_EN 0x614u
#define GENI_M_IRQ_CLEAR 0x618u
#define GENI_S_IRQ_CLEAR 0x648u
#define GENI_TX_FIFO 0x700u
#define GENI_RX_FIFO 0x780u
#define GENI_TX_FIFO_STATUS 0x800u
#define GENI_RX_FIFO_STATUS 0x804u
#define GENI_TX_WATERMARK 0x80cu
#define GENI_RX_WATERMARK 0x810u
#define GENI_RX_RFR_WATERMARK 0x814u
#define SE_DMA_TX_IRQ_CLR 0xc44u
#define SE_DMA_RX_IRQ_CLR 0xd44u
#define SE_GSI_EVENT_EN 0xe18u
#define SE_IRQ_EN 0xe1cu
#define SE_HW_PARAM_0 0xe24u
#define SE_DMA_GENERAL_CFG 0xe30u

#define M_CMD_DONE (1u << 0)
#define M_CMD_CANCEL (1u << 4)
#define M_CMD_ABORT (1u << 5)
#define M_ERRORS ((1u << 1) | (1u << 2) | (1u << 3) | (1u << 24) | (1u << 25) | (1u << 28) | (1u << 29))
#define SPI_FULL_DUPLEX (3u << 27)
#define GENI_POLL_LIMIT 2000u
#define GENI_POLL_DELAY_US 100u

static uint32_t
geni_read(const struct alioth_geni_spi *spi, uint32_t offset)
{
	return spi->io.read32(spi->io.context, offset);
}

static void
geni_write(const struct alioth_geni_spi *spi, uint32_t offset, uint32_t value)
{
	spi->io.write32(spi->io.context, offset, value);
}

static void
geni_delay(const struct alioth_geni_spi *spi, uint32_t usec)
{
	spi->io.delay_us(spi->io.context, usec);
}

static void
geni_drain(struct alioth_geni_spi *spi, uint8_t *rx, uint32_t length,
	uint32_t *received)
{
	const uint32_t status = geni_read(spi, GENI_RX_FIFO_STATUS);
	const uint32_t words = status & 0x01ffffffu;
	uint32_t bytes = words * 4u;

	if (status & 0x80000000u) {
		const uint32_t valid = (status >> 28) & 7u;
		if (valid != 0 && valid < 4) {
			bytes -= 4u - valid;
		}
	}
	for (uint32_t word_index = 0; word_index < words; ++word_index) {
		const uint32_t word = geni_read(spi, GENI_RX_FIFO);
		for (uint32_t byte_index = 0; byte_index < 4 && bytes != 0; ++byte_index, --bytes) {
			if (*received < length) {
				rx[*received] = (uint8_t)(word >> (8u * byte_index));
			}
			++*received;
		}
	}
}

static void
geni_recover(struct alioth_geni_spi *spi)
{
	geni_write(spi, GENI_M_CMD_CTRL, 1u << 2);
	for (uint32_t retry = 0; retry < GENI_POLL_LIMIT; ++retry) {
		if (geni_read(spi, GENI_M_IRQ_STATUS) & M_CMD_CANCEL) {
			break;
		}
		geni_delay(spi, GENI_POLL_DELAY_US);
	}
	if (!(geni_read(spi, GENI_M_IRQ_STATUS) & M_CMD_CANCEL)) {
		geni_write(spi, GENI_M_CMD_CTRL, 1u << 1);
		for (uint32_t retry = 0; retry < GENI_POLL_LIMIT; ++retry) {
			if (geni_read(spi, GENI_M_IRQ_STATUS) & M_CMD_ABORT) {
				break;
			}
			geni_delay(spi, GENI_POLL_DELAY_US);
		}
	}
	for (uint32_t retry = 0; retry < 64; ++retry) {
		if ((geni_read(spi, GENI_RX_FIFO_STATUS) & 0x01ffffffu) == 0) {
			break;
		}
		(void)geni_read(spi, GENI_RX_FIFO);
	}
	geni_write(spi, GENI_M_IRQ_CLEAR, 0xffffffffu);
}

bool
alioth_geni_spi_init(struct alioth_geni_spi *spi, const struct alioth_geni_io *io,
	uint32_t source_hz, uint32_t clock_select)
{
	if (spi == 0) {
		return false;
	}
	*spi = (struct alioth_geni_spi){ 0 };
	if (io == 0 || io->read32 == 0 || io->write32 == 0 ||
	    io->delay_us == 0 || source_hz == 0 || clock_select > 7) {
		return false;
	}
	*spi = (struct alioth_geni_spi){ .io = *io, .source_hz = source_hz,
		.clock_select = clock_select };
	if (((geni_read(spi, GENI_FW_REVISION_RO) >> 8) & 0xffu) != 1u ||
	    (geni_read(spi, GENI_IF_DISABLE_RO) & 1u) != 0) {
		return false;
	}
	spi->fifo_depth = (geni_read(spi, SE_HW_PARAM_0) >> 16) & 0x3fu;
	if (spi->fifo_depth < 4) {
		return false;
	}
	const uint64_t divider = ((uint64_t)source_hz + ALIOTH_GENI_SPI_MAX_HZ - 1u) /
	    ALIOTH_GENI_SPI_MAX_HZ;
	if (divider == 0 || divider > 0x0fffu) {
		return false;
	}
	spi->actual_hz = source_hz / (uint32_t)divider;
	if (spi->actual_hz > ALIOTH_GENI_SPI_MAX_HZ) {
		return false;
	}

	geni_write(spi, SE_GSI_EVENT_EN, 0);
	geni_write(spi, GENI_M_IRQ_CLEAR, 0xffffffffu);
	geni_write(spi, GENI_S_IRQ_CLEAR, 0xffffffffu);
	geni_write(spi, SE_DMA_TX_IRQ_CLR, 0xffffffffu);
	geni_write(spi, SE_DMA_RX_IRQ_CLR, 0xffffffffu);
	geni_write(spi, GENI_CGC_CTRL, geni_read(spi, GENI_CGC_CTRL) | 0x7fu);
	geni_write(spi, SE_DMA_GENERAL_CFG, geni_read(spi, SE_DMA_GENERAL_CFG) | 0x0fu);
	geni_write(spi, GENI_OUTPUT_CTRL, 0x7fu);
	geni_write(spi, GENI_FORCE_DEFAULT, 1);
	geni_write(spi, GENI_DMA_MODE_EN, geni_read(spi, GENI_DMA_MODE_EN) & ~1u);
	geni_write(spi, GENI_RX_WATERMARK, spi->fifo_depth - 3u);
	geni_write(spi, GENI_RX_RFR_WATERMARK, spi->fifo_depth - 2u);
	geni_write(spi, GENI_TX_WATERMARK, 0);
	geni_write(spi, SE_IRQ_EN, geni_read(spi, SE_IRQ_EN) | 0x0fu);
	geni_write(spi, GENI_M_IRQ_EN, geni_read(spi, GENI_M_IRQ_EN) | 0x7fc0007fu);
	geni_write(spi, SPI_LOOPBACK, 0);
	geni_write(spi, SPI_DEMUX_SEL, 0);
	geni_write(spi, SPI_CPHA, 0);
	geni_write(spi, SPI_CPOL, 0);
	geni_write(spi, SPI_DEMUX_OUTPUT_INV, 0);
	geni_write(spi, SPI_TRANS_CFG, geni_read(spi, SPI_TRANS_CFG) & ~2u);
	geni_write(spi, SPI_DELAY_COUNTERS, 0);
	geni_write(spi, GENI_TX_PACKING_CFG0, 0x0007f8feu);
	geni_write(spi, GENI_TX_PACKING_CFG1, 0x000ffefeu);
	geni_write(spi, GENI_RX_PACKING_CFG0, 0x0007f8feu);
	geni_write(spi, GENI_RX_PACKING_CFG1, 0x000ffefeu);
	geni_write(spi, GENI_BYTE_GRAN, 0);
	geni_write(spi, SPI_WORD_LEN, 4);
	geni_write(spi, GENI_CLK_SEL, clock_select);
	geni_write(spi, GENI_SER_M_CLK_CFG, ((uint32_t)divider << 4) | 1u);
	spi->initialized = true;
	return true;
}

uint32_t
alioth_geni_spi_exchange(void *context, const uint8_t *tx, uint8_t *rx,
	uint32_t length)
{
	struct alioth_geni_spi *spi = context;
	if (spi == 0 || !spi->initialized || tx == 0 || rx == 0 || length == 0) {
		return 0;
	}

	bool idle = false;
	for (uint32_t retry = 0; retry < GENI_POLL_LIMIT; ++retry) {
		if ((geni_read(spi, GENI_STATUS) & 1u) == 0) {
			idle = true;
			break;
		}
		geni_delay(spi, GENI_POLL_DELAY_US);
	}
	if (!idle) {
		geni_recover(spi);
		geni_delay(spi, ALIOTH_GENI_SPI_CS_HIGH_US);
		return 0;
	}

	uint32_t sent = 0;
	uint32_t received = 0;
	uint32_t status = 0;
	geni_write(spi, GENI_M_IRQ_CLEAR, 0xffffffffu);
	geni_write(spi, SPI_TX_TRANS_LEN, length);
	geni_write(spi, SPI_RX_TRANS_LEN, length);
	geni_write(spi, GENI_M_CMD0, SPI_FULL_DUPLEX);
	for (uint32_t retry = 0; retry < GENI_POLL_LIMIT; ++retry) {
		while (sent < length) {
			const uint32_t queued = geni_read(spi, GENI_TX_FIFO_STATUS) & 0x0fffffffu;
			if (queued + 1u >= spi->fifo_depth) {
				break;
			}
			uint32_t word = 0;
			for (uint32_t byte_index = 0; byte_index < 4 && sent < length;
			    ++byte_index, ++sent) {
				word |= (uint32_t)tx[sent] << (byte_index * 8u);
			}
			geni_write(spi, GENI_TX_FIFO, word);
		}
		status = geni_read(spi, GENI_M_IRQ_STATUS);
		geni_drain(spi, rx, length, &received);
		if (status & M_ERRORS) {
			break;
		}
		if (status & M_CMD_DONE) {
			geni_drain(spi, rx, length, &received);
			geni_write(spi, GENI_M_IRQ_CLEAR, status);
			const bool complete = sent == length && received == length;
			geni_delay(spi, ALIOTH_GENI_SPI_CS_HIGH_US);
			return complete ? length : 0;
		}
		geni_delay(spi, GENI_POLL_DELAY_US);
	}
	geni_write(spi, GENI_M_IRQ_CLEAR, status);
	geni_recover(spi);
	geni_delay(spi, ALIOTH_GENI_SPI_CS_HIGH_US);
	return 0;
}
