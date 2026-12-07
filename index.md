---
# The home page. $code, $name and $tagline are filled in from lab.config.mts, so this file rarely
# needs editing. Below the hero, the section strip and the footer come from theme/index.ts.
layout: home

hero:
  name: $code
  text: $name
  tagline: $tagline
  image:
    src: /favicon.svg
    alt: $code
  actions:
    - theme: brand
      text: Start the experiments
      link: /experiments/
    - theme: alt
      text: Setup guide
      link: /setup/
---
