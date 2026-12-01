---
title: PWM and Motor Drive
short: PWM and Motor Drive
description: Generate PWM with the TM4C123's PWM module, drive a DC motor in both directions through an H-bridge driver (DRV8833, TB6612FNG or IBT-2), and measure how speed follows duty cycle, where the motor stalls, and how fast it responds.
outline: deep
---

# PWM and Motor Drive

A microcontroller pin gives a few milliamps at 3.3 V; a motor wants hundreds of milliamps at 6 to 12 V. **Power interfacing** bridges that gap: the microcontroller decides, and a driver chip switches the real current. The decision is made with **pulse-width modulation**: switching the motor fully on and off thousands of times a second, and setting the speed by how much of each period it is on.

In this experiment you set up the TM4C123's dedicated PWM module, drive a DC motor in both directions through an H-bridge driver, and measure the motor itself: how speed follows duty cycle, the duty below which it doesn't turn at all, and how quickly it speeds up. These numbers are what the speed controller in Experiment 7 has to work with.

## Objectives

- Configure a PWM generator: its clock, period (frequency) and compare value (duty cycle).
- Drive a DC motor forward and reverse through an H-bridge, and stop it.
- Measure motor speed from its encoder signal on the logic analyzer.
- Find the motor's dead zone and time constant, and see how PWM frequency affects it.

## Background

### PWM

A PWM signal repeats at a fixed **period** $T$ and is high for part of it, $t_\text{on}$. The **duty cycle** is $D = t_\text{on} / T$. A motor's winding is an inductor and its rotor has inertia, so it can't follow the individual pulses: it responds to their average, $D$ times the supply voltage. Doubling the duty cycle roughly doubles the motor's drive voltage, without the driver ever wasting power in a half-on state.

Two numbers describe a PWM output:

- **Frequency** (1 / T). Too low and the motor jerks and whines at an audible pitch; high enough (above about 20 kHz) and it runs smoothly and silently.
- **Resolution**: how finely D can be set. A counter that runs N ticks per period gives N steps. At a fixed clock, a higher frequency means fewer ticks per period, so **frequency and resolution trade against each other**.

### The TM4C123's PWM module

The TM4C123 has two PWM modules, each with four **generators**, and each generator drives two outputs. Each generator has a 16-bit counter that counts down from **LOAD** to 0 and reloads. Two events per period shape the output:

| Event | Action set in `_3_GENA` | Field |
| --- | --- | --- |
| Counter reloads (= LOAD) | Drive the output **high** | `ACTLOAD` = 3 |
| Counter passes comparator A while counting down | Drive the output **low** | `ACTCMPAD` = 2 |

So the output is high from the reload until the counter reaches **CMPA**: $t_\text{on} = \text{LOAD} - \text{CMPA}$ ticks, out of $\text{LOAD} + 1$.

$$
\text{CMPA} = \text{LOAD} - \text{LOAD} \times D, \qquad 0 \le D \le 1
$$

The counter's clock is the system clock divided by `PWMDIV` in the `RCC` register. Here it is divided by 2: 25 MHz, 40 ns per tick.

| Register | Field | Value here | Meaning |
| --- | --- | --- | --- |
| `SYSCTL->RCC` | `USEPWMDIV` (bit 20), `PWMDIV` (bits 19:17) | 1, 0x0 | PWM clock = 50 MHz / 2 = 25 MHz |
| `PWM0->_3_CTL` | `ENABLE` (bit 0), `MODE` (bit 1) | 1, 0 | Generator 3 on, counting down |
| `PWM0->_3_GENA` | `ACTLOAD`, `ACTCMPAD` | 3, 2 | Output A: high at reload, low at comparator A |
| `PWM0->_3_GENB` | `ACTLOAD`, `ACTCMPBD` | 3, 2 | Output B: high at reload, low at comparator B |
| `PWM0->_3_LOAD` | | 25 MHz / f - 1 | The period, shared by both outputs |
| `PWM0->_3_CMPA`, `_3_CMPB` | | $\text{LOAD} - \text{LOAD} \times D$ | The duty cycle of each output |
| `PWM0->ENABLE` | `PWM6EN` (bit 6), `PWM7EN` (bit 7) | one at a time | Send output A to M0PWM6 (PC4), or output B to M0PWM7 (PC5). A disabled output is held low. |

| PWM frequency | LOAD | Steps per period |
| --- | --- | --- |
| 500 Hz | 49,999 | 50,000 |
| 5 kHz | 4,999 | 5,000 |
| 20 kHz | 1,249 | 1,250 |

Two edge cases: 0% would ask for high and low on the same tick, so the program switches both outputs off instead; 100% gives CMPA = 0, which leaves one low tick per period (99.92% at 20 kHz).

### The H-bridge

A motor turns the other way when its voltage is reversed. An **H-bridge** does this with four switches arranged in an H around the motor: closing one diagonal pair drives current one way, the other pair the other way. Three common driver modules work in this lab. Pick the one that fits your motor:

| Driver | Motor supply | Current per motor | Logic input | Best for |
| --- | --- | --- | --- | --- |
| **DRV8833** (TI), two bridges | 2.7 to 10.8 V | 1.5 A RMS, 2 A peak | High above 2 V | Small battery-powered robots, 3 to 9 V motors |
| **TB6612FNG** (Toshiba), two bridges | Up to 15 V (4.5 to 13.5 V recommended) | 1.2 A average, 3.2 A peak | High above $0.7 \times V_\text{CC}$ | Moderate-power projects, most 6 to 12 V gear motors |
| **IBT-2** (two Infineon BTS7960 half bridges), one bridge | 6 to 27 V | 43 A peak | 3.3 to 5 V | Large motors: wheelchairs, e-bikes, wipers |

None of them has a separate speed pin in this wiring. Each bridge has two inputs, and the PWM goes to the input for the direction you want while the other one stays low:

| PC4 (IN1, AIN1, RPWM) | PC5 (IN2, AIN2, LPWM) | Motor |
| --- | --- | --- |
| PWM | Low | Forward, speed set by the duty cycle |
| Low | PWM | Reverse |
| Low | Low | Stopped: the bridge is off (DRV8833: coast; TB6612FNG: stop, outputs high impedance) |
| High | High | Brake on the DRV8833 and TB6612FNG: both motor terminals tied together |

The TM4C123's generator 3 has two outputs, A on PC4 and B on PC5, so one generator drives both inputs. A third pin, PA6, wakes the driver up: the DRV8833's nSLEEP, the TB6612FNG's STBY (and its PWMA, held high so AIN1 and AIN2 do the speed and direction), or the IBT-2's R_EN and L_EN.

### What the motor tells you

- **Dead zone.** Below some duty cycle the motor's static friction wins and it doesn't turn at all. A controller must start above this point.
- **Time constant.** After a step in duty, speed rises like a first-order system: 63% of the way to its final value after one time constant τ. This is how fast the motor can respond, and the control loop in Experiment 7 can't be faster.
- **Speed from the encoder.** The motor's encoder gives a fixed number of pulses per revolution on each channel (its **CPR**, on the motor's label or datasheet). With $f_A$ the frequency of channel A on the analyzer:

$$
\text{RPM} = \frac{f_A \times 60}{\text{CPR}}
$$

Use the CPR at the output shaft, after the gearbox, if your motor's datasheet gives it that way.

## Activity

The program sweeps the motor through 0, 20, 40, 60, 80 and 100% duty, forward then reverse, holding each step for 2 seconds. You measure the speed at each step from the encoder.

::: danger Power the motor from its own supply
Never power the motor from the LaunchPad. Connect a bench supply at the motor's rated voltage to the driver's motor-supply terminal, and connect its ground, the driver's ground and the LaunchPad's GND together. Stay inside your driver's limit: **10.8 V on the DRV8833**, 13.5 V on the TB6612FNG, 27 V on the IBT-2.
:::

### Step 1: Wire it and add the definitions

| Signal | LaunchPad | DRV8833 | TB6612FNG | IBT-2 | Logic analyzer |
| --- | --- | --- | --- | --- | --- |
| Forward PWM | PC4 (M0PWM6) | AIN1 | AIN1 | RPWM | CH0 |
| Reverse PWM | PC5 (M0PWM7) | AIN2 | AIN2 | LPWM | CH2 |
| Driver enable | PA6 | nSLEEP | STBY and PWMA | R_EN and L_EN | |
| Logic supply | 3.3 V or VBUS (5 V) | | VCC to 3.3 V | VCC to VBUS (5 V) | |
| Motor supply | | VM | VM | B+, B- | |
| Motor | | AOUT1, AOUT2 | AO1, AO2 | M+, M- | |
| Encoder channel A | | | | | CH1 |
| Ground | GND | GND | GND | GND | GND |

Module boards print the pin names differently (nSLEEP is often SLP or EEP; some DRV8833 boards call VM "VCC"), so match them against your board's silkscreen. Power the encoder from 3.3 V and GND, and connect the bench supply's ground to the same GND.

<<< @/snippets/exp5/main.c#defines{c}

- `PCTL_PC45_PWM` gives PC4 and PC5 to the PWM module: value 4 selects M0PWM6 and M0PWM7.
- `RCC_USEPWMDIV` and `RCC_PWMDIV_2` set the PWM clock to 25 MHz.
- `GEN_HIGH_AT_LOAD`, `GENA_LOW_AT_CMPA` and `GENB_LOW_AT_CMPB` are the actions from the Background, for both outputs.
- `PWM_HZ` sets the frequency, and `PWM_LOAD` the matching period. It must stay under 65,536 (16 bits).

### Step 2: Add the PWM functions

<<< @/snippets/exp5/main.c#pwm{c}

- `pwm_init()` sets the clock divider before the generator, and configures the generator and both its outputs while it is off.
- `pwm_set()` turns a percentage into a compare value with the formula from the Background and gives it to both outputs. Neither reaches a pin until `motor_set()` enables it.

### Step 3: Add the motor functions and `main`

<<< @/snippets/exp5/main.c#motor{c}

- `motor_init()` sets PA6 high to wake the driver up.
- `motor_set()` puts the truth table into code: it disables both outputs (both inputs low), then enables PC4's output for forward or PC5's for reverse.
- Direction 0, or 0%, leaves both inputs low: the motor stops.

<<< @/snippets/exp5/main.c#main{c}

- The sweep stops the motor for one step between forward and reverse, so the bridge never reverses a spinning motor straight away.

Build, flash, and run. In PulseView, capture CH0, CH1 and CH2 at 4 MHz or more and add the **Timing** decoder on CH1 to read the encoder's period.

**Check:** going forward, CH0 is a 20 kHz square wave (50 µs period) whose high time grows in 20% steps every 2 seconds, and CH2 stays low. In reverse they swap. The motor speeds up with each step, stops, then runs the other way. `duty_pct` and `direction` in the Watch window follow the sweep.

<RecordTable id="sweep" title="Speed against duty cycle (forward)">

| Duty cycle (%) | Encoder A frequency (Hz) | Speed (RPM) |
| --- | --- | --- |
| 20 | | |
| 40 | | |
| 60 | | |
| 80 | | |
| 100 | | |

</RecordTable>

**Then try:** find the dead zone. Change the sweep's step from 20 to 2 (`pct += 2`) and the hold to 500 ms, and note the first duty cycle at which the motor starts turning. For the time constant, capture the moment the duty jumps from 0 to 60%: read the encoder period right after the step and as it settles, and find when the speed reaches 63% of its final value.

<RecordTable id="motor" title="The motor's limits">

| Measurement | Value |
| --- | --- |
| Dead zone: smallest duty cycle that starts the motor (%) | |
| Speed at 100% (RPM) | |
| Time constant τ, 0 to 60% step (ms) | |

</RecordTable>

<Checklist id="activity" title="Activity checklist">

- Does CH0 show a 50 µs period, with the high time stepping up by 20%, while CH2 stays low (and the other way round in reverse)?
- Does the motor turn both ways, and stop in between?
- Did you find the dead zone, and can you explain why it exists?
- Is speed proportional to duty cycle above the dead zone, or not quite?

</Checklist>

::: details More to try (optional)
| Try this | What you'll see |
| --- | --- |
| Set `PWM_HZ` to 500 | A loud whine at 500 Hz, and rougher running at low duty. The PWM now has 50,000 steps instead of 1,250. |
| Set `PWM_HZ` to 5000 | Still audible, but quieter. Most small motors run smoothly from about 20 kHz up. |
| Set `PWM_HZ` to 300 | `PWM_LOAD` no longer fits 16 bits and wraps: the frequency is wrong. The PWM clock divider would have to go up. |
:::

::: details The complete program
<<< @/snippets/exp5/main.c#full{c}
:::

::: details Common problems
| Symptom | Cause and fix |
| --- | --- |
| No signal on PC4 or PC5 | `PCTL` or `AFSEL` for the pin not set. Only one of the two switches at a time, and neither at 0%. |
| The PWM is there, but the motor doesn't turn | PA6 isn't wired, so the driver is asleep (on the TB6612FNG, PWMA must be on PA6 too). Or the motor supply is off, or the grounds aren't connected. |
| The motor runs one way only | PC5 (or PC4) isn't wired, or both PWM pins go to the same input. |
| The frequency is wrong by a factor of 32 | The PWM divider is still at its reset value (/64): `RCC_USEPWMDIV` and `RCC_PWMDIV_2` must be written before the generator starts. |
| The DRV8833 cuts out at full duty or when reversing | It shuts the bridge off above about 2 A. The motor draws too much: use the TB6612FNG or the IBT-2. |
| The TB6612FNG does nothing | Its VCC (logic supply) isn't connected: it needs 3.3 V as well as VM. |
:::

## Task

Make a **speed and direction knob**: a potentiometer whose middle position stops the motor, turned one way runs it forward faster and faster, turned the other way runs it in reverse. A **dead band** around the middle keeps the motor still when the knob is only roughly centred. In Experiment 7 the same knob becomes the speed setpoint.

Wire a potentiometer's ends to 3.3 V and GND, and its wiper to PE3, as in Experiment 2.

### The starter program

Start from this program. It compiles and runs, and reads the knob into `knob`, but the motor never moves: the three TODOs are yours.

<<< @/snippets/exp5/task.c{c}

::: details How the provided part works
- It is the Activity program without the sweep, plus `adc_init()` and `adc_read()`: a software-started conversion on AIN0, as in ENCS4110's ADC experiment.
- The main loop reads the knob every 20 ms. `knob`, `command`, `duty_pct` and `direction` are all in the Watch window.
:::

:::: details What to write: the three TODOs
Each TODO is highlighted in the starter, exactly where its code goes. Write them in order: **1, 2, 3**.

::: details TODO 1: knob to command
- A straight line through (0, -100) and (4095, 100): `command = knob * 200 / 4095 - 100`. Cast `knob` to `int32_t` first, so the arithmetic is signed.
:::

::: details TODO 2: the dead band
- If `command` is between `-DEAD_BAND` and `DEAD_BAND`, set it to 0.
:::

::: details TODO 3: drive the motor
- The direction is 1, -1 or 0 from the sign of `command`; the duty cycle is its size (make it positive). Pass both to `motor_set()`.
:::
::::

Build, flash, and run.

<RecordTable id="task" title="Knob">

| Measurement | Value |
| --- | --- |
| `knob` reading at the centre of the dead band | |
| Dead band width in `knob` units | |
| With `DEAD_BAND` at 0: does the motor creep or buzz near the centre? | |

</RecordTable>

<Checklist id="task" title="Task checklist">

- Does the motor stop near the middle, and run faster the further you turn the knob each way?
- Does the dead band cover the motor's own dead zone from the Activity? Should it?
- What would happen if you reversed a fast motor straight from forward to full reverse?

</Checklist>
