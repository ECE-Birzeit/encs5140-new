// #region full
// #region defines
#include "TM4C123.h"

// Clocks
#define RCGC_GPIOB       (1U << 1)      // RCGCGPIO bit for Port B (I2C0 pins)
#define RCGC_I2C0        (1U << 0)      // RCGCI2C bit for I2C0

// I2C0's pins
#define I2C0SCL          (1U << 2)      // PB2
#define I2C0SDA          (1U << 3)      // PB3
#define PCTL_PB23_MASK   (0xFFU << 8)   // PB2's and PB3's fields in GPIOB->PCTL: bits 15:8
#define PCTL_PB23_I2C0   (0x33U << 8)   // 3 selects I2C0SCL and I2C0SDA

// I2C0 master registers
#define MCR_MFE          (1U << 4)      // MCR: master function enable
#define TPR_100KHZ       24             // MTPR: 50 MHz / (2 * (6 + 4) * (24 + 1)) = 100 kHz
#define TPR_FAST         6              // MTPR: 50 MHz / (2 * (6 + 4) * (6 + 1)) = 357 kHz
#define I2C_TPR          TPR_100KHZ     // The bus speed in use: change it in More to try
#define MCS_RUN          (1U << 0)      // MCS written: send or receive one byte
#define MCS_START        (1U << 1)      // MCS written: START (or repeated START) first
#define MCS_STOP         (1U << 2)      // MCS written: STOP after
#define MCS_ACK          (1U << 3)      // MCS written: ACK the byte received (more to come)
#define MCS_BUSY         (1U << 0)      // MCS read: transfer in progress
#define MCS_ERROR        (1U << 1)      // MCS read: no ACK, or lost the bus

// The devices on the bus (7-bit addresses)
#define LCD_ADDR         0x27           // PCF8574 LCD backpack: 0x27, or 0x3F on some boards
#define LM75_ADDR        0x48           // LM75B temperature sensor, address pins A2-A0 at GND
#define LM75_TEMP        0x00           // LM75B register 0: temperature

// The LCD backpack: what each bit of the PCF8574 drives
#define LCD_RS           (1U << 0)      // P0: 0 = command, 1 = character
#define LCD_EN           (1U << 2)      // P2: enable, the LCD latches on its falling edge
#define LCD_BL           (1U << 3)      // P3: backlight. P4 to P7: D4 to D7

// The profiler from Experiment 1
typedef struct { uint32_t start, last, min, max, count; } profile_t;
volatile profile_t p_read = { .min = 0xFFFFFFFF };   // One temperature read
volatile profile_t p_lcd  = { .min = 0xFFFFFFFF };   // Writing one LCD line

// Results, for the Watch window
volatile uint8_t  found[16];            // Addresses that answered the scan
volatile uint32_t found_count;
volatile int16_t  temp_raw;             // The LM75B's two bytes, as one signed number
volatile int32_t  temp_tenths;          // The temperature in tenths of a degree: 235 = 23.5 C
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


// #region i2c
void i2c_init(void)
{
	SYSCTL->RCGCI2C  |= RCGC_I2C0;
	SYSCTL->RCGCGPIO |= RCGC_GPIOB;
	while ((SYSCTL->PRGPIO & RCGC_GPIOB) == 0) {}
	while ((SYSCTL->PRI2C  & RCGC_I2C0)  == 0) {}

	GPIOB->AFSEL |= I2C0SCL | I2C0SDA;                                // Driven by a peripheral...
	GPIOB->PCTL   = (GPIOB->PCTL & ~PCTL_PB23_MASK) | PCTL_PB23_I2C0; // ...I2C0
	GPIOB->ODR   |= I2C0SDA;                                          // SDA open drain (not SCL)
	GPIOB->DEN   |= I2C0SCL | I2C0SDA;

	I2C0->MCR  = MCR_MFE;               // I2C0 is a master
	I2C0->MTPR = I2C_TPR;               // SCL speed
}

// Start one step of a transfer and wait for it. Returns 0 on ACK, -1 on no ACK.
int i2c_run(uint32_t command)
{
	I2C0->MCS = command;
	while ((I2C0->MCS & MCS_BUSY) == 0) {}   // BUSY rises a few cycles after the write...
	while (I2C0->MCS & MCS_BUSY) {}          // ...and falls when the byte is done
	return (I2C0->MCS & MCS_ERROR) ? -1 : 0;
}

// Write one byte to a device: START, address + W, data, STOP
int i2c_write(uint8_t addr, uint8_t data)
{
	I2C0->MSA = (uint32_t)addr << 1;         // Address in bits 7:1, bit 0 = 0: write
	I2C0->MDR = data;
	return i2c_run(MCS_START | MCS_RUN | MCS_STOP);
}

// Read a 2-byte register: START, address + W, register number,
// repeated START, address + R, byte (ACK), byte (no ACK), STOP
int i2c_read_reg16(uint8_t addr, uint8_t reg, uint16_t *value)
{
	I2C0->MSA = (uint32_t)addr << 1;         // Write: which register
	I2C0->MDR = reg;
	if (i2c_run(MCS_START | MCS_RUN) < 0)
	{
		I2C0->MCS = MCS_STOP;                // Nobody answered: release the bus
		return -1;
	}

	I2C0->MSA = ((uint32_t)addr << 1) | 1;   // Read: bit 0 = 1
	if (i2c_run(MCS_START | MCS_RUN | MCS_ACK) < 0)   // Repeated START, first byte, ACK it
	{
		I2C0->MCS = MCS_STOP;
		return -1;
	}
	uint32_t high = I2C0->MDR;
	i2c_run(MCS_RUN | MCS_STOP);             // Second byte, no ACK (the last one), STOP
	*value = (uint16_t)((high << 8) | I2C0->MDR);
	return 0;
}

// Is anyone at this address? A one-byte read: START, address + R, byte (no ACK), STOP.
// A read is harmless to any device; a write could change its settings.
int i2c_probe(uint8_t addr)
{
	I2C0->MSA = ((uint32_t)addr << 1) | 1;
	return i2c_run(MCS_START | MCS_RUN | MCS_STOP);
}
// #endregion i2c


// #region lcd
// A 1 ms clock from SysTick, for the LCD's delays
volatile uint32_t ms;
void SysTick_Handler(void) { ms++; }

void delay_ms(uint32_t n)
{
	uint32_t start = ms;
	while (ms - start < n) {}
}

// One nibble on D7-D4 with an enable pulse: three bytes to the backpack
void lcd_nibble(uint8_t nibble, uint8_t rs)
{
	uint8_t out = (uint8_t)((nibble << 4) | rs | LCD_BL);
	i2c_write(LCD_ADDR, out);                // Data and RS settle, E low
	i2c_write(LCD_ADDR, out | LCD_EN);       // E high
	i2c_write(LCD_ADDR, out);                // E low: the LCD latches the nibble
}

void lcd_command(uint8_t cmd)
{
	lcd_nibble(cmd >> 4, 0);
	lcd_nibble(cmd & 0x0F, 0);
	if (cmd <= 0x02) delay_ms(2);            // Clear and Home take 1.6 ms
}

void lcd_data(char ch)
{
	lcd_nibble((uint8_t)ch >> 4, LCD_RS);
	lcd_nibble((uint8_t)ch & 0x0F, LCD_RS);
}

void lcd_init(void)
{
	delay_ms(50);                            // Power-up
	lcd_nibble(0x03, 0); delay_ms(5);        // The HD44780's 4-bit start-up sequence
	lcd_nibble(0x03, 0); delay_ms(1);
	lcd_nibble(0x03, 0); delay_ms(1);
	lcd_nibble(0x02, 0); delay_ms(1);
	lcd_command(0x28);                       // 4-bit, 2 lines, 5x8 dots
	lcd_command(0x0C);                       // Display on, cursor off
	lcd_command(0x06);                       // Cursor moves right
	lcd_command(0x01);                       // Clear
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
	lcd_command((uint8_t)((row == 0 ? 0x80 : 0xC0) + col));
}

void lcd_print(const char *s)
{
	while (*s) lcd_data(*s++);
}

void lcd_hex2(uint8_t v)                     // Two hex digits, for addresses
{
	const char *hex = "0123456789ABCDEF";
	lcd_data(hex[v >> 4]);
	lcd_data(hex[v & 0x0F]);
}

void lcd_tenths(int32_t t)                   // 235 -> "23.5", -45 -> "-4.5"
{
	if (t < 0) { lcd_data('-'); t = -t; }
	char digits[10];
	int i = 0;
	uint32_t whole = (uint32_t)t / 10;
	do { digits[i++] = (char)('0' + whole % 10); whole /= 10; } while (whole);
	while (i) lcd_data(digits[--i]);
	lcd_data('.');
	lcd_data((char)('0' + t % 10));
}
// #endregion lcd


// #region sensor
// Try every address and remember the ones that answer
void i2c_scan(void)
{
	found_count = 0;
	for (uint8_t addr = 0x08; addr < 0x78; addr++)   // 0x00-0x07 and 0x78-0x7F are reserved
		if (i2c_probe(addr) == 0 && found_count < 16)
			found[found_count++] = addr;
}

// The LM75B sends its temperature as 11 bits in the top of two bytes, in 0.125 C steps.
// Shifting the signed 16-bit value right by 5 keeps the sign: the result is in eighths of a degree.
int lm75_read_tenths(int32_t *tenths)
{
	uint16_t value;
	if (i2c_read_reg16(LM75_ADDR, LM75_TEMP, &value) < 0)
		return -1;
	temp_raw = (int16_t)value;
	int32_t eighths = temp_raw >> 5;
	*tenths = eighths * 10 / 8;
	return 0;
}
// #endregion sensor


// #region main
int main(void)
{
	SysTick_Config(SystemCoreClock / 1000);  // 1 ms ticks for delay_ms
	cycles_init();
	i2c_init();
	lcd_init();

	// Who is on the bus? Show the addresses on line 1 for two seconds.
	i2c_scan();
	lcd_set_cursor(0, 0);
	lcd_print("I2C:");
	for (uint32_t i = 0; i < found_count && i < 4; i++)
	{
		lcd_data(' ');
		lcd_hex2(found[i]);
	}
	delay_ms(2000);
	lcd_command(0x01);

	while (1)
	{
		int32_t t;
		prof_start(&p_read);
		int ok = lm75_read_tenths(&t);
		prof_stop(&p_read);
		if (ok == 0) temp_tenths = t;

		prof_start(&p_lcd);                  // How long does one LCD line take?
		lcd_set_cursor(0, 0);
		if (ok == 0)
		{
			lcd_print("Temp ");
			lcd_tenths(temp_tenths);
			lcd_print(" C    ");
		}
		else
			lcd_print("No LM75B   ");
		prof_stop(&p_lcd);

		delay_ms(500);
	}
}
// #endregion main
// #endregion full
