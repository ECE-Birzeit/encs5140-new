// https://vitepress.dev/guide/custom-theme
import { h } from 'vue'
import type { Theme } from 'vitepress'
import { useData } from 'vitepress'
import DefaultTheme from 'vitepress/theme'
import './custom.css'

import RegisterSW from './components/RegisterSW.vue'
import JumpToProcedure from './components/JumpToProcedure.vue'
import ContinueReading from './components/ContinueReading.vue'
import ExperimentList from './components/ExperimentList.vue'
import Checklist from './components/Checklist.vue'
import RecordTable from './components/RecordTable.vue'
import PinoutPanel from './components/PinoutPanel.vue'

export default {
  extends: DefaultTheme,
  Layout() {
    // The lab code (from lab.config.mts) keys "continue where you left off"
    const { code: lab, pinout } = useData().theme.value.lab
    return h(DefaultTheme.Layout, null, {
      'home-hero-actions-after': () => h(ContinueReading, { lab, mode: 'card' }),
      'doc-before': () => h(JumpToProcedure),
      'layout-bottom': () => [
        h(RegisterSW),
        h(ContinueReading, { lab, mode: 'track' }),
        // The pinout sheet and its floating button, only when lab.config.mts lists boards
        ...(pinout?.boards?.length ? [h(PinoutPanel, { boards: pinout.boards, width: pinout.width })] : []),
      ],
    })
  },
  enhanceApp({ app }) {
    app.component('ExperimentList', ExperimentList)
    app.component('Checklist', Checklist)
    app.component('RecordTable', RecordTable)
  },
} satisfies Theme
