// One JSON record per replay (or static page) and project, written by the tests and read by sheets.ts
// for the contact sheets, the gallery and the report
import fs from 'node:fs'
import path from 'node:path'
import type { GroupId, Insets, Mode, Role } from './devices'
import { RECORDS_DIR } from './paths'

export interface ShotRecord {
  group: GroupId
  device: string
  width: number
  height: number
  mode: Mode
  insets: Insets
  file: string // relative to test-results/visual
  sha1: string
  pageMs: number // the fake clock when it was taken, ms after the clock's epoch
}

export interface CheckpointRecord {
  key: string // docs/ui-requirements.md §3, e.g. host/minigame/ShellShuffleRoundResult/r1
  afterFrame: number
  at: number // fixture ms
  pausedMs: number // how long the device sweep held the replay
  shots: ShotRecord[]
}

export interface ReplayRecord {
  kind: 'replay' | 'page'
  scenario: string // the fixture's scenario, or "pages"
  game: string
  fixture: string
  label: string
  name: string
  role: Role
  group: GroupId
  status: 'passed' | 'failed'
  problems: string[] // harness failures: the replay couldn't be driven
  errors: string[] // uncaught exceptions and console.error: T3's H5
  notes: string[] // unexpected external requests, uncached fonts, slow settles
  skipped: { key: string; reason: string }[]
  checkpoints: CheckpointRecord[]
  durationMs: number
}

export function recordPath(record: Pick<ReplayRecord, 'scenario' | 'label' | 'group'>): string {
  return path.join(RECORDS_DIR, `${record.scenario}--${record.label}--${record.group}.json`)
}

export function writeRecord(record: ReplayRecord) {
  fs.mkdirSync(RECORDS_DIR, { recursive: true })
  fs.writeFileSync(recordPath(record), JSON.stringify(record, null, 2))
}

export function readRecords(): ReplayRecord[] {
  if (!fs.existsSync(RECORDS_DIR)) return []
  return fs
    .readdirSync(RECORDS_DIR)
    .filter((f) => f.endsWith('.json'))
    .sort()
    .map((f) => JSON.parse(fs.readFileSync(path.join(RECORDS_DIR, f), 'utf8')) as ReplayRecord)
}
