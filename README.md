<a href="https://encs5140-new.birzeit.me"><img src="public/og.png" alt="ENCS5140 Real-Time and Interfacing Techniques Laboratory" width="100%"></a>

# ENCS5140 · Real-Time and Interfacing Techniques Laboratory

Step-by-step lab manual for ENCS5140 at Birzeit University, on one board: the TM4C123 LaunchPad. Students measure time, sample and filter signals, talk to I2C and SPI devices, drive and control a motor, then schedule it all by hand and with FreeRTOS. Every experiment ends with numbers read off a logic analyzer or the cycle counter.

**[Open the manual](https://encs5140-new.birzeit.me)** · [Setup guide](https://encs5140-new.birzeit.me/setup/) · [All labs](https://birzeit.me)

> Work in progress: Experiments 1 to 4 are written; the rest are planned in the Experiment Navigator.

## Run it locally

Requires [Node.js](https://nodejs.org) 24 and npm.

```sh
git clone https://github.com/ECE-Birzeit/encs5140-new.git
cd encs5140-new
npm ci
npm run dev        # http://localhost:5173, reloads as you edit
```

```sh
npm run build            # outputs to .vitepress/dist
npm run preview          # serve the built site
npm run smoke-test:pwa   # check the offline (PWA) build, run after build
```

## Project layout

| Path | Contents |
|:--|:--|
| `lab.config.mts` | Course details, colour, planned experiments, sidebar links |
| `index.md` | Home page |
| `experiments/` | One page per experiment (`exp1-measuring-time.md`, …) and the Experiment Navigator |
| `setup/` | Setup Guide, logic analyzer, board pinout |
| `snippets/expN/` | Code included into the pages: `main.c` (the Activity, with `// #region` markers) and `task.c` (the Task starter) |
| `.vitepress/theme/components/` | `Checklist`, `RecordTable` (fillable results tables with CSV export), pinout panel and the rest |
| `scripts/brand.mts` | Draws the favicon, app icons and site banner from the lab's colour |

Snippets are compile-checked with `arm-none-eabi-gcc` against the TM4C123 CMSIS headers before they go on a page.

## License

Text and images: [CC BY 4.0](LICENSE). Code: [MIT](LICENSE-CODE).
