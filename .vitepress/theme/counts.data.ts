// How many pages each folder holds (experiments, setup, ...), read at build time, for the home
// page's section strip (HomeSections.vue).
import { createContentLoader } from 'vitepress'

declare const data: Record<string, number>
export { data }

export default createContentLoader(['experiments/*.md', 'setup/*.md'], {
  transform(raw) {
    const out: Record<string, number> = {}
    for (const p of raw) {
      // A folder's index page, and the pinout sheet, which is a reference, not a setup step
      if (p.url.endsWith('/') || /\/setup\/pinout(\.html)?$/.test(p.url)) continue
      const folder = p.url.split('/')[1]
      out[folder] = (out[folder] ?? 0) + 1
    }
    return out
  },
})
