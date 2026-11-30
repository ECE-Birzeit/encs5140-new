---
title: Periodic Sampling and a PC Dashboard
short: Sampling and a PC Dashboard
description: Sample a signal at a fixed rate with a timer-triggered ADC, see aliasing when the rate is too low, filter in a fixed time budget, and stream the data to a live plot on the PC.
outline: deep
---

# Periodic Sampling and a PC Dashboard

Data acquisition is the most common real-time job: measure something at a **fixed rate**, process each sample before the next one arrives, and pass the results on. In this experiment the LaunchPad samples a signal 500 times a second, filters it inside the ADC interrupt, and streams both traces to a live plot on the PC. Then you break it on purpose: sample too slowly and watch a signal turn into a different one, send too much and watch the link drop data.

This builds on two things you know: the ADC from ENCS4110, and the profiler from [Experiment 1](./exp1-measuring-time), which now measures the filter.

## Objectives

- Start ADC conversions from a timer, so samples are evenly spaced without the CPU's help.
- Predict and observe aliasing when a signal is sampled below twice its frequency.
- Write a moving-average filter that costs the same time however long it is, and measure that time.
- Pass samples from an interrupt to `main` through a buffer, and stream them to a PC plot within the UART's budget.

## Background

### Sampling at a fixed rate

A sampled signal is only meaningful if the samples are evenly spaced: every calculation that follows (filters, frequencies, controllers) assumes the time between samples is exactly 1 / f<sub>s</sub>. Starting each conversion from software inside a loop gives uneven spacing, because the loop's time varies. Instead, a **timer starts every conversion in hardware**:

- Timer0A runs in periodic mode with `TAILR = SystemCoreClock / FS_HZ - 1`, and its `TAOTE` bit makes every time-out a trigger for the ADC. No timer interrupt is needed.
- The ADC's `EMUX` register selects that trigger for sample sequencer 3 (value `0x5`: timer).
- When the conversion is done, the sequencer raises an interrupt, and the handler reads the result.

The jitter of the sampling instants is now the jitter of a hardware timer: effectively zero. The handler's own latency (Experiment 1) only decides how soon the sample is processed, not when it was taken.

| Register | Field | Value | Meaning |
| --- | --- | --- | --- |
| `TIMER0->CTL` | `TAOTE` (bit 5) | 1 | Each Timer A time-out triggers the ADC |
| `ADC0->EMUX` | `EM3` (bits 15:12) | `0x5` | Sequencer 3 starts on a timer trigger |
| `ADC0->SSMUX3` | `MUX0` | 0 | Sample AIN0 (PE3) |
| `ADC0->SSCTL3` | `END0`, `IE0` | 1, 1 | One sample, then interrupt |

### Aliasing

The **sampling theorem** says a signal can be rebuilt from its samples only if the sampling rate is more than twice its highest frequency: f<sub>s</sub> > 2 f<sub>max</sub>. Half the sampling rate, f<sub>s</sub> / 2, is the **Nyquist frequency**.

A frequency above the Nyquist frequency does not disappear: it **folds back** and shows up as a lower one, an **alias**. A sine of frequency f, sampled at f<sub>s</sub>, looks exactly like a sine of

> f<sub>alias</sub> = | f - k · f<sub>s</sub> |, for the whole number k that makes it smallest.

At f<sub>s</sub> = 500 Hz, a 450 Hz input gives the same samples as a 50 Hz one. Once sampled, no software can tell them apart. That is why real systems put an analog low-pass filter **before** the ADC.

### A moving average in constant time

A moving average of the last N samples smooths noise:

> y[n] = (x[n] + x[n-1] + … + x[n-N+1]) / N

Adding N numbers every sample costs time that grows with N. A **running sum** does it in constant time: add the new sample, subtract the one that just left the window, and keep the window in a circular array.

```c
sum += x - window[idx];      // new sample in, oldest out
window[idx] = x;
idx = (idx + 1) & (N - 1);   // wrap around (N is a power of 2)
y = sum >> SHIFT;            // divide by N = 2^SHIFT with a shift
```

With N a power of 2, the division is a shift and the wrap-around is a mask. A moving average also has a quirk worth seeing: it cancels a sine whose period fits exactly into the window, at f<sub>s</sub> / N and its multiples.

### From the interrupt to `main`: a circular buffer

The UART is slow: one character takes 87 µs at 115200 baud. Sending from inside the ADC handler would make the handler longer than the sampling period (the lesson of Experiment 1). So the work is split:

- The **handler** (the producer) puts each result into a circular buffer and moves `head`.
- **`main`** (the consumer) takes results out at `tail` and sends them, as fast as the UART allows.

Only the handler writes `head`, and only `main` writes `tail`, so no locking is needed. If the buffer fills, the handler counts the sample in `dropped` instead of overwriting one `main` hasn't sent.

### The UART's budget

At 115200 baud with 8 data bits, a start bit and a stop bit, the link carries **11,520 characters a second**. Each line here, like `2051,2047\n`, is up to 10 characters:

| Sampling rate | Characters per second | Share of the link |
| --- | --- | --- |
| 500 Hz | about 5,000 | about 43% |
| 1000 Hz | about 10,000 | about 87% |
| 2000 Hz | about 20,000 | more than the link can carry |

Every real-time link has a budget like this. The ADC can sample far faster than the UART can report.

## Activity

The LaunchPad samples a signal-generator sine at 500 Hz, computes an 8-sample moving average in the ADC interrupt, and streams both to a live plot on the PC.

::: info Setting up
Use a new Keil project as in Experiment 1. On the PC, install Python 3, then the two libraries the plotter needs: `pip install pyserial matplotlib`. To use LabVIEW instead, see [Using LabVIEW instead](#using-labview-instead) below.
:::

::: warning Keep the input between 0 and 3.3 V
The ADC pins are not 5 V tolerant, and a negative voltage can damage them. Set the signal generator to a **sine, 3 Vpp, 1.65 V offset** and check it on the oscilloscope **before** connecting it.
:::

### Step 1: Wire it and add the definitions

| From | To | Note |
| --- | --- | --- |
| Signal generator output | PE3 (AIN0) | Sine, 3 Vpp, 1.65 V offset, 50 Hz to start |
| Signal generator ground | LaunchPad GND | |
| Logic analyzer CH0 | PE1 (D0) | High while the ADC handler runs |
| Logic analyzer GND | LaunchPad GND | |

<<< @/snippets/exp2/main.c#defines{c}

- `EMUX_SS3_TIMER` and `CTL_TAOTE` are the two settings that let the timer start conversions on its own.
- `FS_HZ` is the sampling rate; `FS_LOAD` turns it into the timer's reload value.
- `AVG_N` and `AVG_SHIFT` set the moving average: 8 samples, divided by shifting right 3.
- `buf_raw`, `buf_avg`, `head` and `tail` are the circular buffer between the handler and `main`. `dropped` counts samples lost when it is full.

### Step 2: Add the profiler and the setup functions

The profiler is the one you wrote in Experiment 1's Task:

<<< @/snippets/exp2/main.c#profiler{c}

<<< @/snippets/exp2/main.c#setup{c}

- `pins_init()` turns PE3 into an analog input: alternate function on, digital off, analog on.
- `adc_init()` sets sequencer 3 to one sample of AIN0, started by a timer, with an interrupt when done. The sequencer is disabled while it is set up.
- `sample_timer_init()` starts Timer0A with `TAOTE` set and no interrupt: its only job is to start conversions.
- `uart_init()` is ENCS4110's 115200-baud UART0 setup, on the LaunchPad's USB serial port.

### Step 3: Add the UART output and the ADC handler

<<< @/snippets/exp2/main.c#uart{c}

- `uart_dec()` prints a number in decimal without `printf`, which is large and slow.

<<< @/snippets/exp2/main.c#handler{c}

- The handler reads the result and clears the flag first, then filters with the running sum.
- `next == tail` means the buffer is full: the sample is counted as dropped, never overwritten.
- `p_isr` measures the whole handler. D0 shows it on the analyzer.

### Step 4: Write `main`

<<< @/snippets/exp2/main.c#main{c}

- `sample_timer_init()` comes last, so no conversion starts before the UART and the ADC are ready.
- The loop empties the buffer as fast as the UART takes characters. Each line is `raw,average`.

Build, flash, and run. Then start the plotter on the PC, with the LaunchPad's serial port (Device Manager on Windows; `ls /dev/cu.usbmodem*` on macOS: use the `cu.` name, since opening `tty.` can hang). Close Keil's or PuTTY's serial window first: only one program can open the port.

::: code-group
<<< @/snippets/exp2/plot.py{python} [plot.py]
:::

```sh
python plot.py COM5 --fs 500
```

**Check:** the plot shows the 50 Hz sine as two traces, raw and smoothed, and the readout says about 50 Hz. In the Watch window, `samples` climbs by 500 a second and `dropped` stays 0. On the analyzer, D0 pulses are exactly 2 ms apart.

**Then try:** sweep the generator from 50 Hz up to 550 Hz and back, watching the readout. Below 250 Hz it follows the generator; above 250 Hz the frequency on the plot goes **down** while the generator's goes up.

<RecordTable id="activity-alias" title="Aliasing at 500 Hz">

| Generator frequency | Predicted alias at f<sub>s</sub> = 500 Hz | Frequency on the plot |
| --- | --- | --- |
| 50 Hz | 50 Hz | |
| 200 Hz | 200 Hz | |
| 300 Hz | 200 Hz | |
| 450 Hz | 50 Hz | |
| 520 Hz | 20 Hz | |

</RecordTable>

<RecordTable id="activity-timing" title="Handler timing">

| Measurement | Value |
| --- | --- |
| `p_isr.max`, the handler's worst case (cycles and µs) | |
| D0 pulse width on the analyzer | |
| Share of the 2 ms sampling period the handler uses | |

</RecordTable>

<Checklist id="activity" title="Activity checklist">

- Does the plot show both traces, with the right frequency at 50 Hz?
- Did the frequency on the plot fold back above 250 Hz, as predicted?
- Does `dropped` stay at 0 at 500 Hz?
- Can you say why the UART is not used inside the handler?

</Checklist>

::: details More to try (optional)
| Try this | What you'll see |
| --- | --- |
| Set the generator to 62.5 Hz | The average trace goes nearly flat: 62.5 Hz is f<sub>s</sub> / 8, and its period fits exactly into the 8-sample window. |
| Set `AVG_N` to 32 and `AVG_SHIFT` to 5 | Smoother, but the average lags behind the raw trace. `p_isr` barely changes: the running sum costs the same for any N. |
| Set `FS_HZ` to 2000 (and run the plotter with `--fs 2000`) | The UART can't keep up: `dropped` climbs and the plot has gaps. |
| Set `FS_HZ` to 1000 | About 87% of the link: still no drops, but little margin. |
:::

::: details The complete program
<<< @/snippets/exp2/main.c#full{c}
:::

::: details Common problems
| Symptom | Cause and fix |
| --- | --- |
| `samples` stays 0 | The timer isn't triggering: check `CTL_TAOTE` in `TIMER0->CTL` and `EMUX_SS3_TIMER` in `ADC0->EMUX`, and that the handler is named `ADC0SS3_Handler`. |
| The readings sit at 0 or 4095 | The input is outside 0 to 3.3 V, or the generator's ground isn't connected to the LaunchPad's. |
| The plotter says the port is busy | Another program (Keil's serial window, PuTTY) has it open. Close it. |
| The plot is empty but `samples` climbs | Wrong port name, or the plotter started before the board: restart it. |
| The frequency readout jumps around | The input is very small or noisy: raise the amplitude, keeping within 0 to 3.3 V. |
:::

### Using LabVIEW instead

The board doesn't care what reads the serial port. In LabVIEW, the same dashboard is a single loop:

1. **VISA Configure Serial Port**: the LaunchPad's port, 115200 baud, termination character enabled (line feed).
2. In a **While Loop**: **VISA Read**, then **Scan From String** with the format `%d,%d` to split the two numbers.
3. Wire both numbers to a **Waveform Chart**, with history length 500, and add a Stop button.
4. After the loop, **VISA Close**.

## Task

Smooth a **potentiometer**: the knob that will set the motor's speed in later experiments. Sample it at 1 kHz, filter it with a first-order IIR filter, and send only 50 readings a second to the PC. Then choose the filter strength by measuring the trade-off between noise and delay.

### The IIR filter

A first-order IIR (infinite impulse response) filter needs no window at all, just its last output:

> y[n] = y[n-1] + (x[n] - y[n-1]) / 2<sup>K</sup>

Each new sample moves the output a fraction 1 / 2<sup>K</sup> of the way toward it. In integers, keep the output scaled up by 2<sup>K</sup> in a variable `y_q` so no precision is lost:

> y_q = y_q + x - (y_q >> K)  and  y = y_q >> K

A larger K means smoother output, but slower to follow a change: after a sudden step, y reaches 63% of the way in 2<sup>K</sup> samples and 95% in about 3 · 2<sup>K</sup>.

Wire the potentiometer's ends to 3.3 V and GND, and its wiper to PE3, instead of the signal generator.

### The starter program

Start from this program. It compiles and runs, but sends the raw value as the filtered one, 1000 times a second: the three TODOs are yours.

<<< @/snippets/exp2/task.c{c}

::: details How the provided part works
- It is the Activity program at 1 kHz, without the debug pin. The handler now ends in your filter and a decimation step instead of the moving average.
- `y_q` is the filter's state, kept between calls. `send_count` counts samples since the last one queued.
- `p_isr` still times the whole handler, so you can see what your filter costs.
:::

:::: details What to write: the three TODOs
Each TODO is highlighted in the starter, exactly where its code goes. Write them in order: **1, 2, 3**.

::: details TODO 1: the filter (the handler)
- Two lines, straight from the formula above: update `y_q`, then set `y` from it.
:::

::: details TODO 2: send fewer samples (the handler)
- Add 1 to `send_count`. If it is still below `SEND_EVERY`, call `prof_stop(&p_isr)` and `return`.
- Otherwise set `send_count` back to 0 and let the queuing below run.
:::

::: details TODO 3: how many (`SEND_EVERY`)
- 1000 samples a second, 50 lines a second: write `SEND_EVERY` in terms of `FS_HZ`, so it stays right if the rate changes.
:::
::::

Build, flash, and run the plotter with `--fs 50`: that is now the rate lines arrive at, not the sampling rate.

Fill this in for K = 2, 4 and 6, changing `FILTER_K` and rebuilding each time.

<RecordTable id="task" title="Filter strength">

| `FILTER_K` | Peak-to-peak at rest: raw | Peak-to-peak at rest: filtered | Time to follow a quick turn of the knob (ms) |
| --- | --- | --- | --- |
| 2 | | | |
| 4 | | | |
| 6 | | | |

</RecordTable>

<Checklist id="task" title="Task checklist">

- Does the filtered trace follow the knob, smoothly?
- Do 50 lines a second arrive (the plotter's x-axis spans 1 s with `--fs 50`)?
- Which K would you pick for a motor speed knob, and why?
- How many cycles does the handler take with your filter, compared with the moving average?

</Checklist>
