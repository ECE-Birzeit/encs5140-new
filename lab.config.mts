// Everything about this lab in one place. Edit this file, then write pages in experiments/ and setup/:
// the sidebar, the Experiment Navigator, the home page, link previews, the favicon and app icons all
// follow from it. See README.md.
import type { DefaultTheme } from 'vitepress'

type Link = DefaultTheme.SidebarItem

export default {
  // Course code and name, as they appear on Ritaj
  code: 'ENCS5140',
  name: 'Real-Time and Interfacing Techniques Laboratory',

  // Where the site lives: encsXXXX.birzeit.me (ask the birzeit.me admin to point the subdomain here),
  // and the GitHub repository, for "Edit this page" links
  host: 'encs5140.birzeit.me',
  repo: 'ECE-Birzeit/encs5140',

  // Shown on link previews and the home page: the boards, tools or languages the lab uses
  platform: 'TM4C123 LaunchPad · Keil uVision · C · FreeRTOS',

  // The lab's colour: a darker shade for the light theme, a lighter one for the dark theme.
  // Taken: red 4110, blue 4101, orange 5150, teal 5101. ENCS5140 is green, a scope trace's colour.
  accent: { light: '#15803d', dark: '#4ade80' },

  // The board pinout: the same EK-TM4C123GXL drawings as ENCS4110 (public/images/pinout/)
  pinout: { boards: [{ key: 'launchpad', label: 'LaunchPad' }], width: 2200 } as null | { boards: { key: string; label: string }[]; width: number },

  // The department's manual as a PDF in public/, or null when there isn't one
  manual: null as string | null,

  // Google Analytics: every lab on birzeit.me reports to the same property, so birzeit.me's
  // dashboard counts it. Leave as is.
  analytics: 'G-K834Q72PP9',

  // Three short cards on the home page
  features: [
    { title: 'What students build', details: 'One real-time system, a motor test station, built up experiment by experiment: sampling, buses, motor control, then scheduling by hand and with FreeRTOS.' },
    { title: 'Measured, not assumed', details: 'Every experiment ends with a number read off a logic analyzer or the cycle counter: a latency, a CPU load, a step response, a blocking time.' },
    { title: 'Works offline', details: 'Install the site from the browser menu and every page, image and code listing opens without internet.' },
  ],

  // Experiments that aren't written yet, listed (without a link) in the Experiment Navigator
  planned: [
    { n: 4, title: 'SPI, DMA and Waveform Synthesis', topics: 'SSI, an external DAC, direct digital synthesis, µDMA' },
    { n: 5, title: 'PWM and Motor Drive', topics: 'PWM module, H-bridge, PWM frequency and resolution' },
    { n: 6, title: 'Input Capture and the Quadrature Encoder', topics: 'Edge-time mode, ultrasonic distance, QEI position and speed' },
    { n: 7, title: 'Closed-Loop Speed Control', topics: 'PI controller as a periodic task, step response, tuning' },
    { n: 8, title: 'Scheduling Without an OS', topics: 'Super-loop vs task table, NVIC priorities, CPU utilization, deadline misses' },
    { n: 9, title: 'FreeRTOS Tasks and Queues', topics: 'Tasks, rate-monotonic priorities, queues from interrupts' },
    { n: 10, title: 'Shared Resources and Reliability', topics: 'Mutexes, priority inversion and inheritance, watchdog recovery' },
    { n: 11, title: 'Course Project: Remote Motor Station', topics: 'Two boards, framed packets with CRC, safe stop on link loss' },
  ],

  // Sidebar, bottom: tools to install and the manual
  downloads: [
    { text: 'Keil MDK (uVision5)', link: 'https://www.keil.com/demo/eval/arm.htm' },
    { text: 'Keil TM4C Device Pack', link: 'https://keilpack.azureedge.net/pack/Keil.TM4C_DFP.1.1.0.pack' },
    { text: 'PulseView (logic analyzer)', link: 'https://sigrok.org/wiki/Downloads' },
  ] as Link[],

  // Sidebar, bottom: datasheets and reference manuals
  docs: [
    { text: 'TM4C123GH6PM Datasheet', link: '/datasheets/tm4c123gh6pm.pdf', target: '_blank' },
    { text: "EK-TM4C123GXL LaunchPad User's Guide", link: 'https://www.ti.com/lit/ug/spmu296/spmu296.pdf' },
    { text: 'Arm Cortex-M4 Generic User Guide', link: 'https://developer.arm.com/documentation/dui0553/latest/' },
    { text: 'Valvano, Real-Time Interfacing (free ebook)', link: 'https://users.ece.utexas.edu/~valvano/EE445L/ebook/index.htm' },
    { text: 'Mastering the FreeRTOS Kernel (free book)', link: 'https://www.freertos.org/Documentation/02-Kernel/07-Books-and-manual/01-RTOS_book' },
  ] as Link[],
}
