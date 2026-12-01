---
title: I2C Sensors and Displays
short: I2C Sensors and Displays
description: Drive the TM4C123's I2C master at register level, scan the bus, read an LM75B temperature sensor with a repeated start, show it on an I2C LCD, and measure what each bus transaction costs in time.
outline: deep
---

# I2C Sensors and Displays

I2C connects a microcontroller to many chips over just two wires: sensors, displays, memories, port expanders. It is convenient, and it is **slow**. In this experiment you drive the TM4C123's I2C module at register level (the bus transactions the Arduino library hid in the old lab), read a temperature sensor, show the result on an LCD, and measure how long each of those jobs takes. One of the numbers will surprise you, and it shapes how we schedule the motor station later.

## Objectives

- Set up the TM4C123's I2C module as a bus master and choose the bus speed.
- Find every device on the bus with an address scan.
- Read a two-byte sensor register using a repeated start.
- Drive an HD44780 LCD through a PCF8574 I2C backpack.
- Measure the time of a sensor read and of an LCD update, at two bus speeds, and compare them with the bit count.

## Background

### The I2C bus

I2C uses two lines shared by every device: **SCL**, the clock, driven by the master, and **SDA**, the data. Both are **open drain**: a device can only pull a line low, and pull-up resistors bring it back high. That is what lets many devices share two wires safely. Most breakout boards, the LCD backpack included, carry their own pull-ups.

Every device has a 7-bit **address**. A transfer is a sequence of 9-bit slots: 8 bits from the sender, then one **ACK** bit from the receiver, who pulls SDA low to say "got it".

| Event | Who drives SDA | Meaning |
| --- | --- | --- |
| START | Master | SDA falls while SCL is high: a transfer begins |
| Address + R/W | Master | 7 address bits, then 0 = write or 1 = read |
| ACK | The addressed device | Low: "I'm here". High (no ACK): nobody has that address |
| Data byte | Writer | 8 bits, most significant first |
| ACK | Reader | Low: "send more". The master leaves it high after the last byte it wants |
| Repeated START | Master | A new START without a STOP: change direction, keep the bus |
| STOP | Master | SDA rises while SCL is high: the bus is free |

### Reading a register: the repeated start

Sensors keep their data in numbered **registers**. To read one, the master first **writes** the register number, then turns around and **reads**, without releasing the bus in between:

| Step | On the bus |
| --- | --- |
| 1 | START, address + W, ACK, register number, ACK |
| 2 | Repeated START, address + R, ACK |
| 3 | First data byte, master ACKs |
| 4 | Second data byte, master does not ACK, STOP |

### The TM4C123 I2C master

The I2C module runs the bus for you, one byte at a time. You load the address and data, write a command to `MCS`, and wait until it reports the byte done.

| Register | What it holds |
| --- | --- |
| `MCR` | `MFE` (bit 4) = 1: act as a master |
| `MTPR` | The bus speed: $\text{SCL} = \dfrac{50\ \text{MHz}}{2 \times (6 + 4) \times (\text{TPR} + 1)}$. TPR = 24 gives 100 kHz; TPR = 6 gives 357 kHz, the fastest standard-friendly setting below 400 kHz |
| `MSA` | The device address in bits 7:1, and R/W in bit 0 |
| `MDR` | The byte to send, or the byte received |
| `MCS`, written | The command: `RUN` (bit 0), `START` (bit 1), `STOP` (bit 2), `ACK` (bit 3) |
| `MCS`, read | The status: `BUSY` (bit 0), `ERROR` (bit 1, no ACK or lost bus) |

The commands this experiment uses:

| `MCS` written | Does |
| --- | --- |
| `START \| RUN \| STOP` | A whole one-byte transfer: send one byte, or (with R in `MSA`) receive one |
| `START \| RUN` | START, address, first byte, and keep the bus |
| `START \| RUN \| ACK` | Repeated START in read direction, receive a byte and ACK it |
| `RUN \| STOP` | Receive the last byte without ACK, then STOP |

### The LM75B temperature sensor

The LM75B keeps the temperature in register 0 as two bytes. The top 11 bits are a signed number in steps of 0.125 °C:

| Bytes read | Signed 16-bit value | Shifted right by 5 | Temperature |
| --- | --- | --- | --- |
| `0x19 0x00` | 6400 | 200 eighths | 25.0 °C |
| `0x19 0x20` | 6432 | 201 eighths | 25.125 °C |
| `0xFF 0xE0` | -32 | -1 eighth | -0.125 °C |

Shifting the **signed** value keeps the sign. Multiply by 10 and divide by 8 to get tenths of a degree, which we print as `25.1` without any floating point. Its address is 0x48 when its three address pins are tied low, as on most modules.

### The LCD over I2C

An HD44780 character LCD needs at least six wires. A **PCF8574 backpack** reduces that to the two I2C lines: each byte you write to it sets its eight output pins, which drive the LCD.

| PCF8574 pin | LCD signal |
| --- | --- |
| P0 | RS: 0 = command, 1 = character |
| P2 | E: the LCD reads its data lines on E's falling edge |
| P3 | Backlight |
| P4 to P7 | D4 to D7: the LCD runs in 4-bit mode |

Sending one character takes two 4-bit halves, and each half needs three I2C bytes (data ready, E high, E low): **six bus transfers per character**.

### Predicting the bus time

Count the bits, including the START, STOP and ACK slots, and divide by the bus speed:

| Job | Bits on the bus | At 100 kHz | At 357 kHz |
| --- | --- | --- | --- |
| One LM75B read | about 48 | about 0.5 ms | about 0.13 ms |
| One LCD character | about 120 | about 1.2 ms | about 0.34 ms |
| One LCD line (cursor + 16 characters) | about 2040 | about 20 ms | about 6 ms |

These are lower limits: the software between bytes adds time. You will measure the real numbers. Note the last row: updating one LCD line takes about 40 times as long as reading the sensor.

## Activity

The program scans the bus and shows the addresses it finds, then reads the LM75B twice a second and shows the temperature on the LCD, timing both jobs.

::: warning Wiring the two modules
The LCD backpack needs **5 V**: power it from the LaunchPad's **VBUS** pin. Its pull-ups then hold SDA and SCL at 5 V, which PB2 and PB3 tolerate as I2C inputs. Power the LM75B from **3.3 V**. Both modules share SDA, SCL and GND.
:::

### Step 1: Wire the bus and add the definitions

| Signal | LaunchPad | LCD backpack | LM75B module | Logic analyzer |
| --- | --- | --- | --- | --- |
| SCL | PB2 | SCL | SCL | CH0 |
| SDA | PB3 | SDA | SDA | CH1 |
| Power | VBUS (5 V), 3.3 V | VCC to VBUS | VCC to 3.3 V | |
| Ground | GND | GND | GND | GND |

<<< @/snippets/exp3/main.c#defines{c}

- `I2C_TPR` picks the bus speed from the two values worked out from the `MTPR` formula.
- `MCS_*` name the command bits you write and the status bits you read: the same register, two meanings.
- `LCD_ADDR` is 0x27 on most backpacks and 0x3F on some. The scan in Step 4 tells you which you have.
- `p_read` and `p_lcd` are two profiles, one per job.

### Step 2: Add the profiler and the I2C functions

<<< @/snippets/exp3/main.c#profiler{c}

<<< @/snippets/exp3/main.c#i2c{c}

- `i2c_init()` gives PB2 and PB3 to I2C0 and makes **only SDA** open drain: the module drives SCL itself.
- `i2c_run()` writes a command and waits for it. `BUSY` takes a few cycles to rise, so it waits for the rise first, then the fall.
- `i2c_read_reg16()` is the repeated-start sequence from the Background: write the register number, keep the bus, read two bytes, ACK the first, not the second.
- `i2c_probe()` is a one-byte read. Reading never changes a device's settings, so it is the safe way to knock on every address.

### Step 3: Add the LCD functions

<<< @/snippets/exp3/main.c#lcd{c}

- SysTick counts milliseconds for `delay_ms()`, which the LCD's start-up sequence needs.
- `lcd_nibble()` sends one half-character as three I2C bytes, toggling E. Everything else builds on it.
- `lcd_tenths()` prints 235 as `23.5`: integer arithmetic only.

### Step 4: Read the sensor and write `main`

<<< @/snippets/exp3/main.c#sensor{c}

<<< @/snippets/exp3/main.c#main{c}

- The scan runs once at start-up and shows up to four addresses on the LCD for two seconds.
- In the loop, `p_read` times only the sensor read, and `p_lcd` times only the LCD update.
- The text ends with spaces so a shorter number fully replaces a longer one.

Build, flash, and run. In PulseView, add the **I2C** protocol decoder on CH0 (SCL) and CH1 (SDA): it labels every address, data byte, ACK and NACK.

**Check:** the LCD first shows `I2C: 27 48` (or `3F 48`), then `Temp 24.5 C` or similar. Hold the sensor between your fingers and the temperature rises within a few seconds. In PulseView, one read shows `Write 0x48`, `0x00`, a repeated start, `Read 0x48` and two data bytes, the last one with NACK.

**Then try:** set `I2C_TPR` to `TPR_FAST`, rebuild, and fill in the second column.

<RecordTable id="activity" title="Bus timing">

| Measurement | 100 kHz | 357 kHz |
| --- | --- | --- |
| `p_read.min`, one sensor read (µs) | | |
| `p_lcd.min`, one LCD line (ms) | | |
| SCL period on the analyzer (µs) | | |
| Measured vs predicted read time | | |

</RecordTable>

<Checklist id="activity" title="Activity checklist">

- Did the scan find both devices, and do you know your LCD's address?
- Does the temperature change when you warm the sensor?
- Can you point to the repeated start and the final NACK in the PulseView decode?
- How many sensor reads could you do in the time of one LCD line update?

</Checklist>

::: details More to try (optional)
| Try this | What you'll see |
| --- | --- |
| Unplug the LM75B while it runs | The LCD shows `No LM75B`: the address byte gets no ACK and `i2c_read_reg16()` returns -1. On the analyzer, the transfer stops after the address. |
| Change `LM75_ADDR` to 0x49 | The same: nobody answers at 0x49. |
| Comment out `lcd_command(0x01)` after the scan and write a shorter line | Old characters stay on the screen: why every line is padded with spaces. |
| Time `lcd_command(0x01)` with a profile | Clear is slower than writing a full line of spaces: it adds a 2 ms wait on top of its I2C bytes. |
:::

::: details The complete program
<<< @/snippets/exp3/main.c#full{c}
:::

::: details Common problems
| Symptom | Cause and fix |
| --- | --- |
| The scan finds nothing | SDA and SCL swapped, no common ground, or no pull-ups (if neither module has them, add 4.7 kΩ from each line to 3.3 V). |
| The program hangs in `i2c_run()` | The I2C module isn't clocked or the pins aren't set: check `RCGCI2C`, `AFSEL` and `PCTL` for PB2 and PB3. |
| The LCD lights but shows nothing, or only blocks | Turn the contrast potentiometer on the back of the backpack. |
| The LCD shows nothing at all, but the scan finds it | `LCD_ADDR` doesn't match the address the scan found. |
| The temperature reads 0.0 or -0.1 constantly | The two bytes are combined in the wrong order, or the shift is on an unsigned value. |
:::

## Task

Turn the program into a small **temperature station**: the temperature on line 1, the highest seen on line 2, and an **alarm** on the red LED with **hysteresis**. Along the way you write `lcd_status()`, a one-call line update the rest of the semester reuses for live values.

### Hysteresis

An alarm that turns on above 30.0 °C and off below 30.0 °C **chatters**: sensor noise near the threshold flips it on and off every reading. Hysteresis uses two thresholds instead: the alarm turns on above `ALARM_ON` and turns off only below the lower `ALARM_OFF`. Small noise can no longer cross both.

| Alarm now | Temperature | Alarm next |
| --- | --- | --- |
| Off | Above `ALARM_ON` | On |
| On | Below `ALARM_OFF` | Off |
| Either | Between the two | Unchanged |

### The starter program

Start from this program. It compiles and runs and reads the sensor, but the LCD stays blank: the three TODOs are yours. Set `ALARM_ON` about 1.5 °C above your room's temperature first, so a finger on the sensor trips it.

<<< @/snippets/exp3/task.c{c}

::: details How the provided part works
- It is the Activity program without the scan. `lcd_data()` now counts columns in `lcd_col`, and `lcd_set_cursor()` sets it, so `lcd_status()` knows how many spaces to add.
- `max_tenths` keeps the highest temperature seen; `alarm` is the alarm state, read in the Watch window.
- `p_lcd` times both LCD lines together.
:::

:::: details What to write: the three TODOs
Each TODO is highlighted in the starter, exactly where its code goes. Write them in order: **1, 2, 3**.

::: details TODO 1: one whole line (`lcd_status()`)
- `lcd_set_cursor(row, 0)`, then `lcd_print(label)`, `lcd_tenths(tenths)` and `lcd_print(unit)`.
- Then a `while` loop that writes `' '` until `lcd_col` reaches `LCD_COLS`.
:::

::: details TODO 2: the alarm (the main loop)
- Two `if`s, straight from the table above: off and above `ALARM_ON` turns it on; on and below `ALARM_OFF` turns it off.
:::

::: details TODO 3: line 2 and the LED (the main loop)
- One `lcd_status()` call on row 1: the label is `alarm ? "HOT! " : "Max  "`, the value is `max_tenths`.
- Set or clear `RED_LED` in `GPIOF->DATA` to match `alarm`, changing only that pin.
:::
::::

Build, flash, and run. Warm the sensor until the alarm trips, then let go and watch it clear.

<RecordTable id="task" title="Temperature station">

| Measurement | Value |
| --- | --- |
| `p_lcd.min`, both lines (ms) | |
| Temperature when the alarm turned on, and when it turned off | |
| With `ALARM_OFF` set equal to `ALARM_ON`: does the LED flicker near the threshold? | |

</RecordTable>

<Checklist id="task" title="Task checklist">

- Does line 1 show the temperature and line 2 the maximum, with no leftover characters?
- Does the alarm turn on above `ALARM_ON` and stay on until the temperature falls below `ALARM_OFF`?
- What did you see with no hysteresis?
- `p_lcd` is the slowest job so far. What would happen to Experiment 2's 1 kHz sampling if the LCD update ran inside its interrupt?

</Checklist>
