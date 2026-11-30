// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (direction pins)
#define RCGC_GPIOC     (1U << 2)        // RCGCGPIO bit for Port C (PWM pin)
#define RCGC_PWM0      (1U << 0)        // RCGCPWM bit for PWM module 0

// Pins, to the L298N motor driver
#define PWM_PIN        (1U << 4)        // PC4 = M0PWM6 -> ENA (speed)
#define PCTL_PC4_MASK  (0xFU << 16)     // PC4's field in GPIOC->PCTL
#define PCTL_PC4_PWM   (0x4U << 16)     // 4 selects M0PWM6
#define IN1            (1U << 6)        // PA6 -> IN1 (direction)
#define IN2            (1U << 7)        // PA7 -> IN2 (direction)

// PWM clock: the system clock divided by 2 (RCC.USEPWMDIV = 1, RCC.PWMDIV = 0x0)
#define RCC_USEPWMDIV  (1U << 20)
#define RCC_PWMDIV_M   (0x7U << 17)
#define RCC_PWMDIV_2   (0x0U << 17)
#define PWM_CLOCK      (SystemCoreClock / 2)          // 25 MHz

// PWM module 0, generator 3, output A (M0PWM6)
#define GEN_ENABLE     (1U << 0)        // _3_CTL: generator on (MODE = 0: count down)
#define GENA_HIGH_AT_LOAD (0x3U << 2)   // _3_GENA ACTLOAD = 3: drive high when the counter reloads
#define GENA_LOW_AT_CMPA  (0x2U << 6)   // _3_GENA ACTCMPAD = 2: drive low at comparator A
#define PWM6_EN        (1U << 6)        // ENABLE: output M0PWM6 on

// The experiment's settings
#define PWM_HZ         20000            // PWM frequency. Try 500 and 5000 (More to try)
#define PWM_LOAD       (PWM_CLOCK / PWM_HZ - 1)       // 1,249 at 20 kHz; must fit 16 bits
#define STEP_MS        2000             // How long each duty cycle is held

volatile uint32_t ms;                   // Milliseconds since reset, from SysTick
volatile uint32_t duty_pct;             // Duty cycle now, 0 to 100
volatile int32_t  direction;            // 1 forward, -1 reverse, 0 stopped
// #endregion defines


// #region pwm
void pwm_init(void)
{
	SYSCTL->RCGCPWM  |= RCGC_PWM0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOC;
	while ((SYSCTL->PRGPIO & RCGC_GPIOC) == 0) {}
	while ((SYSCTL->PRPWM  & RCGC_PWM0)  == 0) {}

	GPIOC->AFSEL |= PWM_PIN;
	GPIOC->PCTL   = (GPIOC->PCTL & ~PCTL_PC4_MASK) | PCTL_PC4_PWM;
	GPIOC->DEN   |= PWM_PIN;

	SYSCTL->RCC = (SYSCTL->RCC & ~RCC_PWMDIV_M) | RCC_USEPWMDIV | RCC_PWMDIV_2;

	PWM0->_3_CTL  = 0;                  // Off while we set it up
	PWM0->_3_GENA = GENA_HIGH_AT_LOAD | GENA_LOW_AT_CMPA;
	PWM0->_3_LOAD = PWM_LOAD;           // The period: PWM_LOAD + 1 ticks of 40 ns
	PWM0->_3_CMPA = PWM_LOAD;
	PWM0->_3_CTL  = GEN_ENABLE;
}

// Counting down from LOAD, the output is high until the counter reaches CMPA,
// so the high time is LOAD - CMPA ticks. 0% switches the output off instead,
// because CMPA = LOAD would ask for high and low on the same tick.
void pwm_set(uint32_t pct)
{
	if (pct > 100) pct = 100;
	duty_pct = pct;
	if (pct == 0)
	{
		PWM0->ENABLE &= ~PWM6_EN;       // Output held low
		return;
	}
	PWM0->_3_CMPA = PWM_LOAD - (PWM_LOAD * pct) / 100;
	PWM0->ENABLE |= PWM6_EN;
}
// #endregion pwm


// #region motor
void motor_init(void)
{
	SYSCTL->RCGCGPIO |= RCGC_GPIOA;
	while ((SYSCTL->PRGPIO & RCGC_GPIOA) == 0) {}
	GPIOA->DIR |= IN1 | IN2;
	GPIOA->DEN |= IN1 | IN2;
	GPIOA->DATA &= ~(IN1 | IN2);        // Both low: the motor coasts
}

// The L298N's truth table: IN1 high and IN2 low turns one way, the opposite turns the other,
// both equal stops. ENA (the PWM) sets how much of each period the bridge is on.
void motor_set(int32_t dir, uint32_t pct)
{
	uint32_t pins = (dir > 0) ? IN1 : (dir < 0) ? IN2 : 0;
	GPIOA->DATA = (GPIOA->DATA & ~(IN1 | IN2)) | pins;
	direction = dir;
	pwm_set(dir == 0 ? 0 : pct);
}
// #endregion motor


// #region main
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

	while (1)
	{
		// Forward, then reverse: 0, 20, 40, 60, 80, 100%, each held for STEP_MS
		for (int32_t dir = 1; dir >= -1; dir -= 2)
		{
			for (uint32_t pct = 0; pct <= 100; pct += 20)
			{
				motor_set(dir, pct);
				delay_ms(STEP_MS);
			}
			motor_set(0, 0);            // Stop before turning the other way
			delay_ms(STEP_MS);
		}
	}
}
// #endregion main
// #endregion full
