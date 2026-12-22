import './assets/main.css'

import { createApp } from 'vue'
import { createPinia } from 'pinia'

import App from './App.vue'
import router from './router'
import { isMobile } from '@/util/detectmobilebrowser'
import { applyPalette, PALETTE } from '@/stores/colorStore'

// The theme colours, before anything reads them (stores/colorStore.ts)
applyPalette(PALETTE)

// Keep the screen awake. The browser drops the lock whenever the page is hidden, so request it
// again each time it becomes visible.
const requestWakeLock = () => {
  navigator?.wakeLock?.request('screen').catch(() => {
    // not allowed right now (e.g. low battery mode); retried on the next visibility change
  })
}
requestWakeLock()
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') requestWakeLock()
})

// --vh is the visible viewport's height / 100, the fallback main.css uses where dvh isn't supported
const setViewportHeight = () => {
  document.documentElement.style.setProperty('--vh', `${window.innerHeight * 0.01}px`)
}
setViewportHeight()
window.addEventListener('resize', () => {
  // Small delay to ensure dimensions are updated
  setTimeout(setViewportHeight, 100)
})
window.addEventListener('orientationchange', () => setTimeout(setViewportHeight, 300))

// Ask a phone for portrait (a landscape phone gets the rotate overlay, components/shared/RotateOverlay.vue)
if (isMobile()) {
  try {
    // @ts-ignore - orientation.lock is not in all TypeScript definitions but is supported
    if (screen?.orientation?.lock) {
      // @ts-ignore
      screen.orientation.lock('portrait').catch(() => {
        // Not supported outside fullscreen on most browsers
      })
    }
  } catch {
    // orientation lock not available
  }
}

const app = createApp(App)

app.use(createPinia())
app.use(router)

const meta = document.createElement('meta')
meta.name = 'naive-ui-style'
document.head.appendChild(meta)

app.config.warnHandler = (msg, vm, trace) => {
  // Suppress only the "non-emits event listeners" warning
  if (msg.includes('Extraneous non-emits event listeners')) {
    return
  }
  // Log other warnings normally
  console.warn(msg, trace)
}

app.mount('#app')
