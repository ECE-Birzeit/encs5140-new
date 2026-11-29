// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (UART0)
#define RCGC_GPIOE     (1U << 4)        // RCGCGPIO bit for Port E (analog input, debug pin)
#define RCGC_ADC0      (1U << 0)        // RCGCADC bit for ADC0
#define RCGC_TIMER0    (1U << 0)        // RCGCTIMER bit for Timer0
#define RCGC_UART0     (1U << 0)        // RCGCUART bit for UART0

// Pins
#define AIN0           (1U << 3)        // PE3: analog input 0, the signal we sample
#define D0             (1U << 1)        // PE1: debug pin, high while the ADC handler runs
#define U0RX           (1U << 0)        // PA0, to the LaunchPad's USB serial port
#define U0TX           (1U << 1)        // PA1
#define PCTL_PA01_MASK (0xFFU << 0)     // PA0's and PA1's fields in GPIOA->PCTL
#define PCTL_PA01_UART (0x11U << 0)     // 1 selects U0RX and U0TX

#define PORTE_BITS(p)  (*((volatile uint32_t *)(GPIOE_BASE + ((p) << 2))))
#define PIN_HIGH(p)    (PORTE_BITS(p) = (p))
#define PIN_LOW(p)     (PORTE_BITS(p) = 0)

// ADC0, sample sequencer 3 (one sample per trigger)
#define SS3            (1U << 3)        // ACTSS, IM, ISC: sequencer 3's bit
#define EMUX_SS3       (0xFU << 12)     // EMUX: sequencer 3's trigger field
#define EMUX_SS3_TIMER (0x5U << 12)     // 0x5 in that field: started by a timer
#define SSCTL_END0     (1U << 1)        // SSCTL3: the first sample is the last
#define SSCTL_IE0      (1U << 2)        // SSCTL3: interrupt when it's done

// Timer0: no interrupt of its own, it only starts the ADC
#define CFG_32BIT      0x0
#define TAMR_PERIODIC  0x2
#define CTL_TAEN       (1U << 0)        // CTL: Timer A enable
#define CTL_TAOTE      (1U << 5)        // CTL: Timer A output trigger: each time-out starts the ADC

// UART0: 115200 baud, 8 data bits, FIFOs on (as in ENCS4110 Experiment 10)
#define CTL_UARTEN     (1U << 0)
#define CTL_TXE        (1U << 8)
#define CTL_RXE        (1U << 9)
#define LCRH_WLEN_8    (0x3U << 5)
#define LCRH_FEN       (1U << 4)
#define FR_TXFF        (1U << 5)        // FR: transmit FIFO full
#define BAUD_IBRD      27               // 50,000,000 / (16 * 115200) = 27.1267
#define BAUD_FBRD      8                // 0.1267 * 64 + 0.5 = 8

// Sampling
#define FS_HZ          500              // Sampling rate. Nyquist frequency: FS_HZ / 2 = 250 Hz
#define FS_LOAD        (SystemCoreClock / FS_HZ - 1)
#define AVG_N          8                // Moving-average length: a power of 2
#define AVG_SHIFT      3                // log2(AVG_N): divide by shifting
#define BUF_SIZE       128              // Samples waiting for the UART: a power of 2

// The profiler from Experiment 1
typedef struct { uint32_t start, last, min, max, count; } profile_t;
volatile profile_t p_isr = { .min = 0xFFFFFFFF };   // The ADC handler, filter included

// Samples on their way from the ADC handler to main()
volatile uint16_t buf_raw[BUF_SIZE];
volatile uint16_t buf_avg[BUF_SIZE];
volatile uint32_t head;                 // Written only by the handler
volatile uint32_t tail;                 // Written only by main()
volatile uint32_t dropped;              // Samples lost because the buffer was full
volatile uint32_t samples;              // Samples taken so far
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


// #region setup
// PE3 as analog input 0, PE1 as the debug pin
void pins_init(void)
{
	SYSCTL->RCGCGPIO |= RCGC_GPIOE;
	while ((SYSCTL->PRGPIO & RCGC_GPIOE) == 0) {}
	GPIOE->AFSEL |= AIN0;               // Not plain GPIO
	GPIOE->DEN   &= ~AIN0;              // Digital input off
	GPIOE->AMSEL |= AIN0;               // Analog on
	GPIOE->DIR   |= D0;
	GPIOE->DEN   |= D0;
}

// ADC0 sequencer 3: one sample of AIN0 each time Timer0 times out
void adc_init(void)
{
	SYSCTL->RCGCADC |= RCGC_ADC0;
	while ((SYSCTL->PRADC & RCGC_ADC0) == 0) {}
	ADC0->ACTSS &= ~SS3;                                        // Off while we set it up
	ADC0->EMUX   = (ADC0->EMUX & ~EMUX_SS3) | EMUX_SS3_TIMER;   // Trigger: a timer
	ADC0->SSMUX3 = 0;                                           // Input: AIN0
	ADC0->SSCTL3 = SSCTL_END0 | SSCTL_IE0;
	ADC0->ISC    = SS3;
	ADC0->IM    |= SS3;                                         // Interrupt to the NVIC
	ADC0->ACTSS |= SS3;
	NVIC_EnableIRQ(ADC0SS3_IRQn);
}

// Timer0A times out FS_HZ times a second; each time-out starts one conversion
void sample_timer_init(void)
{
	SYSCTL->RCGCTIMER |= RCGC_TIMER0;
	while ((SYSCTL->PRTIMER & RCGC_TIMER0) == 0) {}
	TIMER0->CTL   = 0;
	TIMER0->CFG   = CFG_32BIT;
	TIMER0->TAMR  = TAMR_PERIODIC;
	TIMER0->TAILR = FS_LOAD;
	TIMER0->CTL   = CTL_TAEN | CTL_TAOTE;                       // Start, and trigger the ADC
}

void uart_init(void)
{
	SYSCTL->RCGCUART |= RCGC_UART0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOA;
	while ((SYSCTL->PRUART & RCGC_UART0) == 0) {}
	while ((SYSCTL->PRGPIO & RCGC_GPIOA) == 0) {}
	GPIOA->AFSEL |= U0RX | U0TX;
	GPIOA->PCTL   = (GPIOA->PCTL & ~PCTL_PA01_MASK) | PCTL_PA01_UART;
	GPIOA->DEN   |= U0RX | U0TX;
	UART0->CTL  = 0;
	UART0->IBRD = BAUD_IBRD;
	UART0->FBRD = BAUD_FBRD;
	UART0->LCRH = LCRH_WLEN_8 | LCRH_FEN;
	UART0->CC   = 0;                                            // Clocked from the system clock
	UART0->CTL  = CTL_UARTEN | CTL_TXE | CTL_RXE;
}
// #endregion setup


// #region uart
void uart_putc(char c)
{
	while (UART0->FR & FR_TXFF) {}      // Wait for room in the transmit FIFO
	UART0->DR = (uint32_t)c;
}

// A number in decimal, without printf: printf is large and slow
void uart_dec(uint32_t n)
{
	char digits[10];
	int i = 0;
	do { digits[i++] = (char)('0' + n % 10); n /= 10; } while (n);
	while (i) uart_putc(digits[--i]);
}
// #endregion uart


// #region handler
// Runs FS_HZ times a second, right after each conversion: read, filter, queue
void ADC0SS3_Handler(void)
{
	static uint16_t window[AVG_N];      // The last AVG_N samples
	static uint32_t sum;                // Their sum
	static uint32_t idx;                // Where the oldest one is

	PIN_HIGH(D0);
	prof_start(&p_isr);

	uint32_t x = ADC0->SSFIFO3 & 0xFFF; // 12-bit result, 0 to 4095
	ADC0->ISC = SS3;

	// Moving average with a running sum: two additions however long the window is
	sum += x - window[idx];
	window[idx] = (uint16_t)x;
	idx = (idx + 1) & (AVG_N - 1);
	uint32_t avg = sum >> AVG_SHIFT;

	// Queue both for main() to send. If the buffer is full, count the loss.
	uint32_t next = (head + 1) & (BUF_SIZE - 1);
	if (next == tail)
		dropped++;
	else
	{
		buf_raw[head] = (uint16_t)x;
		buf_avg[head] = (uint16_t)avg;
		head = next;
	}
	samples++;

	prof_stop(&p_isr);
	PIN_LOW(D0);
}
// #endregion handler


// #region main
int main(void)
{
	cycles_init();
	pins_init();
	uart_init();
	adc_init();
	sample_timer_init();                // Last: sampling starts now

	while (1)
	{
		// Send every queued sample as one text line: "raw,average\n"
		while (tail != head)
		{
			uart_dec(buf_raw[tail]);
			uart_putc(',');
			uart_dec(buf_avg[tail]);
			uart_putc('\n');
			tail = (tail + 1) & (BUF_SIZE - 1);
		}
	}
}
// #endregion main
// #endregion full
