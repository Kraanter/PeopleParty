// People Party chaos client: a host plus N bots over real WebSockets, playing one minigame with
// random valid input while the host pauses/resumes at random and a bot drops and resumes.
// It checks no game outcomes: it exits non-zero when the server dies, refuses a step, or a game
// never reaches the leaderboard. Meant to run against sanitizer builds (see sanitizer-run.sh).
//
//   npm run chaos -- --game launch_party [--players 4] [--loops 1] [--host-leave last]
//
// Start the backend from backend/ (it scans src/minigames relative to the working directory),
// and connect through `localhost` so local-only games (unscrambled) are offered too.
import { parseArgs } from 'node:util'
import type { Message } from '../../frontend/src/flatbuffers/messageClass.js'
import { BotBrain, createRng, type Rng } from './bots.mjs'
import {
  close,
  connect,
  leaderboardHostSkip,
  pause,
  readHost,
  readJoin,
  readLeaderboard,
  readMiniGame,
  readPause,
  readResume,
  readSettings,
  send,
  setRounds,
  startGame,
  toggleMiniGame,
  type Conn
} from './protocol.mjs'

const CLOSE_PARTY_ENDED = 4000
const CLOSE_HOST_LEFT = 4003

const USAGE = `Usage: npm run chaos -- --game <snake_key> [options]

  --game <key>          minigame folder name, e.g. launch_party (required)
  --players <n>         number of bot players (default 4)
  --loops <n>           games to play (default 1)
  --host-leave <when>   last | every | never: when the host leaves (close 4003) mid-minigame
                        instead of finishing (default last; every = a fresh party per loop)
  --leave-window <s>    the host leaves 0..s seconds after the minigame starts (default 20)
  --timeout <s>         max seconds per loop to reach the leaderboard (default 300)
  --seed <n>            seed for the client's random choices (default: random, printed)
  --url <url>           backend base URL (default ws://localhost:7899)
  --quiet               only print failures and the final result`

// ---------------------------------------------------------------------------------------------
// Arguments
// ---------------------------------------------------------------------------------------------

function parseOptions() {
  let values
  try {
    values = parseArgs({
      options: {
        game: { type: 'string' },
        players: { type: 'string', default: '4' },
        loops: { type: 'string', default: '1' },
        'host-leave': { type: 'string', default: 'last' },
        'leave-window': { type: 'string', default: '20' },
        timeout: { type: 'string', default: '300' },
        seed: { type: 'string' },
        url: { type: 'string', default: 'ws://localhost:7899' },
        quiet: { type: 'boolean', default: false },
        help: { type: 'boolean', default: false }
      }
    }).values
  } catch (error) {
    usage((error as Error).message)
  }
  if (values.help) {
    console.log(USAGE)
    process.exit(0)
  }
  const int = (name: string, raw: string | undefined, min: number) => {
    const n = Number(raw)
    if (!Number.isInteger(n) || n < min) usage(`--${name} must be an integer >= ${min}`)
    return n
  }
  if (!values.game) usage('--game is required')
  const hostLeave = values['host-leave']
  if (hostLeave !== 'last' && hostLeave !== 'every' && hostLeave !== 'never') {
    usage('--host-leave must be last, every or never')
  }
  return {
    game: values.game!,
    players: int('players', values.players, 1),
    loops: int('loops', values.loops, 1),
    hostLeave: hostLeave as 'last' | 'every' | 'never',
    leaveWindowMs: int('leave-window', values['leave-window'], 0) * 1000,
    timeoutMs: int('timeout', values.timeout, 1) * 1000,
    seed: values.seed !== undefined ? int('seed', values.seed, 0) : Math.floor(Math.random() * 2 ** 31),
    url: values.url!.replace(/\/+$/, ''),
    quiet: values.quiet!
  }
}

function usage(message: string): never {
  console.error(`chaos: ${message}\n\n${USAGE}`)
  process.exit(2)
}

const options = parseOptions()
const rng: Rng = createRng(options.seed)
const startedAt = Date.now()

// ---------------------------------------------------------------------------------------------
// Logging, failing, timing
// ---------------------------------------------------------------------------------------------

function elapsed(): string {
  return `${((Date.now() - startedAt) / 1000).toFixed(1)}s`.padStart(7)
}

function log(message: string) {
  if (!options.quiet) console.log(`[chaos ${elapsed()}] ${message}`)
}

function fail(reason: string): never {
  console.error(`[chaos ${elapsed()}] FAIL (${options.game}, seed ${options.seed}): ${reason}`)
  process.exit(1)
}

const sleep = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms))

/** Sleeps up to `ms`, returning early once `stopped()` turns true. */
async function nap(ms: number, stopped: () => boolean) {
  const end = Date.now() + ms
  while (!stopped() && Date.now() < end) await sleep(Math.min(100, end - Date.now()))
}
const between = (min: number, max: number) => min + rng() * (max - min)

async function until(condition: () => boolean, timeoutMs: number, what: string) {
  const deadline = Date.now() + timeoutMs
  while (!condition()) {
    if (Date.now() > deadline) fail(`timed out after ${timeoutMs / 1000}s waiting for ${what}`)
    await sleep(25)
  }
}

function onUnexpectedClose(conn: Conn, code: number) {
  const hint = code === 1006 ? ': the server is gone (crashed or killed?)' : ''
  fail(`${conn.label} socket closed unexpectedly with code ${code}${hint}`)
}

async function open(path: string, label: string, onMessage: (m: Message) => void): Promise<Conn> {
  try {
    return await connect(`${options.url}${path}`, label, onMessage, onUnexpectedClose)
  } catch (error) {
    return fail(`${(error as Error).message}. Is the backend running?`)
  }
}

// ---------------------------------------------------------------------------------------------
// Party: one host plus the bots
// ---------------------------------------------------------------------------------------------

interface Bot {
  name: string
  conn: Conn
  token: string
  brain: BotBrain
  resumed?: boolean
}

interface LoopState {
  miniGameSeen: boolean
  podium: boolean
}

interface Party {
  roomId: number
  host: Conn
  bots: Bot[]
  games: string[]
  settingsReceived: number
  paused: boolean
  loop: LoopState
}

async function createParty(): Promise<Party> {
  let ack: { roomId: number } | undefined
  const party = {
    games: [],
    settingsReceived: 0,
    paused: false,
    loop: { miniGameSeen: false, podium: false }
  } as unknown as Party

  party.host = await open('/host', 'HOST', (m) => {
    ack ??= readHost(m)
    const games = readSettings(m)
    if (games) {
      party.games = games
      party.settingsReceived++
    }
    const paused = readPause(m)
    if (paused !== undefined) party.paused = paused
    if (readMiniGame(m)) party.loop.miniGameSeen = true
    if (readLeaderboard(m)?.podium) party.loop.podium = true
  })
  await until(() => ack !== undefined && party.settingsReceived > 0, 5000, 'the Host ack and settings')
  party.roomId = ack!.roomId

  if (!party.games.includes(options.game)) {
    const offered = party.games.length ? party.games.join(', ') : 'none'
    fail(
      `minigame "${options.game}" is not offered (offered: ${offered}). Run the backend from ` +
        `backend/, and connect through localhost for local-only games`
    )
  }

  party.bots = []
  for (let i = 1; i <= options.players; i++) {
    party.bots.push(await joinBot(party, `Bot${i}`))
  }
  log(`party ${party.roomId}: host + ${party.bots.length} bots connected`)
  return party
}

async function joinBot(party: Party, name: string): Promise<Bot> {
  const bot = { name, token: '' } as Bot
  bot.brain = new BotBrain(rng, (bytes) => send(bot.conn, bytes))
  let join: { success: boolean; token: string } | undefined
  bot.conn = await open(`/join/${party.roomId}/${name}`, name, (m) => {
    join ??= readJoin(m)
    const mg = readMiniGame(m)
    if (mg) bot.brain.onMiniGame(mg)
  })
  await until(() => join !== undefined, 5000, `the Join ack for ${name}`)
  if (!join!.success) fail(`${name} was refused by the party`)
  bot.token = join!.token
  return bot
}

/** Closes the bot's socket (a lost connection) and reattaches it through /resume. */
async function dropAndResume(party: Party, bot: Bot) {
  log(`${bot.name} drops`)
  close(bot.conn, 1000)
  await sleep(between(1000, 5000)) // well inside the 15 s player grace period

  let resume: { success: boolean } | undefined
  bot.conn = await open(`/resume/${party.roomId}/${bot.token}`, bot.name, (m) => {
    resume ??= readResume(m)
    const mg = readMiniGame(m)
    if (mg) bot.brain.onMiniGame(mg)
  })
  await until(() => resume !== undefined, 5000, `the Resume ack for ${bot.name}`)
  if (!resume!.success) fail(`${bot.name}'s resume was rejected`)
  log(`${bot.name} resumed`)
}

// ---------------------------------------------------------------------------------------------
// One loop: configure, start, play with chaos, then finish or leave
// ---------------------------------------------------------------------------------------------

async function playLoop(party: Party, loop: number, leave: boolean) {
  const label = `loop ${loop}/${options.loops}`
  party.loop = { miniGameSeen: false, podium: false }

  // Only this game, one round (resent every loop: skipping a game bumps the round count)
  for (const game of party.games) send(party.host, toggleMiniGame(game, game === options.game))
  send(party.host, setRounds(1))
  send(party.host, startGame())

  await until(() => party.loop.miniGameSeen || party.loop.podium, 15000, `${label}: the minigame to start`)
  if (!party.loop.miniGameSeen) {
    fail(`${label}: the leaderboard came before any minigame state. Does ${options.players} fit the player limits?`)
  }
  const gameStartedAt = Date.now()
  log(`${label}: ${options.game} started`)

  let stop = false
  const leaveAt = gameStartedAt + between(0, options.leaveWindowMs)
  const stopped = () => stop || party.loop.podium || (leave && Date.now() >= leaveAt)
  const pauses = pauseChaos(party, stopped)
  const drop = dropChaos(party, stopped)

  if (leave) {
    await until(() => party.loop.podium || Date.now() >= leaveAt, options.timeoutMs, `${label}: the host leave time`)
    stop = true
    await drop // never leave while a bot is between drop and resume: its resume would be refused
    await hostLeave(party, label, gameStartedAt)
    return
  }

  await until(() => party.loop.podium, options.timeoutMs, `${label}: the leaderboard (podium)`)
  stop = true
  await Promise.all([pauses, drop])
  log(`${label}: podium after ${((Date.now() - gameStartedAt) / 1000).toFixed(1)}s`)

  const settingsBefore = party.settingsReceived
  send(party.host, leaderboardHostSkip())
  await until(() => party.settingsReceived > settingsBefore, 5000, `${label}: the lobby after the skip`)
}

/** Up to 3 random host pauses, each held 0.5-3 s. Always resumes what it paused. */
async function pauseChaos(party: Party, stopped: () => boolean) {
  for (let i = 0; i < 3; i++) {
    await nap(between(2000, 15000), stopped)
    if (stopped()) return
    const hold = between(500, 3000)
    log(`host pauses for ${(hold / 1000).toFixed(1)}s`)
    send(party.host, pause(true))
    await sleep(hold)
    send(party.host, pause(false))
  }
}

/** One random bot drops and resumes at a random moment of the minigame. */
async function dropChaos(party: Party, stopped: () => boolean) {
  await nap(between(0, 20000), stopped)
  if (stopped()) return
  await dropAndResume(party, party.bots[Math.floor(rng() * party.bots.length)])
}

async function hostLeave(party: Party, label: string, gameStartedAt?: number) {
  const at = gameStartedAt === undefined ? '' : ` ${((Date.now() - gameStartedAt) / 1000).toFixed(1)}s into the minigame`
  log(`${label}: host leaves (close ${CLOSE_HOST_LEFT})${at}${party.loop.podium ? ' (podium)' : ''}`)
  for (const bot of party.bots) bot.conn.expectClose = true
  close(party.host, CLOSE_HOST_LEFT)
  await until(() => party.bots.every((bot) => bot.conn.closeCode !== undefined), 5000, `${label}: the bots to be disconnected`)
  for (const bot of party.bots) {
    if (bot.conn.closeCode !== CLOSE_PARTY_ENDED) {
      fail(`${bot.name} was closed with ${bot.conn.closeCode}, expected ${CLOSE_PARTY_ENDED} (party ended)`)
    }
  }
}

/** A fresh host must still get a party after everything above. */
async function livenessCheck() {
  let ack: { roomId: number } | undefined
  const probe = await open('/host', 'liveness probe', (m) => (ack ??= readHost(m)))
  await until(() => ack !== undefined, 5000, 'a Host ack from the liveness probe')
  close(probe, CLOSE_HOST_LEFT)
}

// ---------------------------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------------------------

async function main() {
  if (typeof WebSocket === 'undefined') fail('needs a global WebSocket: use Node 22 or newer')
  log(
    `game ${options.game}, ${options.players} bots, ${options.loops} loop(s), host-leave ${options.hostLeave}, ` +
      `seed ${options.seed}, ${options.url}`
  )

  let party: Party | undefined
  for (let loop = 1; loop <= options.loops; loop++) {
    const leave = options.hostLeave === 'every' || (options.hostLeave === 'last' && loop === options.loops)
    party ??= await createParty()
    await playLoop(party, loop, leave)
    if (leave) party = undefined
  }
  if (party) await hostLeave(party, 'end')

  await livenessCheck()
  console.log(`[chaos ${elapsed()}] PASS ${options.game}: ${options.loops} loop(s), seed ${options.seed}`)
  process.exit(0)
}

// A throw inside a socket event handler would otherwise end the process with a bare stack trace
process.on('uncaughtException', (error) => fail(`client error: ${error.stack || error}`))
main().catch((error) => fail(`client error: ${(error as Error).stack || error}`))
