// The fixtures backend/tests/scenario-test.cpp records (PP_SCENARIO_RECORD, written by
// backend/src/dev/frame_recorder.cpp): what each replay plays, and where it stops to take screenshots.
// The screens are stored by name, so nothing here decodes a FlatBuffer.
import fs from 'node:fs'
import path from 'node:path'
import type { Role } from './devices'
import { visualOptions } from './paths'

export interface FixtureScreen {
  type: string // MessageType: Host, Join, PartyPrep, MiniGame, Leaderboard, Pause, Connection
  sub: string // GameStateType for a MiniGame frame, PartyPrepType or LeaderboardType for those
  state: string // the server's state: PartyPrep, MiniGame or Leaderboard
  stage: string
  round_stage: string
  round: number
}

// [virtual ms, index into screens, base64 bytes]
export type FixtureFrame = [number, number, string]

export interface FixtureRecipient {
  role: Role
  name: string // as the backend stores it: browser-encoded for a player
  typed?: string // the plain name a person types into the join form
  roster_index?: number
  placement?: number
  inputs?: [number, number][] // [virtual ms, round] of each scripted input this bot sent
  frames: FixtureFrame[]
}

export interface Fixture {
  scenario: string
  game: string // the registry key
  camel: string // the frontend component folder
  fixture: 'basic' | 'crowd'
  local_only: boolean
  seed: number
  party_id: number
  placements: { name: string; placement: number }[]
  screens: FixtureScreen[]
  recipients: FixtureRecipient[]
}

export interface Job {
  file: string
  scenario: string
  game: string
  fixture: string
  recipient: number // index into Fixture.recipients
  role: Role
  // A file-safe label: host, p0 (basic), p0-longest, p15-last, p8-mid (crowd)
  label: string
  name: string // what a reader recognises: HOST or the typed name
}

export function loadFixture(file: string): Fixture {
  return JSON.parse(fs.readFileSync(file, 'utf8')) as Fixture
}

// The recipients a fixture is replayed for (docs/test-infrastructure-plan.md T2, "Recipients"): the
// host; for basic one player; for crowd the longest name (roster #1), the last place and the middle
// placement (in an elimination game a player knocked out mid-game, elsewhere mid-table).
function pickRecipients(fixture: Fixture): { index: number; label: string }[] {
  const picked = [{ index: fixture.recipients.findIndex((r) => r.role === 'host'), label: 'host' }]
  const players = fixture.recipients
    .map((r, index) => ({ r, index }))
    .filter(({ r }) => r.role === 'player')
    .sort((a, b) => (a.r.roster_index ?? 0) - (b.r.roster_index ?? 0))
  if (players.length === 0) return picked
  const tag = (p: (typeof players)[number], what: string) => ({
    index: p.index,
    label: `p${p.r.roster_index ?? 0}${what ? '-' + what : ''}`
  })
  if (fixture.fixture !== 'crowd') return [...picked, tag(players[0], '')]

  const chosen = new Set<number>()
  const take = (p: (typeof players)[number] | undefined, what: string) => {
    if (!p || chosen.has(p.index)) return
    chosen.add(p.index)
    picked.push(tag(p, what))
  }
  take(players[0], 'longest')
  const worst = Math.max(...players.map((p) => p.r.placement ?? 0))
  take(
    players.find((p) => (p.r.placement ?? 0) === worst && !chosen.has(p.index)),
    'last'
  )
  const middle = Math.ceil(players.length / 2)
  const byDistance = players
    .filter((p) => !chosen.has(p.index))
    .sort(
      (a, b) =>
        Math.abs((a.r.placement ?? 0) - middle) - Math.abs((b.r.placement ?? 0) - middle) ||
        (a.r.roster_index ?? 0) - (b.r.roster_index ?? 0)
    )
  take(byDistance[0], 'mid')
  return picked
}

function matchesRole(filter: string, role: Role, recipient: FixtureRecipient): boolean {
  if (filter === '') return true
  if (filter === 'host' || filter === 'player') return role === filter
  if (filter.startsWith('player:')) {
    const wanted = filter.slice('player:'.length)
    return role === 'player' && (recipient.typed === wanted || recipient.name === wanted)
  }
  throw new Error(`--role must be host, player or player:<name>, not "${filter}"`)
}

// Every replay of one role, after the run.ts filters. Fixtures of local_only games are skipped: only
// finished games are tested (docs/ui-requirements.md §2).
export function listJobs(role: Role): Job[] {
  const options = visualOptions()
  if (!fs.existsSync(options.fixturesDir)) return []
  const jobs: Job[] = []
  for (const entry of fs.readdirSync(options.fixturesDir).sort()) {
    if (!entry.endsWith('.json')) continue
    const file = path.join(options.fixturesDir, entry)
    const fixture = loadFixture(file)
    if (fixture.local_only) continue
    if (options.games.length > 0 && !options.games.includes(fixture.game)) continue
    if (options.fixture !== '' && fixture.fixture !== options.fixture) continue

    // Realtime watching plays exactly the recipient asked for, even one the suite doesn't pick
    const picks = options.realtime
      ? fixture.recipients.map((r, index) => ({
          index,
          label: r.role === 'host' ? 'host' : `p${r.roster_index ?? index}`
        }))
      : pickRecipients(fixture)
    for (const { index, label } of picks) {
      const recipient = fixture.recipients[index]
      if (recipient.role !== role || !matchesRole(options.role, role, recipient)) continue
      jobs.push({
        file,
        scenario: fixture.scenario,
        game: fixture.game,
        fixture: fixture.fixture,
        recipient: index,
        role,
        label,
        name: recipient.role === 'host' ? 'HOST' : (recipient.typed ?? recipient.name)
      })
    }
  }
  return options.realtime ? jobs.slice(0, 1) : jobs
}

// The docs/ui-requirements.md §3 key of a frame's screen, or null for a frame that isn't a screen of
// its own (the Host/Join ack, Pause, Connection). The lobby's PartyPrep subtypes are data updates of
// one screen; a MiniGame screen carries its round in a round game. A type a round game sends in its
// round-result stage and also outside it (ShellShufflePlayer: the cups, then "Correct!"; LaunchParty's
// result: each round's result, then the final results) shows two screens, so its round result gets a
// key of its own: `split` holds those types.
export function screenKey(
  role: Role,
  screen: FixtureScreen,
  split: Set<string> = new Set()
): string | null {
  switch (screen.type) {
    case 'PartyPrep':
      return `${role}/lobby`
    case 'MiniGame': {
      const round = screen.round > 0 ? `/r${screen.round}` : ''
      const result =
        screen.round_stage === 'ROUND_RESULT' && split.has(screen.sub) ? '/round-result' : ''
      return `${role}/minigame/${screen.sub}${round}${result}`
    }
    case 'Leaderboard':
      return `${role}/leaderboard/${screen.sub}`
    default:
      return null
  }
}

// The screen on show after each of a recipient's frames: a frame that isn't a screen of its own
// keeps the key before it (null only before the first screen)
export function screenKeys(fixture: Fixture, recipient: FixtureRecipient): (string | null)[] {
  const shown = recipient.frames.map(([, screen]) => fixture.screens[screen])
  const minigame = shown.filter((s) => s.type === 'MiniGame')
  const inRoundResult = new Set(
    minigame.filter((s) => s.round_stage === 'ROUND_RESULT').map((s) => s.sub)
  )
  const split = new Set(
    minigame
      .filter((s) => s.round_stage !== 'ROUND_RESULT' && inRoundResult.has(s.sub))
      .map((s) => s.sub)
  )
  const keys: (string | null)[] = []
  let current: string | null = null
  for (const screen of shown) {
    current = screenKey(recipient.role, screen, split) ?? current
    keys.push(current)
  }
  return keys
}

// The names every player typed: the party H3 accounts for (docs/ui-requirements.md §3)
export function playerNames(fixture: Fixture): string[] {
  return fixture.recipients
    .filter((r) => r.role === 'player')
    .map((r) => r.typed ?? decodeURIComponent(r.name))
}

export interface Checkpoint {
  key: string
  afterFrame: number // taken once this frame has been delivered, before the next one
  at: number // fixture ms when it's taken
  // How long the screen stays up after the checkpoint (fixture ms until the next screen; 0 for the
  // last one): the time H3 samples an auto-scrolling list over
  remaining: number
}

export interface CheckpointPlan {
  checkpoints: Checkpoint[]
  skipped: { key: string; reason: string }[]
}

// How long after its last frame a screen is captured, at most: long enough for its entrance animations
const SETTLE = 1000
// The last screen of the recording has no next frame to wait for
const FINAL_SETTLE = 2000

// Where a replay stops to sweep the devices: the last moment of each screen (§3), in round 1 and the
// last round. A checkpoint follows the last frame of the screen's last run that the app actually
// shows for a while: frames sent in the same instant as the next screen's first frame are never on
// screen. The lobby is the exception: a scenario starts its game at t=0, but a real lobby stays up
// until the host presses Start. A player's playing screen is also captured just before that
// player's first input in round 1 and the last round (`…/before-input`), while its controls show.
export function planCheckpoints(fixture: Fixture, recipient: FixtureRecipient): CheckpointPlan {
  const frames = recipient.frames
  const shown = frames.map(([, screen]) => fixture.screens[screen])
  const keys = screenKeys(fixture, recipient)

  // The time the screen showing after frame i gives way to another
  const until = (i: number) => {
    for (let j = i + 1; j < frames.length; j++) {
      if (keys[j] !== keys[i]) return frames[j][0]
    }
    return null
  }

  // The last run (consecutive frames) of each key
  const lastRun = new Map<string, { first: number; last: number }>()
  for (let i = 0; i < frames.length; i++) {
    const key = keys[i]
    if (key === null) continue
    const run = lastRun.get(key)
    if (run && run.last === i - 1) run.last = i
    else lastRun.set(key, { first: i, last: i })
  }

  const rounds = shown.filter((s) => s.type === 'MiniGame' && s.round > 0).map((s) => s.round)
  const checkedRounds = new Set(rounds.length > 0 ? [Math.min(...rounds), Math.max(...rounds)] : [])

  const plan: CheckpointPlan = { checkpoints: [], skipped: [] }
  for (const [key, run] of lastRun) {
    const round = /\/r(\d+)(\/|$)/.exec(key)
    if (round && !checkedRounds.has(Number(round[1]))) continue

    let afterFrame = -1
    for (let i = run.last; i >= run.first; i--) {
      if (i === frames.length - 1 || frames[i + 1][0] > frames[i][0]) {
        afterFrame = i
        break
      }
    }
    if (afterFrame < 0 && key.endsWith('/lobby')) afterFrame = run.last
    if (afterFrame < 0) {
      plan.skipped.push({
        key,
        reason:
          'no checkpoint of its own: another message follows in the same instant, so the page as it stands is captured under that later key'
      })
      continue
    }
    const t = frames[afterFrame][0]
    const at =
      afterFrame === frames.length - 1
        ? t + FINAL_SETTLE
        : t + Math.min(frames[afterFrame + 1][0] - t, SETTLE)
    const next = until(afterFrame)
    plan.checkpoints.push({
      key,
      afterFrame,
      at,
      remaining: next === null ? 0 : Math.max(0, next - at)
    })
  }

  plan.checkpoints.push(...beforeInput(recipient, shown, keys, checkedRounds, plan))
  plan.checkpoints.sort((a, b) => a.afterFrame - b.afterFrame || a.at - b.at)
  return plan
}

// The before-input checkpoints of a player: just before its first input in each checked round (a
// game without rounds: its first input), on the playing screen that input answers
function beforeInput(
  recipient: FixtureRecipient,
  shown: FixtureScreen[],
  keys: (string | null)[],
  checkedRounds: Set<number>,
  plan: CheckpointPlan
): Checkpoint[] {
  const inputs = recipient.inputs ?? []
  if (recipient.role !== 'player' || inputs.length === 0) return []
  const firsts: [number, number][] = []
  if (checkedRounds.size === 0) firsts.push(inputs[0])
  for (const round of [...checkedRounds].sort((a, b) => a - b)) {
    const first = inputs.find(([, r]) => r === round)
    if (first) firsts.push(first)
  }
  const checkpoints: Checkpoint[] = []
  for (const [t, round] of firsts) {
    let afterFrame = -1
    for (let i = recipient.frames.length - 1; i >= 0; i--) {
      if (recipient.frames[i][0] < t) {
        afterFrame = i
        break
      }
    }
    const key = afterFrame >= 0 ? keys[afterFrame] : null
    const screen = afterFrame >= 0 ? shown[afterFrame] : null
    const what = `the input at ${t} ms${round > 0 ? ` (round ${round})` : ''}`
    if (
      key === null ||
      screen === null ||
      screen.type !== 'MiniGame' ||
      screen.stage !== 'PLAYING' ||
      key.endsWith('/round-result')
    ) {
      plan.skipped.push({
        key: `${key ?? recipient.role}/before-input`,
        reason: `no before-input checkpoint for ${what}: the screen before it isn't a playing screen`
      })
      continue
    }
    if (plan.checkpoints.some((c) => c.key === key && c.afterFrame === afterFrame && c.at === t)) {
      plan.skipped.push({
        key: `${key}/before-input`,
        reason: `the same moment as \`${key}\`'s own checkpoint, which shows the controls of ${what}`
      })
      continue
    }
    checkpoints.push({ key: `${key}/before-input`, afterFrame, at: t, remaining: 0 })
  }
  return checkpoints
}
