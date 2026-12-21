// One JSON record per replay (or static page) and project, written by the tests and read by sheets.ts
// for the contact sheets, the gallery and the report
import fs from 'node:fs'
import path from 'node:path'
import type { GroupId, Insets, Mode, Role } from './devices'
import { RECORDS_DIR } from './paths'

// docs/ui-requirements.md §5: hard checks fail (unless the known-issues ledger lists them), soft
// checks only warn
export const HARD_CHECKS = ['H1', 'H2', 'H3', 'H4', 'H5', 'H6', 'H7', 'H8', 'H9', 'H10'] as const
export const SOFT_CHECKS = ['S1', 'S2', 'S3', 'S4', 'S5', 'S6', 'S7'] as const
export type HardCheck = (typeof HARD_CHECKS)[number]
export type SoftCheck = (typeof SOFT_CHECKS)[number]
export type CheckId = HardCheck | SoftCheck

export function isHard(check: string): check is HardCheck {
  return (HARD_CHECKS as readonly string[]).includes(check)
}

// One element (or text) a check points at
export interface Offender {
  path: string // a short CSS path, also the cluster signature in the report: div.flex > span.name
  rect?: [number, number, number, number] // x, y, width, height in CSS px
  text?: string // a snippet of its text, or the player name for H3
  detail?: string // what's wrong with it: "312 px past the right edge"
}

export interface CheckResult {
  check: CheckId
  message: string
  offenders: Offender[] // the first few
  count: number // all offenders
}

// The audit of one screenshot: which checks applied there, which failed and which warned
export interface AuditRecord {
  applies: CheckId[]
  failures: CheckResult[] // hard checks
  warnings: CheckResult[] // soft checks
  mainHeadingPx: number // the largest visible font size (S4)
  ms: number // how long the audit took (real time)
}

// An uncaught exception or console.error (H5), with the screen and device it happened at
export interface PageError {
  message: string
  key: string
  device: string
}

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
  audit?: AuditRecord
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
  errors: PageError[] // uncaught exceptions and console.error: H5
  notes: string[] // unexpected external requests, uncached fonts, slow settles
  skipped: { key: string; reason: string }[]
  checkpoints: CheckpointRecord[]
  visitedKeys: string[] // every screen the replay showed, checkpointed or not (where H5 applied)
  baseDevice: string // the device the replay runs at between checkpoints
  enterJoins?: { ok: boolean; detail: string } // H10, on the join-enter page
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
