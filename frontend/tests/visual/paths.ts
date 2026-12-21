// Where the visual suite reads and writes, and the options run.ts hands to the tests through PP_VISUAL_*
import path from 'node:path'
import { fileURLToPath } from 'node:url'

export const FRONTEND_DIR = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
export const REPO_DIR = path.resolve(FRONTEND_DIR, '..')
export const VISUAL_DIR = path.join(FRONTEND_DIR, 'test-results/visual')
export const SHOTS_DIR = path.join(VISUAL_DIR, 'shots')
export const RECORDS_DIR = path.join(VISUAL_DIR, 'records')
export const SHEETS_DIR = path.join(VISUAL_DIR, 'sheets')
export const FONT_CACHE_DIR = path.join(FRONTEND_DIR, 'node_modules/.cache/pp-visual/fonts')

export const PREVIEW_PORT = 4173
export const BASE_URL = `http://localhost:${PREVIEW_PORT}`

export interface VisualOptions {
  fixturesDir: string
  games: string[] // registry keys; empty = every finished game
  fixture: string // basic, crowd or '' for both
  role: string // host, player, player:<typed name> or ''
  realtime: boolean
  device: string // realtime only
}

export function visualOptions(): VisualOptions {
  const env = process.env
  return {
    fixturesDir: env.PP_VISUAL_FIXTURES || path.join(VISUAL_DIR, 'fixtures'),
    games: (env.PP_VISUAL_GAME || '').split(',').filter((g) => g !== ''),
    fixture: env.PP_VISUAL_FIXTURE || '',
    role: env.PP_VISUAL_ROLE || '',
    realtime: env.PP_VISUAL_REALTIME === '1',
    device: env.PP_VISUAL_DEVICE || ''
  }
}

// A screen key as a file name: host/minigame/ShellShuffleRoundResult/r1 → host__minigame__…__r1
export function slug(key: string): string {
  return key.replace(/\//g, '__').replace(/[^A-Za-z0-9_.-]/g, '-')
}
