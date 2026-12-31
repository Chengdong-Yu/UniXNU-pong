/* Goodix Berlin-D / Pong SM8475. Adapted from HackiOS redwood_goodix.c
 * (APSL 2.0). Hardware resources are the Pong live DT, checked against the
 * NothingOSS cape pinctrl and waipio GCC source. No Redwood peripherals. */
#include "PongInput.h"
#include "PongButtonCodes.h"
#include "PongPlatformResources.h"
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <pexpert/pexpert.h>
#include <kern/sched_prim.h>
#include <pexpert/device_tree.h>
#include <sys/systm.h>



extern vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t phys_addr, vm_size_t size);
extern kern_return_t thread_terminate(thread_t thread);
extern bool pong_macos_display_landscape(void);
extern bool pong_macos_dpu_viewport(uint32_t *dx, uint32_t *dy, uint32_t *dw, uint32_t *dh) __attribute__((weak_import));

static vm_offset_t tlmm, gcc, se, cmd_db;
static uint64_t tlmm_phys, gcc_phys, se_phys, rsc_phys, cmd_db_phys;
static uint32_t pins[6], gpio_offset, max_x, max_y;

static bool
property(DTEntry entry, const char *name, void *out, unsigned size)
{
    const void *value = NULL; unsigned length = 0;
    if (SecureDTGetProperty(entry, name, &value, &length) != kSuccess || length != size) return false;
    memcpy(out, value, size); return true;
}

static bool
configuration(void)
{
    DTEntry entry;
    if (SecureDTLookupEntry(NULL, "/arm-io/pong-touch", &entry) != kSuccess) return false;
    return property(entry,"spi-base",&se_phys,8) && property(entry,"tlmm-base",&tlmm_phys,8) &&
        property(entry,"gcc-base",&gcc_phys,8) && property(entry,"rsc-base",&rsc_phys,8) &&
        property(entry,"cmd-db-base",&cmd_db_phys,8) && property(entry,"gpio-offset",&gpio_offset,4) &&
        property(entry,"pins",pins,sizeof(pins)) && property(entry,"max-x",&max_x,4) &&
        property(entry,"max-y",&max_y,4) && se_phys==0x990000 && tlmm_phys==0xf000000 &&
        gcc_phys==0x100000 && rsc_phys==0x17a20000 && cmd_db_phys==0x80860000 &&
        gpio_offset==0x100000 && pins[0]==16 && pins[1]==17 && pins[2]==18 &&
        pins[3]==19 && pins[4]==21 && pins[5]==20 && max_x==1080 && max_y==2412;
}

static inline uint32_t
rd(vm_offset_t address)
{
	return *(volatile uint32_t *)address;
}

static inline void
wr(vm_offset_t address, uint32_t value)
{
	*(volatile uint32_t *)address = value;
	__asm__ volatile("dsb sy" ::: "memory");
}

static void
sleep_us(uint32_t us)
{
	delay_for_interval(us, NSEC_PER_USEC);
}

static void
sleep_ms(uint32_t ms)
{
	uint64_t deadline;
	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	assert_wait_deadline((event_t)&cmd_db, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

/* ---- pins (TLMM) ------------------------------------------------------------------------------- */

#define TLMM_PHYS               tlmm_phys
#define TLMM_SIZE               0x200000UL
#define GPIO_CFG(n)             (tlmm + gpio_offset + 0x1000UL * (n))         /* [1:0] pull, [5:2] function, [8:6] drive, [9] output */
#define GPIO_IO(n)              (tlmm + gpio_offset + 0x1000UL * (n) + 4)     /* bit 0 in, bit 1 out */
#define PULL_NONE               0
#define PULL_UP                 3

#define PIN_MISO                pins[0]
#define PIN_MOSI                pins[1]
#define PIN_CLK                 pins[2]
#define PIN_CS                  pins[3]
#define PIN_INT                 pins[4]      /* low = the chip has a report */
#define PIN_RESET               pins[5]     /* low = in reset */
#define PIN_FUNCTION_SPI        1       /* "qup15" */

static void
gpio_configure(unsigned pin, unsigned function, unsigned pull, unsigned ma, bool output)
{
	uint32_t value = pull | function << 2 | (ma / 2 - 1) << 6 | (output ? 1u << 9 : 0);
	wr(GPIO_CFG(pin), (rd(GPIO_CFG(pin)) & ~0x3ffu) | value);
}

static void
gpio_set(unsigned pin, bool high)
{
	wr(GPIO_IO(pin), high ? 2 : 0);
}

static bool
gpio_get(unsigned pin)
{
	return rd(GPIO_IO(pin)) & 1;
}

static void
gpio_output(unsigned pin, bool high, unsigned pull, unsigned ma)
{
	gpio_set(pin, high);            /* the level first, so that the pin never drives the wrong one */
	gpio_configure(pin, 0, pull, ma, true);
}

/* Actual cape TLMM summary SPI208 / GIC240, GPIO21 falling edge.
 * IRQ only acknowledges the pin and wakes this existing SPI owner. */
extern int armcpu_spi_share(uint32_t,void (*)(void *),void *);
extern kern_return_t clear_wait(thread_t,wait_result_t);
static volatile uint32_t touch_pending,touch_irqs,touch_spurious;
static volatile uint64_t touch_irq_time;
static uint64_t touch_frame_time,touch_latency_total,touch_latency_max;
static uint32_t touch_latency_count;
static bool touch_irq_armed;
static void touch_irq(void *unused) {
    (void)unused;
    if(!(rd(GPIO_CFG(PIN_INT)+12)&1)){++touch_spurious;return;}
    wr(GPIO_CFG(PIN_INT)+12,0);
    uint64_t empty=0,stamp=mach_absolute_time();
    __atomic_compare_exchange_n(&touch_irq_time,&empty,stamp,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
    __atomic_fetch_add(&touch_irqs,1,__ATOMIC_RELAXED);
    __atomic_store_n(&touch_pending,1,__ATOMIC_RELEASE);
    thread_wakeup((event_t)&touch_pending);
}
static bool arm_touch_irq(void) {
    uint32_t saved=rd(GPIO_CFG(PIN_INT)+8);
    /* TLMM INTR_CFG[3:2]: 0=level, 1=rising, 2=falling, 3=both (DT goodix,irq-flags=2). */
    uint32_t cfg=(saved&~((7u<<5)|(3u<<2)|(1u<<1)|1u))|(3u<<5)|(2u<<2)|(1u<<4);
    wr(GPIO_CFG(PIN_INT)+8,cfg);wr(GPIO_CFG(PIN_INT)+12,0);
    int rc=armcpu_spi_share(240,touch_irq,NULL);
    if(rc){wr(GPIO_CFG(PIN_INT)+8,saved);return false;}
    wr(GPIO_CFG(PIN_INT)+8,cfg|1);return true;
}
static void touch_wait(unsigned ms) {
    if(__atomic_exchange_n(&touch_pending,0,__ATOMIC_ACQ_REL))return;
    uint64_t deadline;clock_interval_to_deadline(ms,NSEC_PER_MSEC,&deadline);
    assert_wait_deadline((event_t)&touch_pending,THREAD_UNINT,deadline);
    if(__atomic_exchange_n(&touch_pending,0,__ATOMIC_ACQ_REL))clear_wait(current_thread(),THREAD_AWAKENED);
    else thread_block(THREAD_CONTINUE_NULL);
}

/* ---- the I/O supply (RPMh) ----------------------------------------------------------------------- */

#define CMD_DB_PHYS             cmd_db_phys
#define CMD_DB_SIZE             0x20000UL
struct cmd_db_slave {
	uint16_t id, header_offset, data_offset, count, version, reserved[3];
};
struct cmd_db_header {
	uint32_t version;
	uint8_t magic[4];
	struct cmd_db_slave slave[8];
	uint32_t checksum, reserved;
	uint8_t data[];
};
struct cmd_db_entry {
	char id[8];
	uint32_t priority[2];
	uint32_t address;
	uint16_t length, offset;
};

/* The RPMh address of a resource by its name in the command database the boot loader left; 0 = none. */
static uint32_t
rpmh_address(const char *name)
{
	const struct cmd_db_header *db = (const struct cmd_db_header *)cmd_db;
	char id[8] = { 0 };

	if (db->magic[0] != 0xdb || db->magic[1] != 0x30 || db->magic[2] != 0x03 || db->magic[3] != 0x0c) {
		printf("goodix: no command database (magic %02x %02x %02x %02x)\n", db->magic[0], db->magic[1], db->magic[2],
		    db->magic[3]);
		return 0;
	}
	strlcpy(id, name, sizeof(id));
	for (unsigned s = 0; s < 8; s++) {
		const struct cmd_db_slave *slave = &db->slave[s];
		if (slave->id == 0 || slave->count > 512 ||
		    __builtin_offsetof(struct cmd_db_header, data) + slave->header_offset +
		    slave->count * sizeof(struct cmd_db_entry) > CMD_DB_SIZE) {
			continue;
		}
		const struct cmd_db_entry *entry = (const struct cmd_db_entry *)(db->data + slave->header_offset);
		for (unsigned i = 0; i < slave->count; i++) {
			if (memcmp(entry[i].id, id, sizeof(id)) == 0) {
				return entry[i].address;
			}
		}
	}
	return 0;
}

/* Pong DT: AVDD=pm8350c_l3 at 2.7 V, IOVDD=pm8350c_l12 at 1.8 V.
 * Use the shared Pong APPSS owner, including its completion and conflict checks. */
static bool
io_supply_on(void)
{
    uint32_t avdd = rpmh_address("ldoc3"), iovdd = rpmh_address("ldoc12");
    if (!avdd || !iovdd || ((avdd >> 16) & 15) != 4 || ((iovdd >> 16) & 15) != 4) return false;
    if (!pong_rpmh_vote(iovdd, 1800) || !pong_rpmh_vote(iovdd + 4, 1) || !pong_rpmh_vote(iovdd + 8, 7)) return false;
    sleep_ms(3);
    if (!pong_rpmh_vote(avdd, 2700) || !pong_rpmh_vote(avdd + 4, 1) || !pong_rpmh_vote(avdd + 8, 7)) return false;
    sleep_ms(15);
    return true;
}

/* ---- clocks (GCC) -------------------------------------------------------------------------------- */

#define GCC_PHYS                gcc_phys
#define GCC_SIZE                0x70000UL
#define GCC_VOTE                (gcc + 0x62008)         /* the application processor's votes */
#define VOTE_QUP0_CORE_2X       (1u << 9)
#define VOTE_QUP0_CORE          (1u << 8)
#define VOTE_QUP0_M_AHB         (1u << 6)
#define VOTE_QUP0_S_AHB         (1u << 7)
#define VOTE_QUP0_SE4           (1u << 14)             /* Pong: wrapper 0 serial engine 4 */
#define GCC_QUP0_M_AHB_CBCR     (gcc + 0x27004)         /* bit 31: the clock is off */
#define GCC_QUP0_S_AHB_CBCR     (gcc + 0x27008)
#define GCC_QUP0_SE4_CBCR       (gcc + 0x274dc)
#define GCC_QUP0_SE4_CMD        (gcc + 0x274e4)         /* bit 0: take the new configuration */
#define GCC_QUP0_SE4_CFG        (gcc + 0x274e8)         /* [4:0] 2*divider-1, [10:8] source, [13:12] mode */
#define GCC_QUP0_SE4_DFSR       (gcc + 0x274f8)         /* bit 0: the engine chooses among preset rates itself */
#define GCC_QUP0_SE4_PERF_CFG(l) (gcc + 0x27500 + 4 * (l))
#define GCC_QUP0_SE4_PERF_M(l)  (gcc + 0x27540 + 4 * (l))
#define GCC_QUP0_SE4_PERF_N(l)  (gcc + 0x27580 + 4 * (l))
#define CLOCK_OFF               (1u << 31)
#define XO_HZ                   19200000

static uint32_t se_source_hz, se_clock_select;

static uint32_t
rcg_rate(uint32_t cfg, uint32_t m, uint32_t not_n_minus_m)
{
	static const uint32_t parent[8] = { XO_HZ, 600000000, 0, 0, 0, 0, 300000000, 0 };
	uint64_t hz = parent[cfg >> 8 & 7];
	uint32_t divider = cfg & 0x1f, mode = cfg >> 12 & 3;

	if (divider) {
		hz = hz * 2 / (divider + 1);
	}
	if (mode) {
		uint32_t n = (~not_n_minus_m & 0xffff) + (m & 0xffff);

		if (n) {
			hz = hz * (m & 0xffff) / n;
		}
	}
	return (uint32_t)hz;
}

static inline bool
cbcr_ready(uint32_t value)
{
	/* SM8475 QUP0 S_AHB uses HW_CTL (bit 1): CLK_OFF stays 1 while idle and wakes automatically on AHB access. */
	return !(value & CLOCK_OFF) || (value & 2u);
}

static bool
clocks_on(void)
{
	se_source_hz = 0;
	se_clock_select = 0;
	wr(GCC_VOTE, rd(GCC_VOTE) | VOTE_QUP0_CORE_2X | VOTE_QUP0_CORE | VOTE_QUP0_M_AHB | VOTE_QUP0_S_AHB);
	if (rd(GCC_QUP0_SE4_DFSR) & 1) {
		/* Prefer the lowest preset >= 9.6 MHz (matches 9.6 MHz SPI within Berlin-D 20 MHz limit), else highest >= 4 MHz. */
		uint32_t fb_hz = 0, fb_level = 0;
		for (uint32_t level = 0; level < 8; level++) {
			uint32_t hz = rcg_rate(rd(GCC_QUP0_SE4_PERF_CFG(level)), rd(GCC_QUP0_SE4_PERF_M(level)),
			    rd(GCC_QUP0_SE4_PERF_N(level)));

			if (hz >= 9600000 && (se_source_hz == 0 || hz < se_source_hz)) {
				se_source_hz = hz;
				se_clock_select = level;
			}
			if (hz >= 4000000 && hz > fb_hz) {
				fb_hz = hz;
				fb_level = level;
			}
		}
		if (se_source_hz == 0) {
			se_source_hz = fb_hz;
			se_clock_select = fb_level;
		}
		if (se_source_hz == 0) {
			printf("goodix: no usable preset clock rate\n");
			return false;
		}
	} else {
		/* the crystal, undivided: nothing else has to be running */
		wr(GCC_QUP0_SE4_CFG, (rd(GCC_QUP0_SE4_CFG) & ~0x371fu) | 1);
		wr(GCC_QUP0_SE4_CMD, rd(GCC_QUP0_SE4_CMD) | 1);
		for (int i = 0; i < 500 && (rd(GCC_QUP0_SE4_CMD) & 1); i++) {
			sleep_us(10);
		}
		if (rd(GCC_QUP0_SE4_CMD) & 1) {
			printf("goodix: the serial engine's clock does not take its configuration (%#x)\n", rd(GCC_QUP0_SE4_CMD));
			return false;
		}
		se_source_hz = XO_HZ;
		se_clock_select = 0;
	}
	wr(GCC_VOTE, rd(GCC_VOTE) | VOTE_QUP0_SE4);
	for (int i = 0; i < 1000; i++) {
		if (cbcr_ready(rd(GCC_QUP0_M_AHB_CBCR)) &&
		    cbcr_ready(rd(GCC_QUP0_S_AHB_CBCR)) &&
		    cbcr_ready(rd(GCC_QUP0_SE4_CBCR))) {
			return true;
		}
		sleep_us(10);
	}
	printf("goodix: clocks stay off: %#x %#x %#x\n", rd(GCC_QUP0_M_AHB_CBCR), rd(GCC_QUP0_S_AHB_CBCR),
	    rd(GCC_QUP0_SE4_CBCR));
	return false;
}

/* ---- SPI through the serial engine (GENI) ---------------------------------------------------------- */

#define SE_PHYS                 se_phys
#define SE_SIZE                 0x4000UL
#define GENI_FORCE_DEFAULT      (se + 0x020)
#define GENI_OUTPUT_CTRL        (se + 0x024)
#define GENI_CGC_CTRL           (se + 0x028)
#define GENI_STATUS             (se + 0x040)    /* bit 0: a command is running */
#define GENI_SER_M_CLK_CFG      (se + 0x048)    /* bit 0 enable, [15:4] divider */
#define GENI_IF_DISABLE_RO      (se + 0x064)    /* bit 0: no FIFO interface */
#define GENI_FW_REVISION_RO     (se + 0x068)    /* [15:8] protocol: 1 = SPI */
#define GENI_CLK_SEL            (se + 0x07c)
#define SPI_CPHA                (se + 0x224)
#define SPI_LOOPBACK            (se + 0x22c)
#define SPI_CPOL                (se + 0x230)
#define SPI_DEMUX_OUTPUT_INV    (se + 0x24c)
#define SPI_DEMUX_SEL           (se + 0x250)
#define GENI_BYTE_GRAN          (se + 0x254)
#define GENI_DMA_MODE_EN        (se + 0x258)
#define SPI_TRANS_CFG           (se + 0x25c)
#define GENI_TX_PACKING_CFG0    (se + 0x260)
#define GENI_TX_PACKING_CFG1    (se + 0x264)
#define SPI_WORD_LEN            (se + 0x268)
#define SPI_TX_TRANS_LEN        (se + 0x26c)
#define SPI_RX_TRANS_LEN        (se + 0x270)
#define SPI_DELAY_COUNTERS      (se + 0x278)
#define GENI_RX_PACKING_CFG0    (se + 0x284)
#define GENI_RX_PACKING_CFG1    (se + 0x288)
#define GENI_M_CMD0             (se + 0x600)    /* [31:27] operation */
#define GENI_M_CMD_CTRL         (se + 0x604)    /* bit 2 cancel, bit 1 abort */
#define GENI_M_IRQ_STATUS       (se + 0x610)
#define GENI_M_IRQ_EN           (se + 0x614)
#define GENI_M_IRQ_CLEAR        (se + 0x618)
#define GENI_S_IRQ_CLEAR        (se + 0x648)
#define GENI_TX_FIFO            (se + 0x700)
#define GENI_RX_FIFO            (se + 0x780)
#define GENI_TX_FIFO_STATUS     (se + 0x800)    /* [27:0] words */
#define GENI_RX_FIFO_STATUS     (se + 0x804)    /* bit 31 last, [30:28] bytes of the last word, [24:0] words */
#define GENI_TX_WATERMARK       (se + 0x80c)
#define GENI_RX_WATERMARK       (se + 0x810)
#define GENI_RX_RFR_WATERMARK   (se + 0x814)
#define SE_DMA_TX_IRQ_CLR       (se + 0xc44)
#define SE_DMA_RX_IRQ_CLR       (se + 0xd44)
#define SE_GSI_EVENT_EN         (se + 0xe18)
#define SE_IRQ_EN               (se + 0xe1c)
#define SE_HW_PARAM_0           (se + 0xe24)    /* [21:16] FIFO depth in words */
#define SE_DMA_GENERAL_CFG      (se + 0xe30)

#define M_CMD_DONE              (1u << 0)
#define M_CMD_CANCEL            (1u << 4)
#define M_CMD_ABORT             (1u << 5)
#define M_ERRORS                ((1u << 1) | (1u << 2) | (1u << 3) | (1u << 24) | (1u << 25) | (1u << 28) | (1u << 29))
#define SPI_FULL_DUPLEX         (3u << 27)

static uint32_t fifo_depth;

/* 0 = ready; otherwise why the engine cannot be used */
static const char *
geni_spi_init(uint32_t hz)
{
	uint32_t divider;

	if ((rd(GENI_FW_REVISION_RO) >> 8 & 0xff) != 1) {
		return "the serial engine has no SPI firmware";
	}
	if (rd(GENI_IF_DISABLE_RO) & 1) {
		return "the serial engine's FIFO interface is disabled";
	}
	fifo_depth = rd(SE_HW_PARAM_0) >> 16 & 0x3f;
	if (fifo_depth < 4) {
		return "the serial engine reports no FIFO";
	}
	wr(SE_GSI_EVENT_EN, 0);
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
	wr(GENI_S_IRQ_CLEAR, 0xffffffff);
	wr(SE_DMA_TX_IRQ_CLR, 0xffffffff);
	wr(SE_DMA_RX_IRQ_CLR, 0xffffffff);
	wr(GENI_CGC_CTRL, rd(GENI_CGC_CTRL) | 0x7f);
	wr(SE_DMA_GENERAL_CFG, rd(SE_DMA_GENERAL_CFG) | 0xf);
	wr(GENI_OUTPUT_CTRL, 0x7f);
	wr(GENI_FORCE_DEFAULT, 1);
	wr(GENI_DMA_MODE_EN, rd(GENI_DMA_MODE_EN) & ~1u);
	wr(GENI_RX_WATERMARK, fifo_depth - 3);
	wr(GENI_RX_RFR_WATERMARK, fifo_depth - 2);
	wr(GENI_TX_WATERMARK, 0);
	/* the status bits we poll follow these enables; the interrupt itself stays masked at the GIC */
	wr(SE_IRQ_EN, rd(SE_IRQ_EN) | 0xf);
	wr(GENI_M_IRQ_EN, rd(GENI_M_IRQ_EN) | 0x7fc0007f);

	/* mode 0, chip select 0, 8 bits, most significant first, four bytes in a FIFO word */
	wr(SPI_LOOPBACK, 0);
	wr(SPI_DEMUX_SEL, 0);
	wr(SPI_CPHA, 0);
	wr(SPI_CPOL, 0);
	wr(SPI_DEMUX_OUTPUT_INV, 0);
	wr(SPI_TRANS_CFG, rd(SPI_TRANS_CFG) & ~2u);
	wr(SPI_DELAY_COUNTERS, 0);
	wr(GENI_TX_PACKING_CFG0, 0x0007f8fe);
	wr(GENI_TX_PACKING_CFG1, 0x000ffefe);
	wr(GENI_RX_PACKING_CFG0, 0x0007f8fe);
	wr(GENI_RX_PACKING_CFG1, 0x000ffefe);
	wr(GENI_BYTE_GRAN, 0);
	wr(SPI_WORD_LEN, 8 - 4);

	divider = (se_source_hz + hz - 1) / hz;
	wr(GENI_CLK_SEL, se_clock_select & 7);
	wr(GENI_SER_M_CLK_CFG, (divider ? divider : 1) << 4 | 1);
	return NULL;
}

static void
geni_drain(uint8_t *rx, uint32_t length, uint32_t *received)
{
	uint32_t status = rd(GENI_RX_FIFO_STATUS), words = status & 0x01ffffff, bytes = words * 4;
	if (words > fifo_depth) return; /* inaccessible/bad status must not cause an unbounded MMIO drain */

	if (status & 0x80000000u) {
		uint32_t valid = status >> 28 & 7;

		if (valid && valid < 4) {
			bytes -= 4 - valid;
		}
	}
	for (uint32_t i = 0; i < words; i++) {
		uint32_t word = rd(GENI_RX_FIFO);

		for (int j = 0; j < 4 && bytes; j++, bytes--) {
			if (*received < length) {
				if (rx) {
					rx[*received] = (uint8_t)(word >> (8 * j));
				}
				(*received)++;
			}
		}
	}
}

static void
geni_recover(void)
{
	wr(GENI_M_CMD_CTRL, 1u << 2);
	for (int i = 0; i < 2000 && !(rd(GENI_M_IRQ_STATUS) & M_CMD_CANCEL); i++) {
		sleep_us(100);
	}
	if (!(rd(GENI_M_IRQ_STATUS) & M_CMD_CANCEL)) {
		wr(GENI_M_CMD_CTRL, 1u << 1);
		for (int i = 0; i < 2000 && !(rd(GENI_M_IRQ_STATUS) & M_CMD_ABORT); i++) {
			sleep_us(100);
		}
	}
	for (int i = 0; i < 64 && (rd(GENI_RX_FIFO_STATUS) & 0x01ffffff); i++) {
		(void)rd(GENI_RX_FIFO);
	}
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
}

/* One transfer with the chip selected throughout: `length` bytes out (zeros without tx) and as many in. */
static bool
geni_transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
	static unsigned complaints;
	uint32_t sent = 0, received = 0, status = 0;
	uint64_t deadline;

	for (int i = 0; rd(GENI_STATUS) & 1; i++) {
		if (i > 2000) {
			geni_recover();
			break;
		}
		sleep_us(100);
	}
	wr(GENI_M_IRQ_CLEAR, 0xffffffff);
	wr(SPI_TX_TRANS_LEN, length);
	wr(SPI_RX_TRANS_LEN, length);
	wr(GENI_M_CMD0, SPI_FULL_DUPLEX);
	clock_interval_to_deadline(200, NSEC_PER_MSEC, &deadline);
	while (mach_absolute_time() < deadline) {
		while (sent < length && (rd(GENI_TX_FIFO_STATUS) & 0x0fffffff) + 1 < fifo_depth) {
			uint32_t word = 0;

			for (int j = 0; j < 4 && sent < length; j++, sent++) {
				word |= (uint32_t)(tx ? tx[sent] : 0) << (8 * j);
			}
			wr(GENI_TX_FIFO, word);
		}
		status = rd(GENI_M_IRQ_STATUS);
		geni_drain(rx, length, &received);
		if (status & M_ERRORS) {
			break;
		}
		if (status & M_CMD_DONE) {
			geni_drain(rx, length, &received);
			wr(GENI_M_IRQ_CLEAR, status);
			if (received == length) {
				return true;
			}
			break;
		}
	}
	if (complaints++ < 8) {
		printf("goodix: SPI transfer of %u bytes failed: status %#x, sent %u, received %u\n", length, status, sent,
		    received);
	}
	geni_recover();
	return false;
}

/* ---- SPI by hand, on the same pins ----------------------------------------------------------------- */

static unsigned bitbang_in, bitbang_out;

static void
bitbang_init(void)
{
	gpio_output(PIN_CS, true, PULL_NONE, 6);
	gpio_output(PIN_CLK, false, PULL_NONE, 6);
	gpio_output(bitbang_out, false, PULL_NONE, 6);
	gpio_configure(bitbang_in, 0, PULL_NONE, 2, false);
}

static bool
bitbang_transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
	gpio_set(PIN_CS, false);
	for (uint32_t i = 0; i < length; i++) {
		uint8_t out = tx ? tx[i] : 0, in = 0;

		for (int bit = 7; bit >= 0; bit--) {
			gpio_set(bitbang_out, out >> bit & 1);
			gpio_set(PIN_CLK, true);
			in = (uint8_t)(in << 1 | gpio_get(bitbang_in));
			gpio_set(PIN_CLK, false);
		}
		if (rx) {
			rx[i] = in;
		}
	}
	gpio_set(PIN_CS, true);
	return true;
}

static bool (*spi_transfer)(const uint8_t *tx, uint8_t *rx, uint32_t length);

/* ---- the Goodix chip ------------------------------------------------------------------------------- */

#define GOODIX_FW_VERSION       0x10014         /* 28 bytes */
#define GOODIX_IC_INFO          0x10070         /* a 16-bit length, then that many bytes */
#define GOODIX_MAX_READ         1024
#define GOODIX_MAX_TOUCHES      10
#define GOODIX_STATUS_TOUCH     0x80
#define GOODIX_STATUS_REQUEST   0x40
#define GOODIX_REQUEST_RESET    3

static uint8_t spi_tx[8 + GOODIX_MAX_READ], spi_rx[8 + GOODIX_MAX_READ];
static uint32_t touch_address, command_address;

static bool
goodix_read(uint32_t address, uint8_t *data, uint32_t length)
{
	if (length > GOODIX_MAX_READ) {
		return false;
	}
	spi_tx[0] = 0xf1;
	spi_tx[1] = (uint8_t)(address >> 24);
	spi_tx[2] = (uint8_t)(address >> 16);
	spi_tx[3] = (uint8_t)(address >> 8);
	spi_tx[4] = (uint8_t)address;
	spi_tx[5] = spi_tx[6] = spi_tx[7] = 0xff;
	memset(spi_tx + 8, 0, length);
	if (!spi_transfer(spi_tx, spi_rx, 8 + length)) {
		return false;
	}
	memcpy(data, spi_rx + 8, length);
	return true;
}

static bool
goodix_write(uint32_t address, const uint8_t *data, uint32_t length)
{
	if (length > GOODIX_MAX_READ) {
		return false;
	}
	spi_tx[0] = 0xf0;
	spi_tx[1] = (uint8_t)(address >> 24);
	spi_tx[2] = (uint8_t)(address >> 16);
	spi_tx[3] = (uint8_t)(address >> 8);
	spi_tx[4] = (uint8_t)address;
	memcpy(spi_tx + 5, data, length);
	return spi_transfer(spi_tx, NULL, 5 + length);
}

/* The chip's blocks end in the 16-bit sum of their bytes; all zeros or all ones is no answer at all. */
static bool
goodix_checksum_ok(const uint8_t *data, uint32_t length)
{
	uint32_t sum = 0;
	bool blank = true;

	if (length < 2) {
		return false;
	}
	for (uint32_t i = 0; i < length - 2; i++) {
		sum += data[i];
		blank &= data[i] == 0 || data[i] == 0xff;
	}
	return !blank && (uint16_t)sum == (uint16_t)(data[length - 2] | data[length - 1] << 8);
}

static uint16_t
le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t
le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void
touch_reset(void)
{
	gpio_set(PIN_RESET, false);
	sleep_ms(2);
	gpio_set(PIN_RESET, true);
	sleep_ms(100);
}

/* Is the chip there and running its firmware? Finds where it keeps the touch report. */
static bool
goodix_probe(bool verbose)
{
	static uint8_t info[GOODIX_MAX_READ];
	uint8_t fw_version[28];
	uint32_t length, offset;

	if (!goodix_read(GOODIX_FW_VERSION, fw_version, sizeof(fw_version))) {
		return false;
	}
	if (!goodix_checksum_ok(fw_version, sizeof(fw_version))) {
		if (verbose) {
			printf("goodix: no valid firmware version: %02x %02x %02x %02x %02x %02x %02x %02x ... %02x %02x\n",
			    fw_version[0], fw_version[1], fw_version[2], fw_version[3], fw_version[4], fw_version[5], fw_version[6], fw_version[7],
			    fw_version[26], fw_version[27]);
		}
		return false;
	}
	printf("goodix: chip \"%.6s\", firmware \"%.8s\" %02x.%02x.%02x.%02x, sensor %u\n", (const char *)fw_version,
	    (const char *)fw_version + 10, fw_version[18], fw_version[19], fw_version[20], fw_version[21], fw_version[23]);

	if (!goodix_read(GOODIX_IC_INFO, info, 2)) {
		return false;
	}
	length = le16(info);
	if (length < 40 || length >= GOODIX_MAX_READ || !goodix_read(GOODIX_IC_INFO, info, length) ||
	    !goodix_checksum_ok(info, length)) {
		printf("goodix: bad chip description (length %u)\n", length);
		return false;
	}
	/* the length, the version (16 bytes), the features (10), four counts, then five lists of 16-bit numbers */
	offset = 2 + 16 + 10 + 4;
	for (int i = 0; i < 5; i++) {
		if (offset >= length) {
			return false;
		}
		offset += 1 + 2u * info[offset];
	}
	if (offset + 48 + 2 > length) {
		printf("goodix: chip description too short (%u, lists end at %u)\n", length, offset);
		return false;
	}
	touch_address = le32(info + offset + 44);
	command_address = le32(info + offset + 0);      /* (the "misc" part: the command buffer comes first) */
    /* Pong vendor misc ABI: +48 header, +50 point size, +52/+54 real axes. */
    if (offset+56+2 > length || le16(info+offset+48)!=8 || le16(info+offset+50)!=8) return false;
    uint16_t x=le16(info+offset+52), y=le16(info+offset+54);
    if (x && y) { max_x=x;max_y=y; }
	printf("goodix: touch report at %#x, coordinates up to %u x %u\n", touch_address, max_x, max_y);
	return touch_address != 0;
}

/* What has been seen so far: said once a minute, so that the end of the log always tells. */
static struct {
	uint32_t polls, reports, touches, bad, last_x, last_y;
} seen;

/* Which fingers were down in the last report, and where. */
static struct {
	bool down, seen;
	uint32_t x, y;
} contact[GOODIX_MAX_TOUCHES];
static uint32_t flip;           /* boot-arg touch_flip: 1 = mirror left-right, 2 = mirror top-bottom */

static void
goodix_report(const uint8_t *touches, uint32_t count)
{
	static unsigned shown;

	for (int i = 0; i < GOODIX_MAX_TOUCHES; i++) {
		contact[i].seen = false;
	}
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *t = touches + 8 * i;
		uint32_t id = t[0] >> 4, kind = t[0] & 0xf;
		uint32_t x = le16(t + 2), y = le16(t + 4);

		if (id >= GOODIX_MAX_TOUCHES || kind == 1 || kind == 3) {       /* 1 and 3: a stylus */
			continue;
		}
		if (shown < 4) {
			shown++;
			printf("goodix: finger %u at %u, %u (of %u x %u)\n", id, x, y, max_x, max_y);
		}
		seen.touches++;
		seen.last_x = x;
		seen.last_y = y;
		const uint32_t span_x = max_x > 1 ? max_x - 1 : 1;
		const uint32_t span_y = max_y > 1 ? max_y - 1 : 1;
		if (x > span_x) x = span_x;
		if (y > span_y) y = span_y;
		uint32_t vdx = 0, vdy = 0, vdw = 0, vdh = 0;
		if (pong_macos_dpu_viewport && pong_macos_dpu_viewport(&vdx, &vdy, &vdw, &vdh)) {
			/* Inverse of PongMacDpu normalizeViewportGeom(): map physical edge-to-edge touch into WindowServer's active dst rect. */
			x = vdx + (x * (vdw > 1 ? vdw - 1 : 1) + span_x / 2) / span_x;
			y = vdy + (y * (vdh > 1 ? vdh - 1 : 1) + span_y / 2) / span_y;
			if (x > span_x) x = span_x;
			if (y > span_y) y = span_y;
		}
		x = (x * 65535u + span_x / 2) / span_x;
		y = (y * 65535u + span_y / 2) / span_y;
		if (flip & 1) {
			x = 65535 - x;
		}
		if (flip & 2) {
			y = 65535 - y;
		}
		if (pong_macos_display_landscape()) {
			const uint32_t portrait_x = x;
			x = y;
			y = 65535 - portrait_x;
		}
		contact[id].seen = true;
		if (!contact[id].down) {
			pong_input_contact(PONG_TOUCH_DOWN,id,x,y,touch_frame_time);
		} else if (contact[id].x != x || contact[id].y != y) {
			pong_input_contact(PONG_TOUCH_MOVE,id,x,y,touch_frame_time);
		}
		contact[id].down = true;
		contact[id].x = x;
		contact[id].y = y;
	}
	/* a finger that is no longer in the report has lifted */
	for (uint32_t id = 0; id < GOODIX_MAX_TOUCHES; id++) {
		if (contact[id].down && !contact[id].seen) {
			contact[id].down = false;
			pong_input_contact(PONG_TOUCH_UP,id,contact[id].x,contact[id].y,touch_frame_time);
		}
	}
    pong_input_commit(touch_frame_time);
}

static uint32_t touch_ack_fails, touch_recoveries, touch_consec_bad, touch_consec_zero_low;
static uint64_t touch_last_ok_ms, touch_last_recover_ms;

static uint64_t
touch_now_ms(void)
{
	uint64_t ns = 0;
	absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
	return ns / NSEC_PER_MSEC;
}

static bool
goodix_ack(void)
{
	const uint8_t zero = 0;
	for (unsigned attempt = 0; attempt < 3; ++attempt) {
		if (goodix_write(touch_address, &zero, 1)) {
			return true;
		}
		sleep_us(200);
	}
	touch_ack_fails++;
	if (touch_ack_fails <= 8 || !(touch_ack_fails & 63u)) {
		printf("goodix: ACK write failed (total=%u)\n", touch_ack_fails);
	}
	return false;
}

static void
release_all_contacts(void)
{
	const uint64_t now = mach_absolute_time();
	bool any = false;
	for (uint32_t id = 0; id < GOODIX_MAX_TOUCHES; id++) {
		if (contact[id].down) {
			contact[id].down = false;
			contact[id].seen = false;
			pong_input_contact(PONG_TOUCH_UP, id, contact[id].x, contact[id].y, now);
			any = true;
		}
	}
	if (any) {
		pong_input_commit(now);
	}
}

static bool
recover_controller(const char *reason)
{
	const uint64_t now_ms = touch_now_ms();
	if (touch_last_recover_ms && now_ms - touch_last_recover_ms < 2000) {
		return false;
	}
	touch_last_recover_ms = now_ms;
	touch_recoveries++;
	printf("goodix: recovering controller (%s, #%u, bad=%u, ack_fail=%u)\n",
	    reason, touch_recoveries, seen.bad, touch_ack_fails);
	release_all_contacts();
	touch_reset();
	bool ok = goodix_probe(false);
	if (!ok) {
		(void)io_supply_on();
		touch_reset();
		ok = goodix_probe(true);
	}
	if (ok) {
		(void)goodix_ack();
		touch_consec_bad = 0;
		touch_consec_zero_low = 0;
		touch_last_ok_ms = touch_now_ms();
		if (touch_irq_armed) {
			wr(GPIO_CFG(PIN_INT) + 12, 0);
		}
		__atomic_store_n(&touch_pending, 0, __ATOMIC_RELEASE);
		printf("goodix: controller recovered (#%u, report=%#x)\n", touch_recoveries, touch_address);
	} else {
		printf("goodix: recovery probe failed (#%u)\n", touch_recoveries);
	}
	return ok;
}

static bool
goodix_health_ok(void)
{
	uint8_t fw[28];
	if (!goodix_read(GOODIX_FW_VERSION, fw, sizeof(fw))) {
		return false;
	}
	return goodix_checksum_ok(fw, sizeof(fw));
}

/* Read the report if there is one, and tell the chip it has been read. */
static bool
goodix_poll(void)
{
	static uint8_t report[8 + 8 * GOODIX_MAX_TOUCHES + 2];
	static unsigned bad;
	const uint32_t first = 8 + 8 * 2 + 2;           /* the header and two fingers: all there is, most of the time */
	uint32_t count;

    const uint64_t irq_stamp=__atomic_exchange_n(&touch_irq_time,0,__ATOMIC_ACQ_REL);
    touch_frame_time=irq_stamp?irq_stamp:mach_absolute_time();
	seen.polls++;
	if (!goodix_read(touch_address, report, first)) {
		seen.bad++;
		touch_consec_bad++;
		return false;
	}
	if (report[0] == 0) {
		return false;
	}
	if (report[0] == 0xff) {
		seen.bad++;
		touch_consec_bad++;
		return false;
	}
	seen.reports++;
	count = report[2] & 0xf;
	if ((report[0] & GOODIX_STATUS_TOUCH) && count > 2 && count <= GOODIX_MAX_TOUCHES &&
	    !goodix_read(touch_address + 8, report + 8, 8 * count + 2)) {
		seen.bad++;
		touch_consec_bad++;
		(void)goodix_ack();
		return false;
	}
	if (!goodix_ack()) {
		touch_consec_bad++;
	}
	if (!goodix_checksum_ok(report, 8)) {
		seen.bad++;
		touch_consec_bad++;
		if (bad++ < 8) {
			printf("goodix: bad report header: %02x %02x %02x %02x %02x %02x %02x %02x\n", report[0], report[1],
			    report[2], report[3], report[4], report[5], report[6], report[7]);
		}
		return false;
	}
	if (report[0] & GOODIX_STATUS_REQUEST) {
		if ((report[2] & 0xf) == GOODIX_REQUEST_RESET || report[2] == GOODIX_REQUEST_RESET) {
			(void)recover_controller("chip-request");
		}
		return true;
	}
	if (!(report[0] & GOODIX_STATUS_TOUCH)) {
		touch_consec_bad = 0;
		touch_last_ok_ms = touch_now_ms();
		return true;
	}
	if (count > GOODIX_MAX_TOUCHES || (count && !goodix_checksum_ok(report + 8, count * 8 + 2))) {
		seen.bad++;
		touch_consec_bad++;
		if (bad++ < 8) {
			printf("goodix: bad report (%u touches)\n", count);
		}
		return false;
	}
	touch_consec_bad = 0;
	touch_consec_zero_low = 0;
	touch_last_ok_ms = touch_now_ms();
	goodix_report(report + 8, count);
    uint64_t ns=0;absolutetime_to_nanoseconds(mach_absolute_time()-touch_frame_time,&ns);
    const uint64_t us=ns/1000;touch_latency_total+=us;if(us>touch_latency_max)touch_latency_max=us;
    ++touch_latency_count;
    if(touch_latency_count==32u || !(touch_latency_count&255u))printf("Pong touch latency: reports=%u irq=%u spurious=%u bad=%u rec=%u read_mean_us=%llu read_max_us=%llu IRQ=%u\n",
        touch_latency_count,touch_irqs,touch_spurious,seen.bad,touch_recoveries,touch_latency_total/touch_latency_count,touch_latency_max,touch_irq_armed);
    return true;
}


/* No firmware upload, FocalTech strap scan, GPU or other Redwood subsystem. */
static bool
bring_up(void)
{
    gpio_output(PIN_RESET,true,PULL_UP,6);
    gpio_configure(PIN_INT,0,PULL_UP,6,false);
    if (clocks_on()) {
        const uint32_t speeds[] = { 9600000, 4000000 };
        bool supply_tried = false;
        for (unsigned s = 0; s < 2; ++s) {
            const char *problem = geni_spi_init(speeds[s]);
            if (problem) {
                printf("Pong touch: GENI unavailable: %s; use GPIO SPI\n", problem);
                break;
            }
            gpio_configure(PIN_MISO, 1, PULL_NONE, 6, false);
            gpio_configure(PIN_MOSI, 1, PULL_NONE, 6, false);
            gpio_configure(PIN_CLK, 1, PULL_NONE, 6, false);
            gpio_configure(PIN_CS, 1, PULL_NONE, 6, false);
            spi_transfer = geni_transfer;
            const uint32_t div = (se_source_hz + speeds[s] - 1) / speeds[s];
            const uint32_t actual_hz = div ? se_source_hz / div : se_source_hz;
            if (goodix_probe(false)) {
                printf("Pong touch: GENI HW SPI active %u Hz (src=%u div=%u lvl=%u)\n", actual_hz, se_source_hz, div, se_clock_select);
                return true;
            }
            if (!supply_tried && io_supply_on()) {
                supply_tried = true;
                touch_reset();
                if (goodix_probe(true)) {
                    printf("Pong touch: GENI HW SPI active %u Hz (src=%u div=%u lvl=%u, post-reset)\n", actual_hz, se_source_hz, div, se_clock_select);
                    return true;
                }
            }
        }
    }
    /* Only the two known data pins can exchange direction; no arbitrary scan. */
    spi_transfer=bitbang_transfer;
    for (unsigned attempt=0;attempt<2;attempt++) {
        bitbang_in=pins[attempt];bitbang_out=pins[1-attempt];bitbang_init();
        if (goodix_probe(false)) return true;
        if (attempt==0 && io_supply_on()) {touch_reset();if (goodix_probe(true)) return true;}
    }
    return false;
}

static void
touch_thread(__unused void *parameter, __unused wait_result_t result)
{
    tlmm=ml_io_map(TLMM_PHYS,TLMM_SIZE);gcc=ml_io_map(GCC_PHYS,GCC_SIZE);
    se=ml_io_map(SE_PHYS,SE_SIZE);
    cmd_db=ml_io_map_wcomb(CMD_DB_PHYS,CMD_DB_SIZE);
    if (!tlmm || !gcc || !se || !cmd_db) {
        printf("Pong touch: Goodix MMIO mapping failed; normal UI boot continues\n");
        thread_terminate(current_thread());return;
    }
    bool ready = false;
    const uint8_t clear = 0;
    for (unsigned attempt = 0; attempt < 5 && !ready; ++attempt) {
        if (attempt) {
            printf("Pong touch: retrying Goodix init (%u/5)\n", attempt + 1);
            sleep_ms(500);
        }
        if (!bring_up()) continue;
        /* A readable firmware identity does not mean the controller is scanning:
         * Android/REC may leave it in sleep or gesture mode. Pong's vendor
         * brl_resume() resets this already identified Berlin controller. Resume
         * before publishing input, and require the real firmware/report ABI again.
         * No firmware upload or fabricated contacts are used. */
        touch_reset();
        if (!goodix_probe(true)) {
            printf("Pong touch: controller did not resume after reset (attempt %u/5)\n", attempt + 1);
            continue;
        }
        if (!goodix_write(touch_address, &clear, 1)) {
            printf("Pong touch: cannot acknowledge resumed report (attempt %u/5)\n", attempt + 1);
            continue;
        }
        ready = true;
    }
    if (!ready) {
        printf("Pong touch: Goodix initialization failed after 5 attempts; normal UI boot continues\n");
        thread_terminate(current_thread());return;
    }
    pong_input_source_ready(0);
    printf("Pong touch: Berlin-D ready, SPI 0x%llx GPIO reset=%u irq=%u, axes %ux%u\n",
        se_phys,PIN_RESET,PIN_INT,max_x,max_y);
    touch_irq_armed=arm_touch_irq();
    printf("Pong touch: IRQ240 GPIO21 falling-edge=%u; bounded polling fallback retained\n",touch_irq_armed);
    touch_last_ok_ms = touch_now_ms();
    unsigned idle=0, health_fails=0;
    uint64_t last_health_ms = touch_last_ok_ms;
    for (;;) {
        const bool int_low = !gpio_get(PIN_INT);
        const bool pending = __atomic_exchange_n(&touch_pending, 0, __ATOMIC_ACQ_REL) != 0;
        if (pending || int_low) {
            idle = 0;
            bool got_any = false;
            for (unsigned burst = 0; burst < 4; ++burst) {
                if (!goodix_poll()) break;
                got_any = true;
                if (!__atomic_exchange_n(&touch_pending, 0, __ATOMIC_ACQ_REL) && gpio_get(PIN_INT)) break;
            }
            if (got_any) {
                touch_consec_zero_low = 0;
                health_fails = 0;
            } else if (!gpio_get(PIN_INT)) {
                touch_consec_zero_low++;
                if (touch_consec_zero_low == 6) {
                    (void)goodix_ack();
                } else if (touch_consec_zero_low >= 50) {
                    (void)recover_controller("int-stuck-low");
                }
                sleep_ms(touch_consec_zero_low >= 6 ? 8 : 1);
            }
            if (touch_consec_bad == 6) {
                (void)goodix_ack();
            } else if (touch_consec_bad >= 12) {
                (void)recover_controller("consec-bad");
            }
        } else if (++idle >= 10) {
            idle = 0;
            if (goodix_poll()) {
                health_fails = 0;
            } else {
                const uint64_t now_ms = touch_now_ms();
                if (now_ms - touch_last_ok_ms >= 3000 && now_ms - last_health_ms >= (health_fails ? 50 : 3000)) {
                    last_health_ms = now_ms;
                    if (goodix_health_ok()) {
                        health_fails = 0;
                        touch_last_ok_ms = now_ms;
                    } else if (++health_fails >= 2) {
                        health_fails = 0;
                        (void)recover_controller("health-timeout");
                    }
                }
            }
        }
        if (!__atomic_load_n(&touch_pending, __ATOMIC_ACQUIRE) && gpio_get(PIN_INT)) {
            touch_wait(touch_irq_armed ? 8 : 2);
        }
    }
}

void
pong_macos_goodix_start(void)
{
    uint32_t enabled=1;thread_t thread;
    PE_parse_boot_argn("pong_touch", &enabled, sizeof(enabled));
    if (enabled != 1) return;
    PE_parse_boot_argn("touch_flip", &flip, sizeof(flip));
    if (!configuration()) {printf("Pong touch: missing/incompatible Pong DT; SKIP\n");return;}
    if (kernel_thread_start(touch_thread,NULL,&thread)==KERN_SUCCESS) thread_deallocate(thread);
}
