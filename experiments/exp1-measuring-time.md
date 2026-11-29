---
title: Measuring Time
short: Measuring Time
description: Measure execution time, interrupt latency and jitter on the TM4C123 with debug pins, a logic analyzer and the Cortex-M4 cycle counter, then build a profiler that every later experiment reuses.
outline: deep
---

# Measuring Time

A real-time system is correct only if it gets the right answer **at the right time**. Before we can schedule tasks, close control loops or compare an RTOS with a hand-written loop, we need to put a number on time: how long code takes, how late an interrupt starts, and how much that lateness wobbles. This experiment builds those measuring tools. Every later experiment uses them.

You already know the TM4C123's GPIO, timers and interrupts from ENCS4110. Here they become instruments.

## Objectives

- Measure how long a piece of code takes, with a debug pin on a logic analyzer and with the cycle counter, and compare the two.
- Measure the latency of a periodic timer interrupt and its jitter.
- Show how a second interrupt disturbs the first, and fix it with NVIC priorities.
- Build a profiler that records the worst-case execution time of any function.

## Background

### Time words

| Term | Meaning | Example in this experiment |
| --- | --- | --- |
| Execution time | How long a piece of code takes to run once | `busy_work(200)` |
| Worst-case execution time (WCET) | The longest execution time ever seen, or proven | `work_max`, `p.max` |
| Period | How often a periodic task should start | Timer1A: every 1 ms |
| Deadline | When the task must be finished | Before the next period |
| Latency | How late the task starts, measured from the event that should start it | Timer time-out to the first line of the handler |
| Jitter | How much the latency (or the period) varies from one run to the next | `lat_max - lat_min` |

A system with a **hard** deadline fails if it is ever late, like an airbag or a motor current limit. A **soft** deadline only degrades when missed, like a video frame. Either way, the worst case matters more than the average.

### Three ways to measure time

| Method | Resolution | Range before it wraps | Cost to the program |
| --- | --- | --- | --- |
| Debug pin + logic analyzer | About 42 ns at 24 MHz sampling | As long as the capture | Two store instructions |
| SysTick (24-bit, counts down) | 1 cycle (20 ns) | 2<sup>24</sup> cycles, about 335 ms | Two loads; used by the RTOS later |
| DWT cycle counter (32-bit, counts up) | 1 cycle (20 ns) | 2<sup>32</sup> cycles, about 86 s | Two loads |

The debug pin shows **when** things happen and how they overlap, on several channels at once. The cycle counter gives exact numbers the program itself can keep, such as the worst case so far. We use both, and check that they agree.

### Debug pins with bit-specific addressing

A debug pin must change **fast** and **without disturbing other pins**, even from inside an interrupt. A normal `GPIOE->DATA |= D0` is a read-modify-write: three instructions, and an interrupt landing in the middle can lose another pin's change.

The TM4C123 avoids this with **bit-specific addressing**: the DATA register appears at 256 addresses, and address bits 9 to 2 choose which pins a write may change. To change only PE1 (bit 1, mask `0x02`), write to `GPIOE_BASE + (0x02 << 2)` = `GPIOE_BASE + 0x008`:

```c
#define PORTE_BITS(p)  (*((volatile uint32_t *)(GPIOE_BASE + ((p) << 2))))
#define PIN_HIGH(p)    (PORTE_BITS(p) = (p))   // only the pins in p go high
#define PIN_LOW(p)     (PORTE_BITS(p) = 0)     // only the pins in p go low
```

One store instruction, and every other pin on Port E is untouched. The datasheet calls this *Data Register Operation* in the GPIO chapter.

### The cycle counter (DWT CYCCNT)

The Cortex-M4 core has a **Data Watchpoint and Trace** (DWT) unit for debuggers. One of its registers, `CYCCNT`, counts every clock cycle. It is off after reset; two writes turn it on:

| Register | Bit | Meaning |
| --- | --- | --- |
| `CoreDebug->DEMCR` | `TRCENA` (bit 24) | Turn on the trace and debug blocks, DWT included |
| `DWT->CTRL` | `CYCCNTENA` (bit 0) | Start `CYCCNT` counting |
| `DWT->CYCCNT` | all 32 | The count: read it, or write 0 to restart |

To time code, read `CYCCNT` before and after and subtract. Unsigned subtraction gives the right answer even if the counter wrapped in between, as long as less than 2<sup>32</sup> cycles passed. At 50 MHz, 50 cycles are 1 µs.

### Measuring interrupt latency with the timer itself

When Timer1A reaches zero it raises its time-out flag, reloads `TAILR` and keeps counting down. So inside the handler,

```c
uint32_t latency = TIMER1->TAILR - TIMER1->TAV;
```

is the number of cycles since the time-out: the interrupt latency, plus the few cycles the handler took to reach this line. No extra hardware is needed, and the program can keep the shortest and longest latency it has seen.

Arm specifies a 12-cycle latency from an interrupt request to the first instruction of its handler on the Cortex-M4. Your measurement will be higher: it includes the handler's own first instructions, flash wait states, and, most importantly, whatever the CPU was busy with when the time-out came.

### Why latency varies: priorities

The NVIC decides what runs when two interrupts want the CPU. Each interrupt has a **priority** from 0 (highest) to 7 (lowest) on the TM4C123.

- **Same priority:** a new interrupt waits until the running handler finishes. Its latency grows by up to the whole length of the other handler.
- **Higher priority** (lower number): it **preempts** the running handler, which resumes afterwards. Its latency stays small.

So the jitter of a periodic task depends on every interrupt at the same or higher priority. Lengthening any one handler can make another task late.

## Activity

One program that times a function two ways, measures the latency and jitter of a 1 kHz timer interrupt, and, with two switches, shows a second interrupt making it late and a priority change fixing it.

::: info Setting up
Create a LaunchPad project in Keil as in ENCS4110's [Tiva LaunchPad Project](https://encs4110.birzeit.me/setup/tiva-project) guide, and install PulseView from the [Logic Analyzer](/setup/logic-analyzer) guide.
:::

### Step 1: Wire the analyzer and add the definitions

| Logic analyzer | LaunchPad | Shows |
| --- | --- | --- |
| GND | GND | Connect this first |
| CH0 | PE1 (D0) | `busy_work()` running in `main` |
| CH1 | PE2 (D1) | The Timer1A handler running |
| CH2 | PE3 (D2) | The Timer2A handler running (once you turn it on) |

<<< @/snippets/exp1/main.c#defines{c}

- `D0`, `D1`, `D2` are free Port E pins, one per thing we time.
- `PIN_HIGH` and `PIN_LOW` use bit-specific addressing: one store each, safe in interrupts.
- `TICK_LOAD` makes Timer1A time out every 1 ms. `DISTURB_HZ` is 1700 Hz on purpose: not a multiple of 1 kHz, so the two interrupts collide at a different moment every time.
- `DISTURB`, `TIMER1_PRIO` and `TIMER2_PRIO` are switches for **More to try**. Leave them as they are for now.
- The `volatile` results are what you read in the Watch window. All are in clock cycles.

### Step 2: Add the helpers and the interrupt handlers

<<< @/snippets/exp1/main.c#helpers{c}

- `cycles_init()` turns on the DWT cycle counter: trace on (`TRCENA`), counter on (`CYCCNTENA`).
- `debug_pins_init()` waits on `PRGPIO` until Port E is ready before touching it, then makes the three pins digital outputs.
- `busy_work(n)` is the code we time. The `volatile` loop counter stops the compiler from deleting a loop that has no visible effect.
- `timer_periodic()` is the ENCS4110 periodic-timer setup, written once for any timer.

<<< @/snippets/exp1/main.c#handlers{c}

- `TIMER1A_Handler` reads the latency **first**, before anything else can add to it, then raises D1 so the analyzer sees the handler run.
- `lat_min` and `lat_max` keep the best and worst case. Their difference is the jitter.
- `TIMER2A_Handler` does nothing useful: it just takes time, like a slow driver for a peripheral would.

### Step 3: Write `main`

<<< @/snippets/exp1/main.c#main{c}

- `start` is read **before** D0 goes high and `work_cycles` **after** it goes low, so the count includes the two pin stores. Expect it to be a few cycles longer than the D0 pulse.
- `work_min` and `work_max` record the range. If the Timer1A interrupt lands inside `busy_work()`, that run takes longer: the handler's time is added.
- The second `busy_work()` is only a gap, so each D0 pulse stands apart on the analyzer.

Build, flash, and run. Open the Watch window (**View → Watch Windows → Watch 1**) and add `work_cycles`, `work_min`, `work_max`, `lat_min`, `lat_max` and `ticks`. In PulseView, capture for about 50 ms.

**Check:** `ticks` climbs by about 1000 a second. D0 pulses repeat on CH0, and a short D1 pulse appears every 1 ms on CH1. `work_min` divided by 50 is within a fraction of a microsecond of the D0 pulse width.

**Then try:** compare `work_max - work_min` with the width of a D1 pulse. The difference is the time the Timer1A interrupt took from `busy_work()` when it landed inside it.

<RecordTable id="activity" title="Activity measurements">

| Measurement | Cycles | µs |
| --- | --- | --- |
| D0 pulse width (PulseView) | | |
| `work_min` | | |
| `work_max` | | |
| `lat_min` | | |
| `lat_max` | | |
| Jitter: `lat_max - lat_min` | | |

</RecordTable>

<Checklist id="activity" title="Activity checklist">

- Does `ticks` go up by about 1000 a second?
- Do the D0 pulse width and `work_min` agree, after converting cycles to µs?
- Can you explain why `work_max` is larger than `work_min`?
- Did you record `lat_min`, `lat_max` and the jitter?

</Checklist>

::: details More to try (optional)
Change one switch at a time, rebuild, and restart (**Reset**, then **Run**) so the minimums and maximums start over.

| Try this | What you'll see |
| --- | --- |
| Set `DISTURB` to 1 | D2 pulses appear on CH2. `lat_max` jumps to about the D2 pulse width: when Timer1A times out during the Timer2A handler, it has to wait for it to finish. |
| Then set `TIMER1_PRIO` to 1 | Timer1A now has the higher priority and preempts Timer2A. `lat_max` drops back near `lat_min`; on the analyzer, D2 pulses sometimes have a D1 pulse inside them. |
| Set `DISTURB_WORK` to 2000 | The Timer2A handler takes longer than 1 ms. With equal priorities, Timer1A interrupts are now delayed by more than a period: `ticks` falls behind. |
| Double `WORK_N` | `work_min` roughly doubles. Is it exactly double? The loop has a fixed cost too. |
:::

::: details The complete program
<<< @/snippets/exp1/main.c#full{c}
:::

::: details Common problems
| Symptom | Cause and fix |
| --- | --- |
| All the Watch values stay 0 | The program isn't running, or the Watch window isn't refreshing: enable **View → Periodic Window Update** in Keil. |
| `work_cycles` is 0 | `cycles_init()` isn't called, or is called after the first measurement. |
| `ticks` stays 0 | The handler name doesn't match the startup file (it must be exactly `TIMER1A_Handler`), or `NVIC_EnableIRQ` is missing. |
| PulseView shows noise or nothing | The analyzer's GND isn't connected to the LaunchPad's GND, or the sample rate is too low for the pulses: use 4 MHz or more. |
| `lat_min` is huge (near 50,000) | The latency is read after `TIMER1->ICR` or after other code. It must be the first line of the handler. |
:::

## Task

Build a **profiler**: a pair of functions, `prof_start()` and `prof_stop()`, that time any piece of code and keep its last, shortest and longest time and a count. Then use it to answer a design question: which of three ways to average 16 ADC samples is fastest, and how long is its worst case?

You will reuse this profiler in every later experiment, so make it right.

### The starter program

Start from this program. It compiles and runs, but every profile stays empty: the four TODOs are yours.

<<< @/snippets/exp1/task.c{c}

::: details How the provided part works
- `profile_t` holds one measurement record. Each function you time gets its own, so the results never mix.
- `avg_divide`, `avg_shift` and `avg_float` compute the same average three ways: a division, a shift (only possible because 16 is a power of 2), and floating point on the FPU.
- The Timer1A handler from the Activity still runs at 1 kHz and times itself with `p_isr`, once your TODOs work. It is there to interrupt the main loop, just like a real system would.
- `samples[]` holds made-up readings so the averages have something to work on.
:::

:::: details What to write: the four TODOs
Each TODO is highlighted in the starter, exactly where its code goes. Write them in order: **1, 2, 3, 4**.

::: details TODO 1: start timing (`prof_start`)
- Save the cycle counter, `DWT->CYCCNT`, in `p->start`. One line.
:::

::: details TODO 2: elapsed time (`prof_stop`)
- Read `DWT->CYCCNT` again and subtract `p->start`, as in the Activity's `main`. Store it in `p->last`.
:::

::: details TODO 3: the record (`prof_stop`)
- If `p->last` is smaller than `p->min`, it is the new minimum. Same for the maximum.
- Add one to `p->count`.
:::

::: details TODO 4: use it (the main loop)
- Wrap each average in its own pair: `prof_start(&p_int)` before `avg_divide`, `prof_stop(&p_int)` after, then `p_shift` for `avg_shift` and `p_float` for `avg_float`.
:::
::::

Build, flash, and run. Watch `p_int`, `p_shift`, `p_float` and `p_isr` in the Watch window (expand each to see its fields).

<RecordTable id="task" title="Task measurements">

| Code | `min` (cycles) | `max` (cycles) | `min` (µs) |
| --- | --- | --- | --- |
| `avg_divide` | | | |
| `avg_shift` | | | |
| `avg_float` | | | |
| Timer1A handler (`p_isr`) | | | |

</RecordTable>

<Checklist id="task" title="Task checklist">

- Do all four profiles fill in, with `count` climbing?
- Which average is fastest, and by how much? Does the order surprise you?
- Why is `max` much larger than `min` for the three averages, but not for `p_isr`?
- What would the worst-case time of `avg_float` be if a second 1 kHz interrupt of the same length were added?

</Checklist>
