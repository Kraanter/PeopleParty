import { fileURLToPath, URL } from 'node:url'

import { defineConfig, type Plugin } from 'vite'
import vue from '@vitejs/plugin-vue'
import VueDevTools from 'vite-plugin-vue-devtools'
import { visualizer } from 'rollup-plugin-visualizer'

// Plausible analytics, injected into `vite build` output only so dev page loads aren't
// counted as peopleparty.nl visits. Must be `async`, not `defer`: deferred scripts run in
// document order together with module scripts, so a slow or unreachable analytics server
// would hold back /src/main.ts (and the whole app) until the request times out.
const plausibleAnalytics = (): Plugin => ({
  name: 'plausible-analytics',
  apply: 'build',
  transformIndexHtml: () => [
    {
      tag: 'script',
      attrs: {
        async: true,
        'data-domain': 'peopleparty.nl',
        src: 'https://plausible.siemgerritsen.nl/js/script.js'
      },
      injectTo: 'head'
    }
  ]
})

// https://vitejs.dev/config/
export default defineConfig(({ mode }) => ({
  plugins: [
    vue(),
    VueDevTools(),
    plausibleAnalytics(),
    // Only runs on `npm run build:analyze` (vite build --mode analyze) so a normal
    // build/CI/Docker run stays untouched.
    ...(mode === 'analyze'
      ? [visualizer({ filename: 'dist/stats.html', gzipSize: true, brotliSize: true, open: true })]
      : [])
  ],
  resolve: {
    alias: {
      '@': fileURLToPath(new URL('./src', import.meta.url))
    }
  },
  server: {
    proxy: {
      '/confetti': {
        target: 'ws://localhost:7899/',
        rewrite: (path) => path.replace(/^\/confetti/, ''),
        ws: true
      }
    }
  },
  build: {
    rollupOptions: {
      output: {
        manualChunks(id) {
          // Vite's own tiny dynamic-import runtime helper. Left unhandled, Rollup can
          // hoist its canonical definition into whichever named vendor chunk below is
          // also one of its consumers (pixi.js/vue3-pixi use dynamic import internally),
          // which then forces the entry chunk to eagerly import that entire vendor
          // chunk on every page load — defeating the point of splitting it out.
          if (id.includes('vite/preload-helper')) {
            return 'vite-runtime'
          }
          const normalizedId = id.replace(/\\/g, '/')
          if (normalizedId.includes('node_modules/pixi.js/')) {
            return 'pixi'
          }
          if (normalizedId.includes('node_modules/naive-ui/')) {
            return 'naive-ui'
          }
        }
      }
    }
  }
}))
