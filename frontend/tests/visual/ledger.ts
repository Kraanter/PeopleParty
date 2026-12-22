// The known-issues ledger (docs/archive/test-infrastructure-plan.md, T3): every hard-check failure the
// frontend has today, so the suite is green against it and red on anything else. An entry is one
// contact sheet (fixture, recipient, screen) and one check, with the devices it fails at.
//
// Each (fixture, recipient, screen, device, check) of a run is:
//   known   a failure the ledger lists                       green
//   NEW     a failure the ledger doesn't list                red
//   FIXED   listed, audited in this run, and passing         red, until the entry is removed
//   STALE   listed, but never audited in an unfiltered run   red (a renamed screen, or a check that
//           doesn't apply there)
import fs from 'node:fs'
import path from 'node:path'
import prettier from 'prettier'
import { GROUPS, group as groupOf } from './devices'
import { FRONTEND_DIR } from './paths'
import { HARD_CHECKS, isHard, type CheckResult, type HardCheck, type ReplayRecord } from './records'

export const LEDGER_PATH = path.join(FRONTEND_DIR, 'tests/visual/known-issues.json')
export const UNTRIAGED = 'untriaged'

const ABOUT = [
  "The visual suite's known-issues ledger: the frontend backlog of hard-check failures (docs/archive/test-infrastructure-plan.md, T3; the checks are docs/ui-requirements.md §5).",
  'One entry per contact sheet (fixture, recipient, screen) and check, with the devices it fails at. A failure without an entry is NEW and a listed one that passes is FIXED: both make npm run test:visual red.',
  'Never add an entry to turn a real failure green outside a triage, and never for a new game\'s own screens: a newly finished game gets entries only for shared causes, with the note the other games carry (the verify-ui skill). --record-ledger adds the NEW failures (note "untriaged"); --prune-ledger removes FIXED and STALE ones.',
  'The ledger knows that a check fails on a screen at a device, not why: a second cause on an already failing screen stays known until the first is fixed. The report\'s "Failures by cause" shows what fails.'
]

export interface LedgerEntry {
  fixture: string // the scenario (shell_shuffle_crowd), or "pages"
  recipient: string // host, p0, p0-longest, p15-last, p8-mid, or the page's label
  screen: string // the screen key
  check: HardCheck
  devices: string[]
  note: string
}

export interface Tuple {
  fixture: string
  recipient: string
  screen: string
  device: string
  check: HardCheck
}

export type Outcome = 'known' | 'NEW' | 'FIXED' | 'STALE'

export interface Failure extends Tuple {
  game: string
  group: string
  result: CheckResult
  outcome: 'known' | 'NEW'
  note?: string
}

export interface Listed extends Tuple {
  note: string
}

export interface Evaluation {
  failures: Failure[] // known and NEW
  fixed: Listed[]
  stale: Listed[]
  outcomes: Map<string, Outcome> // by tupleId
  entries: LedgerEntry[]
  invalid: string[] // problems with the ledger file
  full: boolean // an unfiltered run: STALE is judged
}

export const tupleId = (t: Tuple) => [t.fixture, t.recipient, t.screen, t.device, t.check].join('|')
const entryId = (e: Pick<LedgerEntry, 'fixture' | 'recipient' | 'screen' | 'check'>) =>
  [e.fixture, e.recipient, e.screen, e.check].join('|')

// Device ids in docs/ui-requirements.md §1 order: a ledger entry lists them this way
const DEVICE_ORDER = [...new Set(GROUPS.flatMap((g) => g.devices.map((d) => d.id)))]

export function loadLedger(): { entries: LedgerEntry[]; invalid: string[] } {
  if (!fs.existsSync(LEDGER_PATH)) return { entries: [], invalid: [] }
  const invalid: string[] = []
  let parsed: unknown
  try {
    parsed = JSON.parse(fs.readFileSync(LEDGER_PATH, 'utf8'))
  } catch (error) {
    return { entries: [], invalid: [`known-issues.json doesn't parse: ${String(error)}`] }
  }
  const raw = (parsed as { entries?: unknown }).entries
  if (!Array.isArray(raw))
    return { entries: [], invalid: ['known-issues.json has no "entries" array'] }
  const entries: LedgerEntry[] = []
  const seen = new Set<string>()
  raw.forEach((value, i) => {
    const e = value as Partial<LedgerEntry>
    const where = `known-issues.json entry ${i + 1}`
    const strings = ['fixture', 'recipient', 'screen', 'note'] as const
    if (strings.some((k) => typeof e[k] !== 'string' || (k !== 'note' && e[k] === ''))) {
      invalid.push(`${where}: fixture, recipient, screen and note must be strings`)
      return
    }
    if (typeof e.check !== 'string' || !isHard(e.check)) {
      invalid.push(`${where}: "${String(e.check)}" is not a hard check (${HARD_CHECKS.join(' ')})`)
      return
    }
    if (!Array.isArray(e.devices) || e.devices.length === 0) {
      invalid.push(`${where}: devices must list at least one device`)
      return
    }
    const unknown = e.devices.filter((d) => !DEVICE_ORDER.includes(d))
    if (unknown.length > 0) {
      invalid.push(`${where}: unknown device(s) ${unknown.join(', ')} (docs/ui-requirements.md §1)`)
      return
    }
    const id = entryId(e as LedgerEntry)
    if (seen.has(id)) {
      invalid.push(
        `${where}: a second entry for ${e.fixture} ${e.recipient} ${e.screen} ${e.check}`
      )
      return
    }
    seen.add(id)
    entries.push(e as LedgerEntry)
  })
  return { entries, invalid }
}

export async function writeLedger(entries: LedgerEntry[]) {
  const sorted = entries
    .map((e) => ({
      ...e,
      devices: [...new Set(e.devices)].sort(
        (a, b) => DEVICE_ORDER.indexOf(a) - DEVICE_ORDER.indexOf(b)
      )
    }))
    .sort(
      (a, b) =>
        a.fixture.localeCompare(b.fixture) ||
        a.recipient.localeCompare(b.recipient) ||
        a.screen.localeCompare(b.screen) ||
        HARD_CHECKS.indexOf(a.check) - HARD_CHECKS.indexOf(b.check)
    )
    .map(({ fixture, recipient, screen, check, devices, note }) => ({
      fixture,
      recipient,
      screen,
      check,
      devices,
      note
    }))
  const text = JSON.stringify({ about: ABOUT, entries: sorted }, null, 2)
  const options = (await prettier.resolveConfig(LEDGER_PATH)) ?? {}
  fs.writeFileSync(LEDGER_PATH, await prettier.format(text, { ...options, parser: 'json' }))
}

interface Audited extends Tuple {
  game: string
  group: string
}

// What a run checked, and what failed: per shot, the hard checks that applied there; H5 at every
// screen a replay showed, on each device of its group; H10 on the join-enter page
function collect(records: ReplayRecord[]) {
  const audited = new Map<string, Audited>()
  const failures = new Map<string, Audited & { result: CheckResult }>()
  const fail = (t: Audited, result: CheckResult) => {
    const id = tupleId(t)
    audited.set(id, t)
    const known = failures.get(id)
    if (!known) {
      failures.set(id, { ...t, result: { ...result, offenders: [...result.offenders] } })
      return
    }
    // A second page error at the same screen and device
    known.result.offenders.push(...result.offenders)
    known.result.count += result.count
  }
  for (const r of records) {
    const base = { fixture: r.scenario, recipient: r.label, game: r.game, group: r.group }
    for (const c of r.checkpoints) {
      for (const shot of c.shots) {
        if (!shot.audit) continue
        for (const check of shot.audit.applies) {
          if (!isHard(check) || check === 'H5') continue
          const t: Audited = { ...base, screen: c.key, device: shot.device, check }
          audited.set(tupleId(t), t)
        }
        for (const f of shot.audit.failures) {
          if (isHard(f.check))
            fail({ ...base, screen: c.key, device: shot.device, check: f.check }, f)
        }
      }
    }
    for (const key of r.visitedKeys) {
      for (const d of groupOf(r.group).devices) {
        const t: Audited = { ...base, screen: key, device: d.id, check: 'H5' }
        audited.set(tupleId(t), t)
      }
    }
    for (const e of r.errors) {
      fail(
        { ...base, screen: e.key, device: e.device, check: 'H5' },
        {
          check: 'H5',
          message: e.message,
          offenders: [{ path: e.message.slice(0, 160) }],
          count: 1
        }
      )
    }
    if (r.enterJoins) {
      const t: Audited = {
        ...base,
        screen: `${r.role}/page/${r.label}`,
        device: r.baseDevice,
        check: 'H10'
      }
      audited.set(tupleId(t), t)
      if (!r.enterJoins.ok) {
        fail(t, {
          check: 'H10',
          message: r.enterJoins.detail,
          offenders: [{ path: 'Enter in the name field' }],
          count: 1
        })
      }
    }
  }
  return { audited, failures }
}

export function evaluate(
  records: ReplayRecord[],
  ledger: LedgerEntry[],
  full: boolean,
  invalid: string[] = []
): Evaluation {
  const { audited, failures } = collect(records)
  const listed = new Map<string, Listed>()
  for (const e of ledger) {
    for (const device of e.devices) {
      const t = {
        fixture: e.fixture,
        recipient: e.recipient,
        screen: e.screen,
        device,
        check: e.check
      }
      listed.set(tupleId(t), { ...t, note: e.note })
    }
  }
  const evaluation: Evaluation = {
    failures: [],
    fixed: [],
    stale: [],
    outcomes: new Map(),
    entries: ledger,
    invalid,
    full
  }
  for (const [id, f] of failures) {
    const entry = listed.get(id)
    const outcome = entry ? 'known' : 'NEW'
    evaluation.outcomes.set(id, outcome)
    evaluation.failures.push({ ...f, outcome, note: entry?.note })
  }
  for (const [id, entry] of listed) {
    if (failures.has(id)) continue
    if (audited.has(id)) {
      evaluation.outcomes.set(id, 'FIXED')
      evaluation.fixed.push(entry)
    } else if (full) {
      evaluation.outcomes.set(id, 'STALE')
      evaluation.stale.push(entry)
    }
  }
  return evaluation
}

export function isRed(e: Evaluation): boolean {
  return (
    e.invalid.length > 0 ||
    e.failures.some((f) => f.outcome === 'NEW') ||
    e.fixed.length > 0 ||
    e.stale.length > 0
  )
}

// --record-ledger: every NEW failure becomes (part of) an entry, "untriaged"
export function recordNew(e: Evaluation): LedgerEntry[] {
  const entries = new Map(
    e.entries.map((entry) => [entryId(entry), { ...entry, devices: [...entry.devices] }])
  )
  for (const f of e.failures) {
    if (f.outcome !== 'NEW') continue
    const id = entryId(f)
    const entry = entries.get(id)
    if (entry) entry.devices.push(f.device)
    else {
      entries.set(id, {
        fixture: f.fixture,
        recipient: f.recipient,
        screen: f.screen,
        check: f.check,
        devices: [f.device],
        note: UNTRIAGED
      })
    }
  }
  return [...entries.values()]
}

// --prune-ledger: FIXED and STALE devices leave their entries; an entry with none left goes
export function pruneFixed(e: Evaluation): LedgerEntry[] {
  const gone = new Set([...e.fixed, ...e.stale].map(tupleId))
  return e.entries
    .map((entry) => ({
      ...entry,
      devices: entry.devices.filter((device) => !gone.has(tupleId({ ...entry, device })))
    }))
    .filter((entry) => entry.devices.length > 0)
}
