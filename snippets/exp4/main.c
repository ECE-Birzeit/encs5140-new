// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (SSI0 pins)
#define RCGC_SSI0      (1U << 0)        // RCGCSSI bit for SSI0
#define RCGC_TIMER1    (1U << 1)        // RCGCTIMER bit for Timer1
#define RCGC_DMA       (1U << 0)        // RCGCDMA bit for the uDMA controller

// SSI0's pins, to the MCP4921
#define SSI0CLK        (1U << 2)        // PA2 -> SCK
#define SSI0FSS        (1U << 3)        // PA3 -> CS (frame select: low during each 16-bit frame)
#define SSI0TX         (1U << 5)        // PA5 -> SDI
#define SSI0_PINS      (SSI0CLK | SSI0FSS | SSI0TX)
#define PCTL_SSI0_MASK ((0xFU << 8) | (0xFU << 12) | (0xFU << 20))   // PA2, PA3, PA5 fields
#define PCTL_SSI0      ((0x2U << 8) | (0x2U << 12) | (0x2U << 20))   // 2 selects SSI0

// SSI0 registers
#define CR1_SSE        (1U << 1)        // CR1: SSI enable (MS = 0: master)
#define CR0_DSS_16     0xFU             // CR0: 16-bit frames, Freescale SPI, mode 0 (SPO = SPH = 0)
#define SSI_CPSR       2                // Clock prescaler (even, 2 to 254)
#define SSI_SCR        4                // SCK = 50 MHz / (CPSR * (1 + SCR)) = 5 MHz
#define SR_TNF         (1U << 1)        // SR: transmit FIFO not full

// MCP4921 command: the top 4 bits of every 16-bit word, then 12 data bits
#define DAC_GAIN_1X    (1U << 13)       // GA = 1: output = Vref * D / 4096
#define DAC_ACTIVE     (1U << 12)       // SHDN = 1: output on
#define DAC_CMD        (DAC_GAIN_1X | DAC_ACTIVE)

// Timer1A: the sample clock
#define CFG_32BIT      0x0
#define TAMR_PERIODIC  0x2
#define CTL_TAEN       (1U << 0)
#define TATO           (1U << 0)
#define FS_HZ          20000            // Samples per second
#define FS_LOAD        (SystemCoreClock / FS_HZ - 1)      // 2,499 at 50 MHz
#define TONE_HZ        440              // DDS output frequency (A4)

// uDMA: Timer1A requests channel 20 with encoding 0 (datasheet Table 9-1)
#define DMA_CH         20
#define DMA_BIT        (1U << DMA_CH)
#define CHMAP2_CH20    (0xFU << 16)     // CHMAP2: channel 20's encoding field (0 = Timer1A)
#define CFG_MASTEN     (1U << 0)        // CFG: controller on
#define CHCTL_DST_FIX  (0x3U << 30)     // Destination address doesn't move (SSI0->DR)
#define CHCTL_DST_16   (0x1U << 28)     // 16-bit writes
#define CHCTL_SRC_INC  (0x1U << 26)     // Source moves 2 bytes per item
#define CHCTL_SRC_16   (0x1U << 24)     // 16-bit reads
#define CHCTL_SIZE(n)  (((n) - 1U) << 4)  // Items in the transfer, minus one
#define CHCTL_BASIC    0x1U             // Basic mode: run once, then stop
#define USE_DMA        0                // 0: interrupt per sample (DDS). 1: uDMA plays the table

// One period of a sine, 64 samples, 12 bits: 2048 + 2047 sin(2 pi i / 64)
#define N_SINE         64
const uint16_t sine[N_SINE] = {
	2048, 2249, 2447, 2642, 2831, 3013, 3185, 3347,
	3495, 3630, 3750, 3853, 3939, 4007, 4056, 4085,
	4095, 4085, 4056, 4007, 3939, 3853, 3750, 3630,
	3495, 3347, 3185, 3013, 2831, 2642, 2447, 2249,
	2048, 1847, 1649, 1454, 1265, 1083,  911,  749,
	 601,  466,  346,  243,  157,   89,   40,   11,
	   1,   11,   40,   89,  157,  243,  346,  466,
	 601,  749,  911, 1083, 1265, 1454, 1649, 1847,
};

// The profiler from Experiment 1
typedef struct { uint32_t start, last, min, max, count; } profile_t;
volatile profile_t p_isr = { .min = 0xFFFFFFFF };   // The Timer1A handler

volatile uint32_t phase;                // DDS phase: the top 6 bits pick the table entry
volatile uint32_t tuning;               // Added to phase every sample: sets the frequency
volatile uint32_t load_permille;        // CPU time spent in the handler, in 0.1% units
// #endregion defines


// #region profiler
void cycles_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void prof_start(volatile profile_t *p) { p->start = DWT->CYCCNT; }

void prof_stop(volatile profile_t *p)
{
	p->last = DWT->CYCCNT - p->start;
	if (p->last < p->min) p->min = p->last;
	if (p->last > p->max) p->max = p->last;
	p->count++;
}
// #endregion profiler


// #region spi
// SSI0 as an SPI master: 16-bit frames, mode 0, 5 MHz
void ssi_init(void)
{
	SYSCTL->RCGCSSI  |= RCGC_SSI0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOA;
	while ((SYSCTL->PRGPIO & RCGC_GPIOA) == 0) {}
	while ((SYSCTL->PRSSI  & RCGC_SSI0)  == 0) {}

	GPIOA->AFSEL |= SSI0_PINS;
	GPIOA->PCTL   = (GPIOA->PCTL & ~PCTL_SSI0_MASK) | PCTL_SSI0;
	GPIOA->DEN   |= SSI0_PINS;

	SSI0->CR1  = 0;                     // Off, master
	SSI0->CC   = 0;                     // Clocked from the system clock
	SSI0->CPSR = SSI_CPSR;
	SSI0->CR0  = (SSI_SCR << 8) | CR0_DSS_16;
	SSI0->CR1  = CR1_SSE;               // On
}

// One sample to the DAC: the command bits, then the 12-bit value
void dac_write(uint32_t value)
{
	while ((SSI0->SR & SR_TNF) == 0) {} // Wait for room in the transmit FIFO
	SSI0->DR = DAC_CMD | (value & 0xFFF);
}
// #endregion spi


// #region dma
// The uDMA control table: one 16-byte entry per channel, aligned to 1024 bytes
typedef struct { uint32_t src_end, dst_end, control, unused; } dma_entry_t;
dma_entry_t dma_table[32] __attribute__((aligned(1024)));

uint16_t frames[N_SINE];                // The sine, as ready-to-send DAC words

void dma_init(void)
{
	for (int i = 0; i < N_SINE; i++)
		frames[i] = (uint16_t)(DAC_CMD | sine[i]);

	SYSCTL->RCGCDMA |= RCGC_DMA;
	while ((SYSCTL->PRDMA & RCGC_DMA) == 0) {}
	UDMA->CFG        = CFG_MASTEN;
	UDMA->CTLBASE    = (uint32_t)dma_table;
	UDMA->CHMAP2    &= ~CHMAP2_CH20;    // Channel 20 = Timer1A
	UDMA->PRIOCLR    = DMA_BIT;         // Default priority
	UDMA->ALTCLR     = DMA_BIT;         // Use the primary control entry
	UDMA->USEBURSTCLR = DMA_BIT;
	UDMA->REQMASKCLR = DMA_BIT;         // Let Timer1A's requests through
}

// Arm channel 20 to copy the whole table, one word per Timer1A time-out.
// Basic mode stops at the end, so this runs again after every pass.
void dma_start(void)
{
	dma_table[DMA_CH].src_end = (uint32_t)&frames[N_SINE - 1];   // Last item, not one past it
	dma_table[DMA_CH].dst_end = (uint32_t)&SSI0->DR;
	dma_table[DMA_CH].control = CHCTL_DST_FIX | CHCTL_DST_16 | CHCTL_SRC_INC | CHCTL_SRC_16
	                          | CHCTL_SIZE(N_SINE) | CHCTL_BASIC;
	UDMA->ENASET = DMA_BIT;
}
// #endregion dma


// #region handler
// Without DMA: runs every sample and does the synthesis.
// With DMA: runs once per pass through the table (the uDMA's "done" interrupt) and re-arms it.
void TIMER1A_Handler(void)
{
	prof_start(&p_isr);
	TIMER1->ICR = TATO;

	if (USE_DMA)
	{
		UDMA->CHIS = DMA_BIT;           // Acknowledge the completion
		dma_start();
	}
	else
	{
		phase += tuning;                // Direct digital synthesis
		dac_write(sine[phase >> 26]);   // Top 6 bits of 32: entry 0 to 63
	}

	prof_stop(&p_isr);
}
// #endregion handler


// #region main
int main(void)
{
	cycles_init();
	ssi_init();
	dac_write(2048);                    // Mid-scale: about 1.65 V on the DAC's output

	// tuning = TONE_HZ * 2^32 / FS_HZ: the phase step that wraps TONE_HZ times a second
	tuning = (uint32_t)(((uint64_t)TONE_HZ << 32) / FS_HZ);

	if (USE_DMA)
	{
		dma_init();
		dma_start();
	}

	SYSCTL->RCGCTIMER |= RCGC_TIMER1;
	while ((SYSCTL->PRTIMER & RCGC_TIMER1) == 0) {}
	TIMER1->CTL   = 0;
	TIMER1->CFG   = CFG_32BIT;
	TIMER1->TAMR  = TAMR_PERIODIC;
	TIMER1->TAILR = FS_LOAD;
	TIMER1->ICR   = TATO;
	TIMER1->IMR   = TATO;
	NVIC_EnableIRQ(TIMER1A_IRQn);
	TIMER1->CTL   = CTL_TAEN;

	// The handler's share of the CPU: cycles per run times runs per second
	uint32_t runs_per_second = USE_DMA ? FS_HZ / N_SINE : FS_HZ;
	while (1)
		load_permille = (uint32_t)((uint64_t)p_isr.last * runs_per_second * 1000 / SystemCoreClock);
}
// #endregion main
// #endregion full
