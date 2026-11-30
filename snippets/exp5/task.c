// Experiment 5 Task: a speed and direction knob.
// Write the three TODOs (highlighted). The rest is the Activity program plus an ADC read: don't change it.
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (driver enable)
#define RCGC_GPIOC     (1U << 2)        // RCGCGPIO bit for Port C (PWM pins)
#define RCGC_PWM0      (1U << 0)        // RCGCPWM bit for PWM module 0
#define RCGC_GPIOE     (1U << 4)        // RCGCGPIO bit for Port E (potentiometer)
#define RCGC_ADC0      (1U << 0)        // RCGCADC bit for ADC0

// Pins, to the motor driver (DRV8833, TB6612FNG or IBT-2: see the wiring table)
#define PWM_FWD        (1U << 4)        // PC4 = M0PWM6 -> IN1 / AIN1 / RPWM (forward)
#define PWM_REV        (1U << 5)        // PC5 = M0PWM7 -> IN2 / AIN2 / LPWM (reverse)
#define PCTL_PC45_MASK (0xFFU << 16)    // PC4's and PC5's fields in GPIOC->PCTL
#define PCTL_PC45_PWM  (0x44U << 16)    // 4 selects M0PWM6 on PC4 and M0PWM7 on PC5
#define DRV_EN         (1U << 6)        // PA6 -> nSLEEP / STBY and PWMA / R_EN and L_EN
#define AIN0           (1U << 3)        // PE3: the potentiometer's wiper

// ADC0 sequencer 3, started by software (as in ENCS4110 Experiment 9)
#define SS3            (1U << 3)
#define EMUX_SS3       (0xFU << 12)
#define SSCTL_END0     (1U << 1)
#define SSCTL_IE0      (1U << 2)

// PWM clock: the system clock divided by 2 (RCC.USEPWMDIV = 1, RCC.PWMDIV = 0x0)
#define RCC_USEPWMDIV  (1U << 20)
#define RCC_PWMDIV_M   (0x7U << 17)
#define RCC_PWMDIV_2   (0x0U << 17)
#define PWM_CLOCK      (SystemCoreClock / 2)          // 25 MHz

// PWM module 0, generator 3, outputs A (M0PWM6) and B (M0PWM7)
#define GEN_ENABLE     (1U << 0)        // _3_CTL: generator on (MODE = 0: count down)
#define GEN_HIGH_AT_LOAD  (0x3U << 2)   // ACTLOAD = 3: drive high when the counter reloads (GENA and GENB)
#define GENA_LOW_AT_CMPA  (0x2U << 6)   // _3_GENA ACTCMPAD = 2: drive A low at comparator A
#define GENB_LOW_AT_CMPB  (0x2U << 10)  // _3_GENB ACTCMPBD = 2: drive B low at comparator B
#define PWM6_EN        (1U << 6)        // ENABLE: output M0PWM6 (PC4) on
#define PWM7_EN        (1U << 7)        // ENABLE: output M0PWM7 (PC5) on

// The experiment's settings
#define PWM_HZ         20000            // PWM frequency. Try 500 and 5000 (More to try)
#define PWM_LOAD       (PWM_CLOCK / PWM_HZ - 1)       // 1,249 at 20 kHz; must fit 16 bits
#define DEAD_BAND      8                // Percent around the centre that counts as "stop"
#define UPDATE_MS      20               // How often the knob is read

volatile uint32_t ms;                   // Milliseconds since reset, from SysTick
volatile uint32_t duty_pct;             // Duty cycle now, 0 to 100
volatile int32_t  direction;            // 1 forward, -1 reverse, 0 stopped
volatile uint32_t knob;                 // Raw reading, 0 to 4095
volatile int32_t  command;              // The knob as a signed speed, -100 to 100
void pwm_init(void)
{
	SYSCTL->RCGCPWM  |= RCGC_PWM0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOC;
	while ((SYSCTL->PRGPIO & RCGC_GPIOC) == 0) {}
	while ((SYSCTL->PRPWM  & RCGC_PWM0)  == 0) {}

	GPIOC->AFSEL |= PWM_FWD | PWM_REV;
	GPIOC->PCTL   = (GPIOC->PCTL & ~PCTL_PC45_MASK) | PCTL_PC45_PWM;
	GPIOC->DEN   |= PWM_FWD | PWM_REV;

	SYSCTL->RCC = (SYSCTL->RCC & ~RCC_PWMDIV_M) | RCC_USEPWMDIV | RCC_PWMDIV_2;

	PWM0->_3_CTL  = 0;                  // Off while we set it up
	PWM0->_3_GENA = GEN_HIGH_AT_LOAD | GENA_LOW_AT_CMPA;
	PWM0->_3_GENB = GEN_HIGH_AT_LOAD | GENB_LOW_AT_CMPB;
	PWM0->_3_LOAD = PWM_LOAD;           // The period: PWM_LOAD + 1 ticks of 40 ns
	PWM0->_3_CMPA = PWM_LOAD;
	PWM0->_3_CMPB = PWM_LOAD;
	PWM0->_3_CTL  = GEN_ENABLE;
}

// Counting down from LOAD, an output is high until the counter reaches its comparator,
// so the high time is LOAD - CMP ticks. Both outputs get the same duty cycle;
// motor_set() decides which of them reaches its pin.
void pwm_set(uint32_t pct)
{
	if (pct > 100) pct = 100;
	duty_pct = pct;
	uint32_t cmp = PWM_LOAD - (PWM_LOAD * pct) / 100;
	PWM0->_3_CMPA = cmp;
	PWM0->_3_CMPB = cmp;
}
void motor_init(void)
{
	SYSCTL->RCGCGPIO |= RCGC_GPIOA;
	while ((SYSCTL->PRGPIO & RCGC_GPIOA) == 0) {}
	GPIOA->DIR  |= DRV_EN;
	GPIOA->DEN  |= DRV_EN;
	GPIOA->DATA |= DRV_EN;              // Wake the driver up (it sleeps while this is low)
}

// The truth table: PWM on IN1 with IN2 low turns one way, PWM on IN2 with IN1 low
// turns the other, both low stops. A disabled PWM output is held low,
// so enabling one output at a time is the whole truth table.
void motor_set(int32_t dir, uint32_t pct)
{
	if (pct == 0) dir = 0;              // 0% would ask for high and low on the same tick
	PWM0->ENABLE &= ~(PWM6_EN | PWM7_EN);   // Both inputs low first
	pwm_set(dir == 0 ? 0 : pct);
	direction = dir;
	if (dir > 0)      PWM0->ENABLE |= PWM6_EN;
	else if (dir < 0) PWM0->ENABLE |= PWM7_EN;
}
void adc_init(void)
{
	SYSCTL->RCGCADC  |= RCGC_ADC0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOE;
	while ((SYSCTL->PRGPIO & RCGC_GPIOE) == 0) {}
	while ((SYSCTL->PRADC  & RCGC_ADC0)  == 0) {}
	GPIOE->AFSEL |= AIN0;
	GPIOE->DEN   &= ~AIN0;
	GPIOE->AMSEL |= AIN0;
	ADC0->ACTSS &= ~SS3;
	ADC0->EMUX  &= ~EMUX_SS3;           // Trigger: software
	ADC0->SSMUX3 = 0;                   // AIN0
	ADC0->SSCTL3 = SSCTL_END0 | SSCTL_IE0;
	ADC0->ACTSS |= SS3;
}

uint32_t adc_read(void)
{
	ADC0->PSSI = SS3;                   // Start a conversion
	while ((ADC0->RIS & SS3) == 0) {}   // Wait for it
	uint32_t value = ADC0->SSFIFO3 & 0xFFF;
	ADC0->ISC = SS3;
	return value;
}

void SysTick_Handler(void) { ms++; }

void delay_ms(uint32_t n)
{
	uint32_t start = ms;
	while (ms - start < n) {}
}

int main(void)
{
	SysTick_Config(SystemCoreClock / 1000);
	pwm_init();
	motor_init();
	adc_init();

	while (1)
	{
		knob = adc_read();

		// TODO 1: turn knob (0 to 4095) into command (-100 to 100): // [!code highlight]
		//         0 is full reverse, 4095 full forward, the middle 0 // [!code highlight]

		// TODO 2: inside the dead band (-DEAD_BAND to DEAD_BAND), set command to 0 // [!code highlight]

		// TODO 3: drive the motor from command: its sign is the direction, // [!code highlight]
		//         its size the duty cycle (call motor_set) // [!code highlight]

		delay_ms(UPDATE_MS);
	}
}
