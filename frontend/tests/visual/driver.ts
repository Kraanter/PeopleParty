// Replays a recorded fixture through the real app (docs/test-infrastructure-plan.md, T2). The page
// starts the way a person starts it, its WebSocket is answered by page.routeWebSocket with the
// recorded frames, and the fake clock (page.clock) is advanced to each frame's recorded time, so the
// app's timers, rAF loops and interpolation behave as in real time, only faster. No app code is
// involved in the injection: the only hook is GameManager's data-view.
import type { BrowserContext, CDPSession, Page, Request, WebSocketRoute } from '@playwright/test'
import { group as groupOf, type Device, type Group, type GroupId, type Role } from './devices'
import {
  loadFixture,
  planCheckpoints,
  playerNames,
  screenKeys,
  type Checkpoint,
  type Fixture,
  type FixtureRecipient,
  type Job
} from './fixtures'
import { sweep, type SweepTarget } from './checkpoint'
import { collectErrors } from './checks'
import { debug } from './debug'
import { writeRecord, type CheckpointRecord, type PageError, type ReplayRecord } from './records'
import { h3Screen } from './screens'
import { visualOptions } from './paths'
import {
  EPOCH,
  installStubs,
  instantScrollScript,
  maxTouchPointsScript,
  seededRandomScript
} from './stubs'

// The server's heartbeat period (backend/src/util/connection.h). The recorder leaves empty frames out,
// but the app's watchdog resumes after 12 s of silence on the page clock (confettiStore.ts).
const HEARTBEAT = 5000
// GameManager.vue mounts a minigame's view through a 500 ms debounce on its game name
const MOUNT_DEBOUNCE = 500
// The page clock right after install: timers only fire when the driver advances it
const CLOCK_START = 1000
const RANDOM_SEED = 2026
// Requests a screenshot waits for. Media is left out: the host's soundtrack streams for as long as it plays.
const WAITED_RESOURCES = new Set([
  'document',
  'script',
  'stylesheet',
  'image',
  'font',
  'fetch',
  'xhr'
])

const realWait = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms))

export type SocketPolicy =
  | { kind: 'accept'; path: string } // the replay's one socket, at exactly this path
  | { kind: 'refuse' } // a failed join: the backend answers the upgrade with HTTP 400

// One page in one project's browser context: the clock, the socket, the device size and the
// settling a screenshot needs
export class Session {
  readonly errors: PageError[] = []
  readonly problems: string[] = []
  readonly notes: string[] = []
  readonly group: Group
  device: Device
  now = CLOCK_START // the page clock, ms after EPOCH (fake clock only)
  socket: WebSocketRoute | null = null
  finished = false
  // The screen on show (docs/ui-requirements.md §3), which a page error is attributed to (H5)
  currentKey: string
  readonly visitedKeys = new Set<string>()
  // Every socket the page tried to open (H10 checks the join's)
  readonly socketPaths: string[] = []

  private cdp: CDPSession | null = null
  private inflight = new Set<Request>()
  private heartbeatDue = Infinity
  private barrier: { due: number; view: string } | null = null
  private socketOpened: () => void = () => {}
  readonly opened = new Promise<void>((resolve) => (this.socketOpened = resolve))

  constructor(
    readonly page: Page,
    readonly context: BrowserContext,
    groupId: GroupId,
    readonly realtime: boolean,
    private policy: SocketPolicy
  ) {
    this.group = groupOf(groupId)
    this.device = this.group.devices[0]
    this.currentKey = `${this.group.role}/lobby`
  }

  showing(key: string) {
    this.currentKey = key
    this.visitedKeys.add(key)
  }

  async prepare() {
    const { page, context } = this
    await installStubs(context, this.group.browserName, this.notes)
    await context.addInitScript(seededRandomScript(RANDOM_SEED))
    if (!this.realtime) await context.addInitScript(instantScrollScript())
    if (this.group.maxTouchPoints) {
      await context.addInitScript(maxTouchPointsScript(this.group.maxTouchPoints))
    }
    collectErrors(page, (message) =>
      this.errors.push({ message, key: this.currentKey, device: this.device.id })
    )
    page.on('request', (request) => {
      if (WAITED_RESOURCES.has(request.resourceType())) this.inflight.add(request)
    })
    page.on('requestfinished', (request) => this.inflight.delete(request))
    page.on('requestfailed', (request) => this.inflight.delete(request))
    if (this.group.devices.some((d) => d.mode !== 'tab')) {
      this.cdp = await context.newCDPSession(page)
    }
    await page.routeWebSocket('**/confetti/**', (ws) => this.onSocket(ws))
    if (!this.realtime) {
      await page.clock.install({ time: EPOCH })
      await page.clock.pauseAt(EPOCH + CLOCK_START)
    }
  }

  private onSocket(ws: WebSocketRoute) {
    const path = new URL(ws.url()).pathname
    this.socketPaths.push(path)
    if (this.policy.kind === 'refuse') {
      // A real refusal never opens; the app handles both the same way (no session: listener(false))
      ws.close({ code: 1006, reason: 'refused by the visual suite' })
      return
    }
    if (this.socket !== null || path !== this.policy.path) {
      this.problems.push(
        `unexpected socket ${path}` + (this.socket ? ' (a second one: a reconnect or resume)' : '')
      )
      ws.close({ code: 4001, reason: 'unexpected socket' })
      return
    }
    this.socket = ws
    ws.onMessage(() => {}) // the page's inputs go nowhere
    ws.onClose((code) => {
      if (!this.finished) this.problems.push(`the page closed its socket (code ${code})`)
    })
    this.socketOpened()
  }

  // Opens a route and waits (real time) until its component has mounted: routes are lazy chunks that
  // can arrive after the load event, and a timer they start before the driver's next clock advance
  // would otherwise never fire on the paused clock. Then a few real frames, for the browser's own
  // autofocus (the join form's first code box), which lands on a rendering frame: done before any
  // clock advance, the focus always ends where the app's timers put it.
  async goto(url: string) {
    await this.page.goto(url)
    const ready = url.startsWith('/host') ? '#partyButton' : '#partyCode'
    await this.page.locator(ready).first().waitFor({ state: 'attached', timeout: 15_000 })
    await realWait(150)
    await this.applyInsets(this.device)
  }

  // Opens the join form with a code in its link (as the lobby's QR code does), and types `name` into
  // it the way a person does. In WebKit the form's start sometimes goes wrong, and a fresh navigation
  // is then retried:
  // - the name field doesn't appear: the app ran before its stylesheet applied, a listed bug
  //   (docs/known-bugs.md, "frontend: on iPhone the join form can break when the stylesheet loads
  //   late"). That start's page errors move into the note, so H5 doesn't depend on the race;
  // - under the paused clock, the browser's autofocus takes the typed text into the first code box.
  async openJoinForm(code: string, name?: string) {
    const field = this.page.getByPlaceholder('Username')
    for (let attempt = 1; ; attempt++) {
      const errorsBefore = this.errors.length
      await this.goto(`/join?code=${code}`)
      await this.advance(200) // the code's 50 ms debounce, then the name field fades in
      let trouble = ''
      if ((await field.count()) === 0) {
        trouble = 'the name field never appeared'
      } else if (name !== undefined) {
        await field.fill(name)
        const codes = await this.page
          .locator('#partyCode')
          .evaluateAll((inputs) =>
            inputs.map((input) => (input as HTMLInputElement).value).join('')
          )
        if ((await field.inputValue()) !== name || codes !== code) {
          trouble = 'the typed name went elsewhere'
        }
      }
      if (trouble === '') return
      if (attempt === 3) throw new Error(`join form: ${trouble}, three times`)
      const dropped = this.errors.splice(errorsBefore).map((e) => e.message)
      this.notes.push(
        `join form: ${trouble}; retried with a fresh navigation` +
          (dropped.length > 0 ? ` (its page errors: ${dropped.join(' | ')})` : '')
      )
    }
  }

  // Advances the page clock, stopping for the heartbeats and the minigame mount on the way. In
  // realtime mode the page runs on real time, so this only waits.
  async advance(ms: number) {
    if (this.realtime) {
      await realWait(ms)
      return
    }
    const end = this.now + ms
    debug('advance', this.now, '→', end)
    while (this.now < end) {
      const stop = Math.min(end, this.heartbeatDue, this.barrier?.due ?? Infinity)
      if (stop > this.now) {
        await this.page.clock.runFor(stop - this.now)
        this.now = stop
      }
      if (this.now >= this.heartbeatDue) await this.send(Buffer.alloc(0))
      if (this.barrier && this.now >= this.barrier.due) await this.waitForMount(this.barrier.view)
    }
  }

  async send(bytes: Buffer) {
    if (!this.socket) throw new Error('send before the page opened its socket')
    this.socket.send(bytes)
    // Orders the delivery before the next clock call: the mock dispatches the message synchronously
    await this.page.evaluate(() => 0)
    this.heartbeatDue = this.realtime ? Infinity : this.now + HEARTBEAT
  }

  // The minigame's view mounts once the debounce has fired and its chunk has loaded (real time)
  expectMount(view: string) {
    this.barrier = { due: this.now + MOUNT_DEBOUNCE, view }
  }

  private async waitForMount(view: string) {
    this.barrier = null
    debug('wait for mount', view)
    try {
      await this.page
        .locator(`[data-view="${view}"]`)
        .waitFor({ state: 'attached', timeout: 15_000 })
    } catch {
      const found = await this.page.locator('[data-view]').first().getAttribute('data-view', {
        timeout: 100
      })
      throw new Error(
        `the minigame view ${view} never mounted (GameManager.vue data-view: ${found ?? 'none'})`
      )
    }
  }

  async setDevice(device: Device) {
    const flipped = device.width > device.height !== this.device.width > this.device.height
    await this.page.setViewportSize({ width: device.width, height: device.height })
    await this.applyInsets(device)
    this.device = device
    await realWait(60) // ResizeObserver delivers on a real rendering frame
    // main.ts updates --vh 100 ms after a resize and 300 ms after an orientation change
    await this.advance(flipped ? 350 : 120)
  }

  private async applyInsets(device: Device) {
    if (!this.cdp) return
    await this.cdp.send('Emulation.setSafeAreaInsetsOverride', {
      insets: { top: device.insets.top, bottom: device.insets.bottom, left: 0, right: 0 }
    })
  }

  private async poll(
    where: string,
    done: () => Promise<boolean> | boolean,
    limit: number,
    what: () => string
  ) {
    const deadline = Date.now() + limit
    while (Date.now() < deadline) {
      if (await done()) return
      await realWait(20)
    }
    this.notes.push(`settle (${where}): ${what()}`)
  }

  // Everything a screenshot of "the screen as it stands" needs: no request in flight, fonts and
  // images loaded, finite CSS animations and Vue transitions run to their end, scrolling stopped.
  // `where` names the screen in the notes.
  async settle(where: string) {
    const { page } = this
    where = `${where} @ ${this.device.id}`
    debug('settle', where)
    await this.poll(
      where,
      () => this.inflight.size === 0,
      10_000,
      () => `requests still in flight: ${[...this.inflight].map((r) => r.url()).join(', ')}`
    )
    // Bounded: a font request that never finishes would hold document.fonts.ready forever
    debug('settle: requests done')
    const fonts = page.evaluate(() => document.fonts.ready.then(() => true)).catch(() => false)
    if (!(await Promise.race([fonts, realWait(10_000).then(() => false)]))) {
      this.notes.push(`settle (${where}): fonts still loading after 10 s`)
    }
    await this.poll(
      where,
      () => page.evaluate(() => [...document.images].every((image) => image.complete)),
      10_000,
      () => 'images still loading'
    )
    debug('settle: fonts and images done')
    for (let pass = 0; pass < 2; pass++) {
      // CSS runs on real time while the page clock runs ahead of it
      await page.evaluate(() => {
        for (const animation of document.getAnimations()) {
          const end = animation.effect?.getComputedTiming().endTime
          if (
            typeof end === 'number' &&
            Number.isFinite(end) &&
            animation.playState !== 'finished'
          ) {
            animation.finish()
          }
        }
      })
      await realWait(30)
      await this.advance(34) // two rAFs: Vue's transition classes, a Pixi redraw
    }
    debug('settle: animations done')
    let last = ''
    await this.poll(
      where,
      async () => {
        const position = await page.evaluate(() => {
          let sum = 0
          for (const element of document.querySelectorAll('*')) {
            sum += element.scrollTop + element.scrollLeft
          }
          return `${window.scrollX},${window.scrollY},${sum}`
        })
        const stable = position === last
        last = position
        return stable
      },
      3_000,
      () => 'still scrolling'
    )
  }
}

function viewName(fixture: Fixture, role: Role) {
  return `${fixture.camel}/${role === 'host' ? 'Host' : 'Player'}`
}

async function startPage(session: Session, fixture: Fixture, recipient: FixtureRecipient) {
  const { page } = session
  debug('start', recipient.role, recipient.typed ?? recipient.name)
  if (recipient.role === 'host') {
    await session.goto('/host')
    await session.advance(300)
    await page.getByRole('button', { name: 'Host a party!' }).click()
  } else {
    debug('join form')
    await session.openJoinForm(
      String(fixture.party_id),
      recipient.typed ?? decodeURI(recipient.name)
    )
    await session.advance(50)
    debug('click join')
    await page.locator('#joinButton').click()
  }
  let timer: ReturnType<typeof setTimeout> | undefined
  const timeout = new Promise<never>((_, reject) => {
    timer = setTimeout(() => reject(new Error('the page never opened its socket')), 15_000)
  })
  try {
    await Promise.race([session.opened, timeout])
  } finally {
    clearTimeout(timer)
  }
}

// Plays every frame at its recorded time. A checkpoint holds the replay while it sweeps the devices;
// the rest of the recording then shifts by that pause, so every frame keeps its spacing.
async function playFrames(
  session: Session,
  fixture: Fixture,
  recipient: FixtureRecipient,
  checkpoints: Checkpoint[],
  onCheckpoint: (checkpoint: Checkpoint) => Promise<void>
) {
  const byFrame = new Map<number, Checkpoint[]>()
  for (const checkpoint of checkpoints) {
    byFrame.set(checkpoint.afterFrame, [...(byFrame.get(checkpoint.afterFrame) ?? []), checkpoint])
  }
  const keys = screenKeys(fixture, recipient)
  const base = session.now
  const view = viewName(fixture, recipient.role)
  let offset = 0
  let miniGameFrames = 0
  for (let i = 0; i < recipient.frames.length; i++) {
    const [t, screenIndex, bytes] = recipient.frames[i]
    const due = base + offset + t
    if (due > session.now) await session.advance(due - session.now)
    await session.send(Buffer.from(bytes, 'base64'))
    const key = keys[i]
    if (key !== null) session.showing(key)

    const screen = fixture.screens[screenIndex]
    if (screen.type === 'MiniGame') {
      // GameManager's watch on its data isn't immediate: the first MiniGame frame mounts GameManager,
      // the second sets the game name, and the view mounts after the debounce
      if (++miniGameFrames === 2) session.expectMount(view)
    } else if (screen.type === 'PartyPrep' || screen.type === 'Leaderboard') {
      miniGameFrames = 0
    }

    for (const checkpoint of (byFrame.get(i) ?? []).sort((a, b) => a.at - b.at)) {
      debug('checkpoint', checkpoint.key)
      const at = base + offset + checkpoint.at
      if (at > session.now) await session.advance(at - session.now)
      const before = session.now
      await onCheckpoint(checkpoint)
      offset += session.now - before
    }
  }
}

// Plays the frames on real time, to watch. It still checks that the minigame view mounts (the same
// rule as playFrames, without stopping the replay for it), and prints the page errors at the end.
async function playRealtime(session: Session, fixture: Fixture, recipient: FixtureRecipient) {
  const view = viewName(fixture, recipient.role)
  const start = Date.now()
  const heartbeat = setInterval(() => session.socket?.send(Buffer.alloc(0)), HEARTBEAT)
  const mounts: Promise<void>[] = []
  let miniGameFrames = 0
  try {
    for (const [t, screenIndex, bytes] of recipient.frames) {
      const wait = start + t - Date.now()
      if (wait > 0) await realWait(wait)
      session.socket?.send(Buffer.from(bytes, 'base64'))
      const screen = fixture.screens[screenIndex]
      if (screen.type === 'MiniGame') {
        if (++miniGameFrames === 2) {
          const mounted = session.page
            .locator(`[data-view="${view}"]`)
            .waitFor({ state: 'attached', timeout: MOUNT_DEBOUNCE + 15_000 })
            .catch(() => {
              session.problems.push(`the minigame view ${view} never mounted`)
            })
          mounts.push(mounted)
        }
      } else if (screen.type === 'PartyPrep' || screen.type === 'Leaderboard') {
        miniGameFrames = 0
      }
    }
    await Promise.all(mounts)
    await realWait(3000)
  } finally {
    clearInterval(heartbeat)
  }
  const mounted = session.problems.length === 0 ? `${view} mounted` : `${view} did not mount`
  console.log(`realtime: ${mounted}, ${session.errors.length} page error(s)`)
  for (const error of session.errors) console.log(`  ${error.message}`)
}

function newRecord(
  base: Pick<ReplayRecord, 'kind' | 'scenario' | 'game' | 'fixture' | 'label' | 'name' | 'role'>,
  groupId: GroupId
): ReplayRecord {
  return {
    ...base,
    group: groupId,
    status: 'failed',
    problems: [],
    errors: [],
    notes: [],
    skipped: [],
    checkpoints: [],
    visitedKeys: [],
    baseDevice: groupOf(groupId).devices[0].id,
    durationMs: 0
  }
}

async function finish(session: Session, record: ReplayRecord, started: number, failure: unknown) {
  session.finished = true
  if (failure) session.problems.push(failure instanceof Error ? failure.message : String(failure))
  record.problems = session.problems
  record.errors = session.errors
  record.visitedKeys = [...session.visitedKeys]
  record.notes = [...new Set(session.notes)]
  record.status = session.problems.length === 0 ? 'passed' : 'failed'
  record.durationMs = Date.now() - started
  if (!session.realtime) writeRecord(record)
  if (record.status === 'failed') throw new Error(record.problems.join('\n'))
}

async function checkpointInto(
  session: Session,
  record: ReplayRecord,
  target: SweepTarget,
  extra: Partial<CheckpointRecord> = {}
) {
  const before = session.now
  const shots = await sweep(session, target)
  const entry: CheckpointRecord = {
    key: target.key,
    afterFrame: -1,
    at: 0,
    pausedMs: 0,
    shots,
    ...extra
  }
  entry.pausedMs = session.now - before
  record.checkpoints.push(entry)
}

// One recipient of one fixture in one project
export async function replayJob(job: Job, page: Page, context: BrowserContext, groupId: GroupId) {
  const started = Date.now()
  const options = visualOptions()
  const fixture = loadFixture(job.file)
  const recipient = fixture.recipients[job.recipient]
  const path =
    recipient.role === 'host'
      ? '/confetti/host'
      : `/confetti/join/${fixture.party_id}/${recipient.name}`
  const session = new Session(page, context, groupId, options.realtime, { kind: 'accept', path })
  const record = newRecord(
    {
      kind: 'replay',
      scenario: job.scenario,
      game: job.game,
      fixture: job.fixture,
      label: job.label,
      name: job.name,
      role: job.role
    },
    groupId
  )
  let failure: unknown = null
  try {
    if (options.realtime && options.device) {
      const device = session.group.devices.find((d) => d.id === options.device)
      if (device) session.device = device
    }
    await session.prepare()
    if (options.realtime) {
      await page.setViewportSize({ width: session.device.width, height: session.device.height })
    }
    await startPage(session, fixture, recipient)
    if (options.realtime) {
      await playRealtime(session, fixture, recipient)
    } else {
      const plan = planCheckpoints(fixture, recipient)
      record.skipped = plan.skipped
      const names = playerNames(fixture)
      await playFrames(session, fixture, recipient, plan.checkpoints, (checkpoint) =>
        checkpointInto(
          session,
          record,
          {
            scenario: record.scenario,
            label: record.label,
            key: checkpoint.key,
            role: recipient.role,
            names,
            h3: h3Screen(fixture.game, checkpoint.key) !== null,
            remaining: checkpoint.remaining
          },
          { afterFrame: checkpoint.afterFrame, at: checkpoint.at }
        )
      )
    }
  } catch (error) {
    failure = error
  }
  await finish(session, record, started, failure)
}

// A page without a fixture (docs/ui-requirements.md §4): `show` brings it to the state to capture,
// and may hand back a driver-level check's result (H10)
export async function staticPage(
  label: string,
  role: Role,
  page: Page,
  context: BrowserContext,
  groupId: GroupId,
  policy: SocketPolicy,
  show: (session: Session) => Promise<void | Pick<ReplayRecord, 'enterJoins'>>
) {
  const started = Date.now()
  const session = new Session(page, context, groupId, false, policy)
  const record = newRecord(
    { kind: 'page', scenario: 'pages', game: '', fixture: '', label, name: label, role },
    groupId
  )
  let failure: unknown = null
  const key = `${role}/page/${label}`
  session.showing(key)
  try {
    await session.prepare()
    const result = await show(session)
    if (result) Object.assign(record, result)
    await checkpointInto(session, record, {
      scenario: record.scenario,
      label,
      key,
      role,
      names: [],
      h3: false,
      remaining: 0
    })
  } catch (error) {
    failure = error
  }
  await finish(session, record, started, failure)
}
