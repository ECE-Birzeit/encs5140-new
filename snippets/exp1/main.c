// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOE     (1U << 4)        // RCGCGPIO bit for Port E
#define RCGC_TIMER1    (1U << 1)        // RCGCTIMER bit for Timer1
#define RCGC_TIMER2    (1U << 2)        // RCGCTIMER bit for Timer2

// Debug pins on Port E, one per thing we time. Wire each to a logic analyzer channel.
#define D0             (1U << 1)        // PE1: high while busy_work() runs
#define D1             (1U << 2)        // PE2: high while the Timer1A handler runs
#define D2             (1U << 3)        // PE3: high while the Timer2A handler runs
#define DEBUG_PINS     (D0 | D1 | D2)

// Bit-specific addressing: writing to GPIOE_BASE + (pins << 2) changes only those pins,
// in one store instruction. No read-modify-write, so it is fast and safe inside interrupts.
#define PORTE_BITS(p)  (*((volatile uint32_t *)(GPIOE_BASE + ((p) << 2))))
#define PIN_HIGH(p)    (PORTE_BITS(p) = (p))
#define PIN_LOW(p)     (PORTE_BITS(p) = 0)

// Timer register values (same as ENCS4110)
#define CFG_32BIT      0x0              // CFG: one 32-bit timer
#define TAMR_PERIODIC  0x2              // TAMR: periodic, counting down
#define CTL_TAEN       (1U << 0)        // CTL: Timer A enable
#define TATO           (1U << 0)        // IMR, ICR: Timer A time-out

// Timing
#define TICK_HZ        1000             // Timer1A: the periodic task, 1 kHz
#define TICK_LOAD      (SystemCoreClock / TICK_HZ - 1)        // 49,999 at 50 MHz
#define DISTURB_HZ     1700             // Timer2A: a second interrupt, not a multiple of 1 kHz
#define DISTURB_LOAD   (SystemCoreClock / DISTURB_HZ - 1)
#define WORK_N         200              // Loop count for the function main() times
#define DISTURB_WORK   250              // Loop count inside the Timer2A handler

// Experiment switches: change these and rebuild (see "More to try")
#define DISTURB        0                // 1: start Timer2A, a second, slow interrupt
#define TIMER1_PRIO    2                // NVIC priority, 0 (highest) to 7 (lowest)
#define TIMER2_PRIO    2

// Results, read in the Watch window. All in clock cycles (50 per microsecond).
volatile uint32_t work_cycles;               // The last busy_work() time
volatile uint32_t work_min = 0xFFFFFFFF;     // Shortest busy_work() time seen
volatile uint32_t work_max;                  // Longest busy_work() time seen
volatile uint32_t lat_min = 0xFFFFFFFF;      // Shortest Timer1A interrupt latency
volatile uint32_t lat_max;                   // Longest Timer1A interrupt latency
volatile uint32_t ticks;                     // Timer1A interrupts so far
// #endregion defines


// #region helpers
// The cycle counter (DWT CYCCNT): a 32-bit counter in the Cortex-M4 core that
// counts every clock cycle. It wraps after 2^32 cycles, about 86 s at 50 MHz.
void cycles_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   // Turn on the core's trace block
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;              // Start counting
}

void debug_pins_init(void)
{
	SYSCTL->RCGCGPIO |= RCGC_GPIOE;
	while ((SYSCTL->PRGPIO & RCGC_GPIOE) == 0) {}     // Wait until Port E is ready
	GPIOE->DIR |= DEBUG_PINS;
	GPIOE->DEN |= DEBUG_PINS;
	PIN_LOW(DEBUG_PINS);
}

// Something to time: an empty loop. volatile stops the compiler from removing it.
void busy_work(uint32_t n)
{
	for (volatile uint32_t i = 0; i < n; i++) {}
}

// A periodic interrupt from a 32-bit timer, as in ENCS4110 Experiment 7.
void timer_periodic(TIMER0_Type *timer, uint32_t load)
{
	timer->CTL = 0;                     // Stop it while we set it up
	timer->CFG = CFG_32BIT;
	timer->TAMR = TAMR_PERIODIC;
	timer->TAILR = load;
	timer->ICR = TATO;
	timer->IMR = TATO;
	timer->CTL = CTL_TAEN;
}
// #endregion helpers


// #region handlers
// The periodic task. Its first job is to work out how late it started.
void TIMER1A_Handler(void)
{
	// The timer counts down from TAILR and reloads at the time-out, so
	// TAILR - TAV is the number of cycles since the time-out: the latency.
	uint32_t latency = TIMER1->TAILR - TIMER1->TAV;

	PIN_HIGH(D1);
	TIMER1->ICR = TATO;                 // Acknowledge the interrupt

	if (latency < lat_min) lat_min = latency;
	if (latency > lat_max) lat_max = latency;
	ticks++;

	PIN_LOW(D1);
}

// A second interrupt that does some slow work, to disturb the first.
void TIMER2A_Handler(void)
{
	PIN_HIGH(D2);
	TIMER2->ICR = TATO;
	busy_work(DISTURB_WORK);
	PIN_LOW(D2);
}
// #endregion handlers


// #region main
int main(void)
{
	cycles_init();
	debug_pins_init();

	// Timer1A: the 1 kHz periodic task
	SYSCTL->RCGCTIMER |= RCGC_TIMER1;
	while ((SYSCTL->PRTIMER & RCGC_TIMER1) == 0) {}
	timer_periodic(TIMER1, TICK_LOAD);
	NVIC_SetPriority(TIMER1A_IRQn, TIMER1_PRIO);
	NVIC_EnableIRQ(TIMER1A_IRQn);

	// Timer2A: the disturbing interrupt, only when DISTURB is 1
	if (DISTURB)
	{
		SYSCTL->RCGCTIMER |= RCGC_TIMER2;
		while ((SYSCTL->PRTIMER & RCGC_TIMER2) == 0) {}
		timer_periodic(TIMER2, DISTURB_LOAD);
		NVIC_SetPriority(TIMER2A_IRQn, TIMER2_PRIO);
		NVIC_EnableIRQ(TIMER2A_IRQn);
	}

	while (1)
	{
		// Time busy_work() two ways at once: the D0 pin for the logic
		// analyzer, and the cycle counter for the Watch window.
		uint32_t start = DWT->CYCCNT;
		PIN_HIGH(D0);
		busy_work(WORK_N);
		PIN_LOW(D0);
		work_cycles = DWT->CYCCNT - start;   // Unsigned subtraction survives a wrap

		if (work_cycles < work_min) work_min = work_cycles;
		if (work_cycles > work_max) work_max = work_cycles;

		busy_work(WORK_N);                  // A gap, so the D0 pulses are easy to tell apart
	}
}
// #endregion main
// #endregion full
