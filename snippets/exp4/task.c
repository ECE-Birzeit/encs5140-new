// Experiment 4 Task: a doorbell, played by direct digital synthesis.
// Write the three TODOs (highlighted). The rest is the Activity program without DMA: don't change it.
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (SSI0 pins)
#define RCGC_SSI0      (1U << 0)        // RCGCSSI bit for SSI0
#define RCGC_TIMER1    (1U << 1)        // RCGCTIMER bit for Timer1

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
#define GAP_MS         40               // Silence between notes, so repeated notes sound separate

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
// Every sample: direct digital synthesis. With tuning = 0 the phase stops and the
// output holds still: silence.
void TIMER1A_Handler(void)
{
	prof_start(&p_isr);
	TIMER1->ICR = TATO;
	phase += tuning;
	dac_write(sine[phase >> 26]);
	prof_stop(&p_isr);
}

// A 1 ms clock for note lengths
volatile uint32_t ms;
void SysTick_Handler(void) { ms++; }

void delay_ms(uint32_t n)
{
	uint32_t start = ms;
	while (ms - start < n) {}
}

// The tune: frequency in Hz (0 = rest) and length in ms. A two-tone doorbell: E5, then C5.
typedef struct { uint16_t hz; uint16_t ms; } note_t;
const note_t tune[] = {
	{ 659, 400 },                       // E5
	{ 523, 700 },                       // C5
	{   0, 1500 },                      // Rest before it rings again
};
#define TUNE_LEN       (sizeof tune / sizeof tune[0])

// The phase step for a frequency: hz * 2^32 / FS_HZ
uint32_t tuning_for(uint32_t hz)
{
	// TODO 1: return hz * 2^32 / FS_HZ, in 64-bit arithmetic so nothing overflows // [!code highlight]
	return 0;
}
int main(void)
{
	cycles_init();
	ssi_init();
	dac_write(2048);                    // Mid-scale: about 1.65 V on the DAC's output

	SysTick_Config(SystemCoreClock / 1000);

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

	while (1)
	{
		for (uint32_t i = 0; i < TUNE_LEN; i++)
		{
			// TODO 2: play note i: set tuning from its frequency, then wait its length // [!code highlight]

			// TODO 3: a GAP_MS silence after it (tuning 0), so two equal notes sound like two // [!code highlight]
		}
		load_permille = (uint32_t)((uint64_t)p_isr.last * FS_HZ * 1000 / SystemCoreClock);
	}
}
