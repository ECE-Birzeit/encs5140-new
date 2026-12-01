---
title: SPI, DMA and Waveform Synthesis
short: SPI, DMA and Waveforms
description: Drive an MCP4921 DAC over SPI from the TM4C123's SSI module, synthesize any frequency with a phase accumulator, meet a hard output deadline every sample, then hand the copying to the µDMA controller and measure the CPU time it frees.
outline: deep
---

# SPI, DMA and Waveform Synthesis

Sampling (Experiment 2) has an output twin: **waveform generation**. Every sample must reach the output before the next tick, or the waveform is distorted, so this is a **hard deadline** repeated thousands of times a second. The TM4C123 has no digital-to-analog converter, so you drive an external one, the MCP4921, over **SPI**. Then you hand the job to the **µDMA controller**, which copies samples to the DAC with no CPU instructions at all, and measure the difference.

## Objectives

- Set up the TM4C123's SSI module as an SPI master and send 16-bit words to a DAC.
- Generate a sine of any frequency with direct digital synthesis (DDS) from a 64-entry table.
- Predict the output frequency from the phase step, and check it on the oscilloscope.
- Move the samples with the µDMA controller instead of an interrupt, and compare the CPU load.

## Background

### SPI

SPI connects a master to a peripheral with three or four wires:

| Signal | MCP4921 pin | Meaning |
| --- | --- | --- |
| SCK | SCK | The clock, driven by the master |
| MOSI (TX) | SDI | Data from the master, one bit per clock |
| CS | CS | Low while a word is being sent. The MCP4921 updates its output when CS rises |
| MISO (RX) | (none) | Data back to the master. The DAC never answers, so it isn't wired |

There is no address and no acknowledge, as there was on I2C: the chip-select line picks the device, and the master simply clocks bits out. That makes SPI far faster and simpler, at the cost of one CS wire per device. A 16-bit word at 5 MHz takes 3.2 µs, against about 200 µs for one I2C byte at 100 kHz.

### The TM4C123's SSI module

The SSI (synchronous serial interface) module runs SPI in hardware, with an 8-word transmit FIFO.

| Register | Field | Value here | Meaning |
| --- | --- | --- | --- |
| `CR1` | `SSE` (bit 1) | 0, then 1 | Off while configuring, then on. `MS` = 0: master |
| `CPSR` | `CPSDVSR` | 2 | Clock prescaler, an even number from 2 to 254 |
| `CR0` | `SCR` (bits 15:8) | 4 | $\text{SCK} = \dfrac{50\ \text{MHz}}{\text{CPSDVSR} \times (1 + \text{SCR})} = 5\ \text{MHz}$ |
| `CR0` | `SPH`, `SPO` (bits 7, 6) | 0, 0 | SPI mode 0: clock idles low, data read on the rising edge |
| `CR0` | `DSS` (bits 3:0) | `0xF` | 16-bit words |
| `SR` | `TNF` (bit 1) | read | 1 while the transmit FIFO has room |
| `DR` | | write | A word written here is sent |

In this mode the SSI drives its frame-select pin (PA3) low for each word and high after it, which is exactly the chip-select timing the MCP4921 wants.

### The MCP4921 DAC

The MCP4921 takes one 16-bit word per sample: four command bits and 12 data bits.

| Bits | Name | Value | Meaning |
| --- | --- | --- | --- |
| 15 | A/B | 0 | Write the DAC (always 0 on the single-channel MCP4921) |
| 14 | BUF | 0 | Reference input not buffered |
| 13 | GA | 1 | Gain 1×: $V_\text{out} = V_\text{ref} \times D / 4096$ |
| 12 | SHDN | 1 | Output on |
| 11:0 | D | 0 to 4095 | The sample |

So every word is `0x3000 | sample`. With $V_\text{ref}$ tied to 3.3 V, 2048 gives about 1.65 V. Tie its LDAC pin to ground and the output changes as soon as CS rises at the end of each word.

### Direct digital synthesis

A sine table holds one period in 64 samples. Stepping through it one entry per sample gives $f_s / 64 = 312.5$ Hz at $f_s = 20$ kHz, and only that frequency. **Direct digital synthesis** gets any frequency from the same table:

- A 32-bit **phase** variable stands for a position in the period: 0 is the start, $2^{32}$ is one full turn.
- Every sample, a **tuning word** is added to it. The phase wraps around naturally when it overflows.
- The top 6 bits of the phase (`phase >> 26`) pick one of the 64 table entries.

$$
f_\text{out} = \frac{\text{tuning} \times f_s}{2^{32}}, \qquad \text{so} \quad \text{tuning} = \frac{f_\text{out} \times 2^{32}}{f_s}
$$

For 440 Hz at 20 kHz, tuning = 94,489,280. The frequency step is $f_s / 2^{32}$, under a millionth of a hertz. The sampling theorem still applies: the output must stay below $f_s / 2 = 10$ kHz, and near that limit each period has only a few samples.

### The hard deadline

The DAC's output steps once per sample. If a sample is written late (another interrupt was running, Experiment 1), that step lands late, the waveform's shape changes, and the error is heard as noise. With an interrupt per sample, the CPU spends its handler time 20,000 times a second, and every other job must fit around it.

### The µDMA controller

The µDMA controller copies data between memory and peripherals by itself. You describe a transfer once, and a **trigger** from a peripheral moves one item each time it fires.

- Each channel has a 16-byte entry in a **control table** in RAM: the source's last address, the destination's last address, and a control word. The table must start on a 1024-byte boundary.
- Timer1A can trigger **channel 20** (encoding 0, the default; datasheet Table 9-1). Each Timer1A time-out moves one item.
- In **basic mode** the channel stops after the last item. The datasheet: "When a μDMA transfer is complete, the μDMA controller generates a completion interrupt on the interrupt vector of the peripheral". So Timer1A's handler now runs once per pass through the table, and re-arms the channel.
- While the channel is enabled, the timer's ordinary time-out interrupts no longer reach the NVIC; only the completion does.

| Control word field | Bits | Value here | Meaning |
| --- | --- | --- | --- |
| `DSTINC` | 31:30 | 3 | Destination doesn't move: always `SSI0->DR` |
| `DSTSIZE` | 29:28 | 1 | 16-bit writes |
| `SRCINC` | 27:26 | 1 | Source moves 2 bytes per item |
| `SRCSIZE` | 25:24 | 1 | 16-bit reads |
| `XFERSIZE` | 13:4 | 63 | 64 items, minus one |
| `XFERMODE` | 2:0 | 1 | Basic |

DMA plays a fixed table, so it gives up DDS's free choice of frequency: 64 samples at 20 kHz is always 312.5 Hz. That trade (flexibility for CPU time) is the point of the comparison.

## Activity

The program synthesizes a 440 Hz sine with an interrupt per sample. Then, with one switch, the µDMA controller plays the table instead and the CPU load drops.

::: warning Don't drive a speaker straight from the DAC
The MCP4921's output supplies only a few milliamps. Connect it to an oscilloscope, a small amplifier module (a PAM8403 or LM386 board) with a speaker, or a piezo buzzer, never to a bare 8 Ω speaker.
:::

### Step 1: Wire it and add the definitions

| MCP4921 pin | Connect to | Logic analyzer |
| --- | --- | --- |
| 1 VDD | 3.3 V | |
| 2 CS | PA3 (SSI0Fss) | CH1 |
| 3 SCK | PA2 (SSI0Clk) | CH0 |
| 4 SDI | PA5 (SSI0Tx) | CH2 |
| 5 LDAC | GND | |
| 6 VREFA | 3.3 V | |
| 7 AVSS | GND | GND |
| 8 VOUTA | Oscilloscope (and the amplifier's input) | |

<<< @/snippets/exp4/main.c#defines{c}

- `PCTL_SSI0` gives PA2, PA3 and PA5 to SSI0. PA4, its receive pin, stays free: the DAC never answers.
- `DAC_CMD` is the `0x3000` in front of every sample.
- `FS_HZ` is the sample rate; `TONE_HZ` the frequency DDS produces.
- The `CHCTL_*` names build the µDMA control word from the table above. `USE_DMA` picks the mode; leave it at 0 for now.
- `sine[]` is one period in 64 steps, from 1 to 4095, centred on 2048.

### Step 2: Add the profiler and the SPI functions

<<< @/snippets/exp4/main.c#profiler{c}

<<< @/snippets/exp4/main.c#spi{c}

- `ssi_init()` sets the pins, then configures SSI0 with it switched off, as the datasheet requires, and turns it on last.
- `dac_write()` waits for room in the FIFO, then writes one word. The SSI shifts it out while the CPU moves on.

### Step 3: Add the handler and `main`

<<< @/snippets/exp4/main.c#handler{c}

<<< @/snippets/exp4/main.c#main{c}

- With `USE_DMA` at 0, the handler runs every 50 µs: add the tuning word, look up the sample, send it.
- `tuning` is worked out once from the formula, in 64-bit arithmetic: `TONE_HZ << 32` would overflow 32 bits.
- The main loop does nothing but work out the handler's CPU share: its time per run, times runs per second.

Build, flash, and run. Watch `load_permille`, `p_isr` and `tuning`. In PulseView, add the **SPI** decoder (CLK = CH0, MOSI = CH2, CS# = CH1, 16-bit words).

**Check:** the oscilloscope shows a stepped sine between about 0 and 3.3 V at 440 Hz. In PulseView, words like `0x3800` (mid-scale) arrive every 50 µs, each with CS low for the 16 clocks. With an amplifier connected, you hear an A.

### Step 4: Let the µDMA controller do it

<<< @/snippets/exp4/main.c#dma{c}

- `dma_init()` turns each sample into its finished DAC word in `frames[]`, then sets up the controller and channel 20.
- `dma_start()` writes the channel's control entry: from the last item of `frames[]` to `SSI0->DR`, 64 items, basic mode. Then it enables the channel.
- `dma_table` is aligned to 1024 bytes with `__attribute__((aligned(1024)))`: the controller ignores the low 10 address bits.

Set `USE_DMA` to 1, rebuild, and run.

**Check:** the sine is now 312.5 Hz (64 samples at 20 kHz). `p_isr.count` climbs by about 312 a second instead of 20,000, and `load_permille` drops to almost nothing. In PulseView the words still arrive every 50 µs: the timer still paces them, but the CPU no longer touches them.

<RecordTable id="activity" title="Interrupt vs DMA">

| Measurement | Interrupt per sample (`USE_DMA` 0) | µDMA (`USE_DMA` 1) |
| --- | --- | --- |
| Frequency on the oscilloscope (Hz) | | |
| Handler runs per second | | |
| `p_isr.last`, one handler run (cycles) | | |
| `load_permille` (‰ of the CPU) | | |
| SPI word on the analyzer: CS low time (µs) | | |

</RecordTable>

<Checklist id="activity" title="Activity checklist">

- Does the oscilloscope show a 440 Hz sine with the interrupt version?
- Can you find a DAC word in the PulseView decode and check its top four bits are `0011`?
- With DMA, did the frequency change to 312.5 Hz, and do you know why?
- How much CPU time did DMA free, as a fraction of the interrupt version's load?

</Checklist>

::: details More to try (optional)
With `USE_DMA` at 0:

| Try this | What you'll see |
| --- | --- |
| Set `TONE_HZ` to 5000 | Only four samples per period: the output is a staircase that barely looks like a sine. |
| Set `TONE_HZ` to 12000 | Above $f_s / 2$: the scope shows 8000 Hz, the alias (20,000 - 12,000), as in Experiment 2 but on the output side. |
| Add an RC low-pass on the output (1 kΩ, then 100 nF to ground) | The steps smooth out. This is the reconstruction filter every DAC output needs. |
| Raise `FS_HZ` until `load_permille` passes 1000 | The handler can't keep up: the timer interrupts queue, the frequency drops below `TONE_HZ` and the waveform breaks. |
:::

::: details The complete program
<<< @/snippets/exp4/main.c#full{c}
:::

::: details Common problems
| Symptom | Cause and fix |
| --- | --- |
| The DAC output sits at 0 V | CS, SCK or SDI swapped, LDAC not grounded, or VREFA not connected. Check the words in PulseView first. |
| The decode shows words, but the output never changes | The top bits are wrong: every word must start with `0011` (`DAC_CMD`). |
| The frequency is off by a large factor | `tuning` overflowed: the multiplication must be done in 64 bits. |
| With DMA, the output stops after one period | The channel isn't re-armed: `dma_start()` must run in the handler after each completion. |
| With DMA, the tone is far too high and the CPU load is zero | The words aren't being paced by the timer. Check that channel 20's `CHMAP2` field is 0 (Timer1A) and that the timer, not software, triggers it. |
:::

## Task

Build a **doorbell**: two notes, E5 then C5, then a rest, over and over. The notes come from a table, so changing the tune means changing data, not code.

### The starter program

Start from this program. It compiles and runs, but stays silent: the three TODOs are yours.

<<< @/snippets/exp4/task.c{c}

::: details How the provided part works
- It is the Activity program without the DMA parts, plus a 1 ms SysTick clock for `delay_ms()`.
- `tune[]` lists each note's frequency and length. A frequency of 0 is a rest.
- With `tuning` at 0 the phase stops moving, so the DAC holds one value: silence.
:::

:::: details What to write: the three TODOs
Each TODO is highlighted in the starter, exactly where its code goes. Write them in order: **1, 2, 3**.

::: details TODO 1: frequency to tuning word (`tuning_for()`)
- The same formula as the Activity's `main`: shift `hz` left by 32 as a `uint64_t`, divide by `FS_HZ`, return it as `uint32_t`.
:::

::: details TODO 2: play a note (the main loop)
- `tuning = tuning_for(tune[i].hz)`, then `delay_ms(tune[i].ms)`.
:::

::: details TODO 3: the gap (the main loop)
- `tuning = 0`, then `delay_ms(GAP_MS)`.
:::
::::

Build, flash, and run.

<RecordTable id="task" title="Doorbell">

| Note | Frequency (Hz) | `tuning_for()` result | Frequency on the oscilloscope (Hz) |
| --- | --- | --- | --- |
| E5 | 659 | | |
| C5 | 523 | | |

</RecordTable>

<Checklist id="task" title="Task checklist">

- Does the doorbell play E5, then C5, then pause, over and over?
- Does each measured frequency match its note within 1 Hz?
- What happens if you remove the gap and put two equal notes in a row?
- Could the DMA version play this tune? What would you have to change?

</Checklist>
