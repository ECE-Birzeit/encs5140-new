// https://vitepress.dev/guide/custom-theme
import { h } from 'vue'
import type { Theme } from 'vitepress'
import { useData } from 'vitepress'
import DefaultTheme from 'vitepress/theme'
import './custom.css'

import RegisterSW from './components/RegisterSW.vue'
import JumpToProcedure from './components/JumpToProcedure.vue'
import ContinueReading from './components/ContinueReading.vue'
import ExperimentIndex from './components/ExperimentIndex.vue'
import Checklist from './components/Checklist.vue'
import RecordTable from './components/RecordTable.vue'
import PinoutPanel from './components/PinoutPanel.vue'

import SiteFooter from './components/SiteFooter.vue'
import HomeSections from './components/HomeSections.vue'
import { data as counts } from './counts.data'

type Lab = { code: string; name: string; repo: string; topics: string; manual: string | null; pinout: null | { boards: { label: string }[] }; downloads: { text: string; link: string }[] }

const many = (n: number | undefined, word: string) => `${n ?? 0} ${word}${n === 1 ? '' : 's'}`

// The home page's section strip (counts from the pages), from lab.config.mts
function sections(lab: Lab) {
  return [
    { title: 'Experiments', meta: many(counts.experiments, 'experiment'), text: lab.topics, href: '/experiments/' },
    { title: 'Setup', meta: many(counts.setup, 'guide'), text: 'The tools this lab uses and which experiments need each one.', href: '/setup/' },
    ...(lab.pinout ? [{ title: 'Board pinout', meta: lab.pinout.boards.length > 2 ? `${lab.pinout.boards.length} boards` : lab.pinout.boards.map((b) => b.label).join(' · '), text: 'Every header pin and what the board wires to it, one button away on each experiment.', href: '/setup/pinout' }] : []),
    ...(lab.manual ? [{ title: 'Lab manual', meta: 'PDF', text: "The department's full manual, to print or read offline.", href: lab.manual, ext: true }] : []),
  ]
}

// The footer (home page only), from lab.config.mts
function footer(lab: Lab) {
  const downloads = [
    ...(lab.manual ? [{ text: 'Lab manual (PDF)', href: lab.manual, ext: true }] : []),
    ...lab.downloads.slice(0, 3).map((d) => ({ text: d.text, href: d.link, ext: true })),
  ]
  return {
    code: lab.code.toUpperCase(),
    name: lab.name,
    repo: lab.repo,
    columns: [
      { title: 'Course', links: [
        { text: 'Experiments', href: '/experiments/' },
        { text: 'Setup guide', href: '/setup/' },
        ...(lab.pinout ? [{ text: 'Board pinout', href: '/setup/pinout' }] : []),
      ] },
      ...(downloads.length ? [{ title: 'Downloads', links: downloads }] : []),
      { title: 'Project', links: [
        { text: 'All ECE labs', href: 'https://birzeit.me/', ext: true },
        { text: 'Source on GitHub', href: `https://github.com/${lab.repo}`, ext: true },
        { text: 'Report a problem', href: `https://github.com/${lab.repo}/issues`, ext: true },
      ] },
    ],
  }
}

export default {
  extends: DefaultTheme,
  Layout() {
    // The lab code (from lab.config.mts) keys "continue where you left off"
    const config = useData().theme.value.lab
    const { code: lab, pinout } = config
    return h(DefaultTheme.Layout, null, {
      'home-hero-actions-after': () => h(ContinueReading, { lab, mode: 'card' }),
      'home-features-after': () => h(HomeSections, { items: sections(config) }),
      'doc-before': () => h(JumpToProcedure),
      'layout-bottom': () => [
        h(RegisterSW),
        h(ContinueReading, { lab, mode: 'track' }),
        // The pinout sheet and its floating button, only when lab.config.mts lists boards
        ...(pinout?.boards?.length ? [h(PinoutPanel, { boards: pinout.boards, width: pinout.width })] : []),
        h(SiteFooter, footer(config)),
      ],
    })
  },
  enhanceApp({ app }) {
    app.component('ExperimentIndex', ExperimentIndex)
    app.component('Checklist', Checklist)
    app.component('RecordTable', RecordTable)
  },
} satisfies Theme
