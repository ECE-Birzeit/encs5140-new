// Experiment 1 Task: a reusable profiler.
// Write the four TODOs (highlighted). The rest is provided: don't change it.
#include "TM4C123.h"

#define RCGC_TIMER1    (1U << 1)
#define CFG_32BIT      0x0
#define TAMR_PERIODIC  0x2
#define CTL_TAEN       (1U << 0)
#define TATO           (1U << 0)
#define TICK_LOAD      (SystemCoreClock / 1000 - 1)    // Timer1A at 1 kHz, as in the Activity

#define N              16                // Samples per average
#define CYCLES_PER_US  (SystemCoreClock / 1000000)     // 50 at 50 MHz

// One profile per piece of code you measure. All times are in clock cycles.
typedef struct {
	uint32_t start;                      // CYCCNT when prof_start() ran
	uint32_t last;                       // The latest measurement
	uint32_t min;                        // The shortest seen
	uint32_t max;                        // The longest seen: the worst case
	uint32_t count;                      // How many measurements so far
} profile_t;

// The three functions you will compare, and the timer interrupt.
volatile profile_t p_int   = { .min = 0xFFFFFFFF };
volatile profile_t p_shift = { .min = 0xFFFFFFFF };
volatile profile_t p_float = { .min = 0xFFFFFFFF };
volatile profile_t p_isr   = { .min = 0xFFFFFFFF };

volatile uint32_t result;                // Keeps the averages from being optimised away
uint16_t samples[N];                     // Pretend ADC readings, 0 to 4095


void cycles_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

// Start timing: remember the cycle counter.
void prof_start(volatile profile_t *p)
{
	// TODO 1: save the current cycle count in p->start // [!code highlight]
}

// Stop timing: work out how long it took and update the record.
void prof_stop(volatile profile_t *p)
{
	// TODO 2: the elapsed cycles since prof_start(), stored in p->last // [!code highlight]

	// TODO 3: update p->min, p->max and p->count from p->last // [!code highlight]
}


// Three ways to average N samples
uint32_t avg_divide(const uint16_t *x)   // Sum, then divide
{
	uint32_t sum = 0;
	for (int i = 0; i < N; i++) sum += x[i];
	return sum / N;
}

uint32_t avg_shift(const uint16_t *x)    // Sum, then shift: N is 16, so >> 4 divides by 16
{
	uint32_t sum = 0;
	for (int i = 0; i < N; i++) sum += x[i];
	return sum >> 4;
}

uint32_t avg_float(const uint16_t *x)    // In floating point, on the Cortex-M4F's FPU
{
	float sum = 0.0f;
	for (int i = 0; i < N; i++) sum += (float)x[i];
	return (uint32_t)(sum / (float)N);
}


// The 1 kHz periodic interrupt from the Activity, now timing itself
void TIMER1A_Handler(void)
{
	prof_start(&p_isr);
	TIMER1->ICR = TATO;
	result = avg_shift(samples);
	prof_stop(&p_isr);
}

int main(void)
{
	cycles_init();
	for (int i = 0; i < N; i++) samples[i] = (uint16_t)(i * 251 % 4096);

	SYSCTL->RCGCTIMER |= RCGC_TIMER1;
	while ((SYSCTL->PRTIMER & RCGC_TIMER1) == 0) {}
	TIMER1->CTL = 0;
	TIMER1->CFG = CFG_32BIT;
	TIMER1->TAMR = TAMR_PERIODIC;
	TIMER1->TAILR = TICK_LOAD;
	TIMER1->ICR = TATO;
	TIMER1->IMR = TATO;
	TIMER1->CTL = CTL_TAEN;
	NVIC_EnableIRQ(TIMER1A_IRQn);

	while (1)
	{
		// TODO 4: time each of the three averages with its own profile: // [!code highlight]
		// prof_start(&p_...), result = avg_...(samples), prof_stop(&p_...) // [!code highlight]
		result = avg_divide(samples);
		result = avg_shift(samples);
		result = avg_float(samples);
	}
}
