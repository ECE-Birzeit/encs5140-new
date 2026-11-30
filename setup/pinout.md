---
title: "Board Pinout"
short: "Board Pinout"
order: 0
description: "The EK-TM4C123GXL LaunchPad's J1-J4 headers from above and below, what the board already wires to its pins, which pins are free, and which pins each ENCS5140 experiment uses."
---

# Board Pinout

One page to check before you wire anything: where each pin is on the LaunchPad's four headers, what the board already connects to its pins, which pins are free, and which pins every experiment uses. The full details are in TI's [EK-TM4C123GXL user's guide (SPMU296)](https://www.ti.com/lit/ug/spmu296/spmu296.pdf) and the [TM4C123GH6PM datasheet](/datasheets/tm4c123gh6pm.pdf){target="_blank"}.

## The headers

The LaunchPad has four 10-pin headers, J1 to J4, in two pairs along its long edges. With the debug USB connector at the top, **J1** (outer) and **J3** (inner) are on the left, and **J4** (inner) and **J2** (outer) on the right. Pin 1 of every header is at the USB end.

### Top view (component side)

Use this when you look at the board the normal way up, LEDs and buttons facing you.

[![EK-TM4C123GXL J1 to J4 header pinout, top view](/images/pinout/launchpad-top.svg)](/images/pinout/launchpad-top.svg){target="_blank"}

### Bottom view (solder side)

Use this when you wire from underneath, for example with female jumper wires on the header pins below the board. The board is flipped left-to-right: J2 and J4 are now on the left, J3 and J1 on the right.

[![EK-TM4C123GXL J1 to J4 header pinout, bottom view](/images/pinout/launchpad-bottom.svg)](/images/pinout/launchpad-bottom.svg){target="_blank"}

<small>Click a drawing to open it full size, or download the [top view](/images/pinout/launchpad-top.svg){target="_self" download=""} and [bottom view](/images/pinout/launchpad-bottom.svg){target="_self" download=""}. Drawn from SPMU296's BoosterPack connector tables by `python3 scripts/draw-pinout.py`.</small>

## Wired on the board

These pins already connect to something on the LaunchPad. Use them for that part, or check the note before reusing them.

| Part | Pins | Note |
| --- | --- | --- |
| RGB LED (red, blue, green) | PF1, PF2, PF3 | Active high. Also the timer outputs T0CCP1, T1CCP0, T1CCP1. |
| SW1, SW2 | PF4, PF0 | Active **low**: they connect to GND, so enable the pull-ups. PF0 is locked; unlock it first (ENCS4110 [Experiment 6](https://encs4110.birzeit.me/experiments/exp6-gpio-interrupts)). |
| Virtual COM port (UART0) | PA0 (U0Rx), PA1 (U0Tx) | Go to the debugger's USB link, not to the headers (ENCS4110 [Experiment 10](https://encs4110.birzeit.me/experiments/exp10-uart)). |
| JTAG debug | PC0 to PC3 | Not on the headers. Never reconfigure them: the debugger loses the board. |
| USB device connector | PD4, PD5 | Not on the headers; 3.6 V max. |
| R9 and R10 | PB6 = PD0, PB7 = PD1 | Two 0 Ω resistors join these pairs, for compatibility with older BoosterPacks. Use one pin of each pair, or remove the resistor. |

::: danger Never touch PC0 to PC3
They carry JTAG, the connection Keil uses to flash and debug the board. Change Port C only with `|=`, `&= ~`, or masked writes. If the board stops accepting new programs, use **LM Flash Programmer → Other Utilities → Debug Port Unlock** to recover it.
:::

## Free for your circuits

Nothing on the board connects to these, so they're the safest picks for LEDs, buttons, and sensors:

| Port | Free pins on the headers |
| --- | --- |
| A | PA2 to PA7 |
| B | PB0 to PB5 (and PB6, PB7 if PD0, PD1 stay unused) |
| C | PC4 to PC7 |
| D | PD2, PD3, PD6, PD7 (PD7 is locked like PF0) |
| E | PE0 to PE5 |

Free pins with ADC inputs: PE3 (AIN0), PE2 (AIN1), PE1 (AIN2), PE0 (AIN3), PD3 (AIN4), PD2 (AIN5), PE5 (AIN8), PE4 (AIN9), PB4 (AIN10), PB5 (AIN11). PD0 and PD1 are AIN7 and AIN6, minding R9 and R10.

## Pins used in each experiment

| Experiment | Pins | What for |
| --- | --- | --- |
| [1. Measuring Time](/experiments/exp1-measuring-time) | PE1, PE2, PE3 | Debug pins to the logic analyzer's CH0, CH1, CH2 |
| [2. Sampling and a PC Dashboard](/experiments/exp2-sampling) | PE3 (AIN0), PE1, PA0, PA1 | Signal or potentiometer in; debug pin; USB serial to the PC |
| [3. I2C Sensors and Displays](/experiments/exp3-i2c) | PB2 (SCL), PB3 (SDA), PF1 | The I2C bus to the LCD backpack and the LM75B; the alarm LED |
| [4. SPI, DMA and Waveforms](/experiments/exp4-spi-dma) | PA2 (SCK), PA3 (CS), PA5 (SDI) | SSI0 to the MCP4921 DAC |
| [5. PWM and Motor Drive](/experiments/exp5-pwm-motor) | PC4 (M0PWM6), PC5 (M0PWM7), PA6, PE3 | Forward and reverse PWM to the motor driver, driver enable, the speed knob (Task) |

This table grows as experiments are added.
