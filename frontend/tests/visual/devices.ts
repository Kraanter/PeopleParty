// The test devices of docs/ui-requirements.md §1, as data. Devices of one engine and role share one
// browser context (one Playwright project per group), resized in place at every checkpoint: layout
// doesn't depend on DPR, so a group's user agent, touch support and DPR come from one preset.
import { devices as presets, type PlaywrightTestOptions } from '@playwright/test'

export type GroupId = 'host' | 'iphone' | 'ipad' | 'android' | 'desktop-player' | 'edge' | 'app'
export type Role = 'host' | 'player'
// tab: a browser tab; edge: Android gesture navigation drawing under the gesture bar; app: an iPhone
// Home Screen app with no Safari bars (§1, "System bars and safe areas")
export type Mode = 'tab' | 'edge' | 'app'
// Which rules of docs/ui-requirements.md §4–§5 a device is checked against: a host screen, a phone in
// portrait, a phone in landscape (only the rotate overlay), a tablet or a desktop joiner (the phone
// column)
export type Context = 'host' | 'phone' | 'landscape' | 'tablet' | 'desktop'

export interface Insets {
  top: number
  bottom: number
}

export interface Device {
  id: string
  width: number
  height: number
  mode: Mode
  insets: Insets
  context: Context
}

export interface Group {
  id: GroupId
  role: Role
  browserName: 'chromium' | 'webkit'
  // The Playwright preset (playwright-core 1.65) that supplies the user agent, touch and DPR
  preset: string
  // A different user agent than the preset's: the iPad sends the Mac one by default
  userAgentPreset?: string
  deviceScaleFactor?: number
  // WebKit reports navigator.maxTouchPoints 0 even with touch on; a real iPhone or iPad reports 5,
  // which isMobile()'s iPadOS fallback reads (src/util/detectmobilebrowser.ts)
  maxTouchPoints?: number
  // The first device is the base size the replay runs at between checkpoints
  devices: Device[]
}

const NO_INSETS: Insets = { top: 0, bottom: 0 }

function tab(context: Context, id: string, width: number, height: number): Device {
  return { id, width, height, mode: 'tab', insets: NO_INSETS, context }
}

export const GROUPS: Group[] = [
  {
    id: 'host',
    role: 'host',
    browserName: 'chromium',
    preset: 'Desktop Chrome',
    deviceScaleFactor: 1,
    devices: [
      tab('host', 'tv-1080', 1920, 1080),
      tab('host', 'win-laptop', 1536, 731),
      tab('host', 'macbook', 1470, 765),
      // A MacBook Air 13" at its default 1470×956, fullscreen below the 37 px notch strip
      tab('host', 'macbook-full', 1470, 919),
      tab('host', 'old-laptop', 1366, 635),
      tab('host', 'tv-720', 1280, 720),
      tab('host', 'proj-4x3', 1024, 768),
      tab('host', 'tv-4k', 3840, 2160),
      tab('host', 'ultrawide', 2560, 947)
    ]
  },
  {
    id: 'iphone',
    role: 'player',
    browserName: 'webkit',
    preset: 'iPhone 15',
    maxTouchPoints: 5,
    devices: [
      tab('phone', 'iphone-15', 393, 659),
      tab('phone', 'iphone-se', 375, 548),
      tab('phone', 'iphone-x', 375, 635),
      tab('phone', 'iphone-max', 440, 763),
      tab('landscape', 'iphone-15-land', 734, 343)
    ]
  },
  {
    id: 'ipad',
    role: 'player',
    browserName: 'webkit',
    preset: 'iPad (gen 11)',
    userAgentPreset: 'Desktop Safari',
    maxTouchPoints: 5,
    devices: [tab('tablet', 'ipad', 656, 944)]
  },
  {
    id: 'android',
    role: 'player',
    browserName: 'chromium',
    preset: 'Galaxy S24',
    devices: [
      tab('phone', 'galaxy-s24', 360, 652),
      tab('phone', 'galaxy-s8', 360, 612),
      tab('phone', 'galaxy-a55', 480, 912),
      tab('phone', 'pixel-9', 360, 732),
      tab('phone', 'zoomed-320', 320, 530),
      tab('landscape', 'galaxy-s24-land', 732, 280)
    ]
  },
  {
    id: 'desktop-player',
    role: 'player',
    browserName: 'chromium',
    preset: 'Desktop Chrome',
    deviceScaleFactor: 1,
    devices: [tab('desktop', 'win-laptop', 1536, 731), tab('desktop', 'macbook', 1470, 765)]
  },
  {
    // The tab viewport plus the 24 px gesture bar the page now draws under: Pixel 9 732 + 24,
    // Galaxy S24 780 − 24 (status bar) − 56 (address bar)
    id: 'edge',
    role: 'player',
    browserName: 'chromium',
    preset: 'Pixel 9',
    devices: [
      {
        id: 'pixel-9-edge',
        width: 360,
        height: 756,
        mode: 'edge',
        insets: { top: 0, bottom: 24 },
        context: 'phone'
      },
      {
        id: 'galaxy-s24-edge',
        width: 360,
        height: 700,
        mode: 'edge',
        insets: { top: 0, bottom: 24 },
        context: 'phone'
      }
    ]
  },
  {
    // The full screen, emulated in Chromium: WebKit has no safe-area override
    id: 'app',
    role: 'player',
    browserName: 'chromium',
    preset: 'iPhone 15',
    devices: [
      {
        id: 'iphone-15-app',
        width: 393,
        height: 852,
        mode: 'app',
        insets: { top: 59, bottom: 34 },
        context: 'phone'
      },
      {
        id: 'iphone-x-app',
        width: 375,
        height: 812,
        mode: 'app',
        insets: { top: 44, bottom: 34 },
        context: 'phone'
      },
      {
        id: 'iphone-se-app',
        width: 375,
        height: 667,
        mode: 'app',
        insets: { top: 20, bottom: 0 },
        context: 'phone'
      }
    ]
  }
]

export function group(id: GroupId): Group {
  const found = GROUPS.find((g) => g.id === id)
  if (!found) throw new Error(`Unknown device group ${id}`)
  return found
}

// The group a device id runs in for a role (win-laptop and macbook are in both host and player groups)
export function groupOfDevice(deviceId: string, role: Role): Group {
  const found = GROUPS.find((g) => g.role === role && g.devices.some((d) => d.id === deviceId))
  if (!found) throw new Error(`No ${role} device "${deviceId}" (docs/ui-requirements.md §1)`)
  return found
}

function preset(name: string) {
  const found = presets[name]
  if (!found)
    throw new Error(`Playwright has no device preset "${name}" (docs/ui-requirements.md §1)`)
  return found
}

// The context options of a group's Playwright project
export function projectUse(g: Group): Partial<PlaywrightTestOptions> & {
  browserName: 'chromium' | 'webkit'
} {
  // defaultBrowserType isn't a context option: the group's engine decides
  // eslint-disable-next-line @typescript-eslint/no-unused-vars
  const { defaultBrowserType, ...options } = preset(g.preset)
  const base = g.devices[0]
  return {
    ...options,
    browserName: g.browserName,
    userAgent: g.userAgentPreset ? preset(g.userAgentPreset).userAgent : options.userAgent,
    deviceScaleFactor: g.deviceScaleFactor ?? options.deviceScaleFactor,
    viewport: { width: base.width, height: base.height }
  }
}

// Every preset must exist: a renamed preset in a Playwright update fails loudly, not silently
for (const g of GROUPS) {
  preset(g.preset)
  if (g.userAgentPreset) preset(g.userAgentPreset)
}
