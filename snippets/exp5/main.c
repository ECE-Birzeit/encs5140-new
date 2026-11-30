// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOA     (1U << 0)        // RCGCGPIO bit for Port A (driver enable)
#define RCGC_GPIOC     (1U << 2)        // RCGCGPIO bit for Port C (PWM pins)
#define RCGC_PWM0      (1U << 0)        // RCGCPWM bit for PWM module 0

// Pins, to the motor driver (DRV8833, TB6612FNG or IBT-2: see the wiring table)
#define PWM_FWD        (1U << 4)        // PC4 = M0PWM6 -> IN1 / AIN1 / RPWM (forward)
#define PWM_REV        (1U << 5)        // PC5 = M0PWM7 -> IN2 / AIN2 / LPWM (reverse)
#define PCTL_PC45_MASK (0xFFU << 16)    // PC4's and PC5's fields in GPIOC->PCTL
#define PCTL_PC45_PWM  (0x44U << 16)    // 4 selects M0PWM6 on PC4 and M0PWM7 on PC5
#define DRV_EN         (1U << 6)        // PA6 -> nSLEEP / STBY and PWMA / R_EN and L_EN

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
// #endregion pwm


// #region motor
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
