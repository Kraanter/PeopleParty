// The visual suite (docs/archive/test-infrastructure-plan.md T2, docs/ui-requirements.md). Run it through
// `npm run test:visual`, which records the fixtures first and builds the report afterwards.
import { defineConfig } from '@playwright/test'
import { GROUPS, projectUse, type GroupId } from './tests/visual/devices'
import { BASE_URL, PREVIEW_PORT } from './tests/visual/paths'

const workers = process.env.PP_VISUAL_WORKERS

export default defineConfig<{ groupId: GroupId }>({
  testDir: './tests/visual',
  outputDir: './test-results/playwright',
  fullyParallel: true,
  workers: workers ? Number(workers) : '50%',
  reporter: [['list']],
  timeout: 20 * 60_000,
  use: {
    baseURL: BASE_URL,
    locale: 'en-US',
    timezoneId: 'Europe/Amsterdam',
    colorScheme: 'light',
    serviceWorkers: 'block'
  },
  // A production build: no VueDevTools overlay, and the Plausible script it injects is stubbed. The
  // port is pinned because the lobby's QR code and "Join now at" show it.
  webServer: {
    command: `npm run build-only && npm run preview -- --port ${PREVIEW_PORT} --strictPort`,
    url: BASE_URL,
    reuseExistingServer: process.env.PP_VISUAL_REUSE_SERVER === '1',
    timeout: 180_000,
    stdout: 'ignore'
  },
  // One project per device group: its devices share one browser context, resized in place. The
  // audit-* projects prove the checks on synthetic pages (audit.spec.ts) in both engines.
  projects: [
    ...GROUPS.map((g) => ({
      name: g.id,
      testMatch: g.role === 'host' ? /host\.spec\.ts$/ : /player\.spec\.ts$/,
      use: { ...projectUse(g), groupId: g.id }
    })),
    ...(['chromium', 'webkit'] as const).map((browserName) => ({
      name: `audit-${browserName}`,
      testMatch: /audit\.spec\.ts$/,
      use: { browserName }
    }))
  ]
})
