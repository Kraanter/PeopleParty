// What a chaos bot sends back for each minigame state it receives: random but *valid* input.
// The point is to keep every minigame moving with realistic traffic, not to fuzz the server:
// malformed frames or mismatched union tags crash it today regardless of threading.
import type * as flatbuffers from 'flatbuffers'
import {
  BusinessBailoutPlayerInputPayload,
  BusinessBailoutPlayerPayload,
  CrazyCountingPlayerInputPayload,
  CrazyCountingPlayerUpdatePayload,
  FB_RPSChoice,
  GameStateType,
  HighwayHustlePlayerPayload,
  Input,
  JoystickDataPayload,
  JoystickEventPayload,
  JoystickEventType,
  LaunchPartyLightsPayload,
  LaunchPartyPlayerInputPayload,
  MarbleManiaPlayerInputPayload,
  MarbleManiaPlayerPayload,
  MemoryMixerGridPayload,
  MemoryMixerPlayerInputPayload,
  MiniGamePayloadType,
  RPSBracketPlayerInputPayload,
  RPSBracketPlayerPayload,
  RightOnTimePayload,
  ShellShufflePlayerInputPayload,
  ShellShufflePlayerPayload,
  TeambasedPongPlayerPayload,
  UnscrambledPlayerInputPayload,
  UnscrambledPlayerPayload
} from '../../frontend/src/flatbuffers/messageClass.js'
import { miniGameInput } from './protocol.mjs'

export type Rng = () => number

/** mulberry32: small seeded PRNG so a run's client-side choices can be repeated with --seed. */
export function createRng(seed: number): Rng {
  let a = seed >>> 0
  return () => {
    a = (a + 0x6d2b79f5) >>> 0
    let t = a
    t = Math.imul(t ^ (t >>> 15), t | 1)
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61)
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296
  }
}

const MARBLE_MANIA_PLACEMENT = 0
const MEMORY_MIXER_GUESS = 1
const SHELL_SHUFFLE_GUESS = 2

type Build = (b: flatbuffers.Builder) => flatbuffers.Offset

export class BotBrain {
  private lastSent = 0
  private keys = new Set<string>() // one-shot actions already taken (or scheduled)
  private marks = new Map<string, number>() // per-minigame timestamps and random thresholds
  private timers: ReturnType<typeof setTimeout>[] = []
  private minigame = ''

  constructor(
    private rng: Rng,
    private sendBytes: (bytes: Uint8Array) => void
  ) {}

  /** Forget everything about the current minigame (a new one is being introduced). */
  reset() {
    this.timers.forEach(clearTimeout)
    this.timers = []
    this.keys.clear()
    this.marks.clear()
    this.lastSent = 0
  }

  onMiniGame(mg: MiniGamePayloadType) {
    this.minigame = mg.minigame() || ''
    const now = Date.now()

    switch (mg.gamestatetype()) {
      case GameStateType.MiniGameIntroduction:
        this.reset()
        break

      case GameStateType.BusinessBailoutPlayer: {
        const p: BusinessBailoutPlayerPayload = mg.gamestatepayload(new BusinessBailoutPlayerPayload())
        // ~1.5% per 100 ms update: most bots bail somewhere in the first 10 s or so
        if (!p.locked() && p.value() > 0 && this.chance(0.015)) {
          this.once('bb-bail', 0, GameStateType.BusinessBailoutPlayerInput, (b) =>
            BusinessBailoutPlayerInputPayload.createBusinessBailoutPlayerInputPayload(b, true)
          )
        }
        break
      }

      case GameStateType.CrazyCountingPlayerUpdate: {
        // The backend tags this payload with the wrong union value; reading by object ignores it
        const p: CrazyCountingPlayerUpdatePayload = mg.gamestatepayload(
          new CrazyCountingPlayerUpdatePayload()
        )
        if (p.submitted()) break
        const first = this.mark('cc-first', () => now)
        const submitAfter = this.mark('cc-submit-after', () => this.between(3000, 20000))
        if (now - first >= submitAfter) {
          this.once('cc-submit', 0, GameStateType.CrazyCountingPlayerInput, (b) =>
            CrazyCountingPlayerInputPayload.createCrazyCountingPlayerInputPayload(b, Input.Submit)
          )
        } else if (this.throttled(400)) {
          // every input triggers a fresh update, so the throttle also prevents a feedback loop
          const input = this.chance(0.7) ? Input.Increase : Input.Decrease
          this.input(GameStateType.CrazyCountingPlayerInput, (b) =>
            CrazyCountingPlayerInputPayload.createCrazyCountingPlayerInputPayload(b, input)
          )
        }
        break
      }

      case GameStateType.HighwayHustlePlayer: {
        const p: HighwayHustlePlayerPayload = mg.gamestatepayload(new HighwayHustlePlayerPayload())
        if (p.isDead() || !this.throttled(150)) break
        if (this.chance(0.15)) {
          const event = this.chance(0.5) ? JoystickEventType.Start : JoystickEventType.Stop
          this.input(GameStateType.JoystickEvent, (b) =>
            JoystickEventPayload.createJoystickEventPayload(b, event)
          )
        } else {
          const [x, y] = this.joystick(0.2)
          this.input(GameStateType.JoystickData, (b) =>
            JoystickDataPayload.createJoystickDataPayload(b, x, y)
          )
        }
        break
      }

      case GameStateType.MarbleManiaPlayer: {
        const p: MarbleManiaPlayerPayload = mg.gamestatepayload(new MarbleManiaPlayerPayload())
        if (p.gamePhase() !== MARBLE_MANIA_PLACEMENT) break
        const first = this.mark('mm-first', () => now)
        const lockAfter = this.mark('mm-lock-after', () => this.between(2000, 12000))
        if (now - first >= lockAfter) {
          this.once('mm-lock', 0, GameStateType.MarbleManiaPlayerInput, (b) =>
            MarbleManiaPlayerInputPayload.createMarbleManiaPlayerInputPayload(b, true)
          )
        } else if (this.throttled(150)) {
          // the frontend sends (0,0) when the joystick is released
          const [x, y] = this.chance(0.1) ? [0, 0] : this.joystick(0)
          this.input(GameStateType.JoystickData, (b) =>
            JoystickDataPayload.createJoystickDataPayload(b, x, y)
          )
        }
        break
      }

      case GameStateType.MemoryMixerGrid: {
        const p: MemoryMixerGridPayload = mg.gamestatepayload(new MemoryMixerGridPayload())
        const size = p.gridLength()
        if (p.phase() !== MEMORY_MIXER_GUESS || size === 0) break
        const x = this.int(size)
        const y = this.int(size)
        this.once(`mx-${p.round()}`, this.between(500, 6000), GameStateType.MemoryMixerPlayerInput, (b) =>
          MemoryMixerPlayerInputPayload.createMemoryMixerPlayerInputPayload(b, x, y)
        )
        break
      }

      case GameStateType.RPSBracketPlayer: {
        const p: RPSBracketPlayerPayload = mg.gamestatepayload(new RPSBracketPlayerPayload())
        // choose whenever undecided and without a choice (a tie resets both choices)
        if (p.winner() || p.choice() !== FB_RPSChoice.NONE || !this.throttled(500)) break
        const choice = [FB_RPSChoice.ROCK, FB_RPSChoice.PAPER, FB_RPSChoice.SCISSORS][this.int(3)]
        this.input(GameStateType.RPSBracketPlayerInput, (b) =>
          RPSBracketPlayerInputPayload.createRPSBracketPlayerInputPayload(b, choice)
        )
        break
      }

      case GameStateType.LaunchPartyLights: {
        const p: LaunchPartyLightsPayload = mg.gamestatepayload(new LaunchPartyLightsPayload())
        const lights = p.lights()
        const press = (b: flatbuffers.Builder) =>
          LaunchPartyPlayerInputPayload.createLaunchPartyPlayerInputPayload(b, true)
        if (lights === 0) this.keys.delete('lp-press') // a new round's lights are starting
        if (lights === 4 && !this.keys.has('lp-lag')) {
          // like the PlayerView: one `pressed: false` per minigame, on the first 4 lights
          this.keys.add('lp-lag')
          this.input(GameStateType.LaunchPartyPlayerInput, (b) =>
            LaunchPartyPlayerInputPayload.createLaunchPartyPlayerInputPayload(b, false)
          )
        } else if (lights === 4 && this.chance(0.005)) {
          this.once('lp-press', 0, GameStateType.LaunchPartyPlayerInput, press) // false start
        } else if (lights === 5) {
          this.once('lp-press', this.between(150, 700), GameStateType.LaunchPartyPlayerInput, press)
        }
        break
      }

      case GameStateType.RightOnTime: {
        const p: RightOnTimePayload = mg.gamestatepayload(new RightOnTimePayload())
        const round = p.round()
        const target = p.target()
        const time = Number(p.time())
        const submitAt = this.mark(`rot-at-${round}`, () => this.between(1000, target + 8000))
        if (time >= submitAt) {
          const fadeOut = p.fadeOut()
          const reported = Math.max(0, Math.round(time + this.between(-300, 300)))
          this.once(`rot-${round}`, 0, GameStateType.RightOnTime, (b) =>
            RightOnTimePayload.createRightOnTimePayload(b, round, target, BigInt(reported), fadeOut, 0)
          )
        }
        break
      }

      case GameStateType.UnscrambledPlayer: {
        const p: UnscrambledPlayerPayload = mg.gamestatepayload(new UnscrambledPlayerPayload())
        const words = p.wordsLength()
        if (p.submitted() || words === 0) break
        const guess = this.int(words)
        this.once(`un-${p.round()}`, this.between(1000, 15000), GameStateType.UnscrambledPlayerInput, (b) =>
          UnscrambledPlayerInputPayload.createUnscrambledPlayerInputPayload(b, guess)
        )
        break
      }

      case GameStateType.ShellShufflePlayer: {
        const p: ShellShufflePlayerPayload = mg.gamestatepayload(new ShellShufflePlayerPayload())
        if (p.phase() !== SHELL_SHUFFLE_GUESS || p.isEliminated() || p.hasGuessed()) break
        const cup = this.int(p.numCups())
        this.once(`ss-${p.currentRound()}`, this.between(300, 3000), GameStateType.ShellShufflePlayerInput, (b) =>
          ShellShufflePlayerInputPayload.createShellShufflePlayerInputPayload(b, cup)
        )
        break
      }

      case GameStateType.TeambasedPongPlayer: {
        const p: TeambasedPongPlayerPayload = mg.gamestatepayload(new TeambasedPongPlayerPayload())
        if (!p.isStillPlaying() || !this.throttled(150)) break
        // the frontend only ever sends y, and (0,0) on release
        const y = this.chance(0.15) ? 0 : this.between(-1, 1)
        this.input(GameStateType.JoystickData, (b) =>
          JoystickDataPayload.createJoystickDataPayload(b, 0, y)
        )
        break
      }
    }
  }

  // --- helpers ---------------------------------------------------------------------------------

  private input(type: GameStateType, build: Build) {
    this.sendBytes(miniGameInput(this.minigame, type, build))
  }

  /** Takes an action once per key (per minigame), optionally after a delay. */
  private once(key: string, delayMs: number, type: GameStateType, build: Build) {
    if (this.keys.has(key)) return
    this.keys.add(key)
    if (delayMs <= 0) {
      this.input(type, build)
    } else {
      this.timers.push(setTimeout(() => this.input(type, build), delayMs))
    }
  }

  private mark(key: string, init: () => number): number {
    let value = this.marks.get(key)
    if (value === undefined) {
      value = init()
      this.marks.set(key, value)
    }
    return value
  }

  private throttled(ms: number): boolean {
    const now = Date.now()
    if (now - this.lastSent < ms) return false
    this.lastSent = now
    return true
  }

  private chance(p: number): boolean {
    return this.rng() < p
  }

  private between(min: number, max: number): number {
    return min + this.rng() * (max - min)
  }

  private int(n: number): number {
    return Math.floor(this.rng() * n)
  }

  /** A random point in the unit disk, at least `minRadius` from the centre. */
  private joystick(minRadius: number): [number, number] {
    const angle = this.rng() * 2 * Math.PI
    const radius = minRadius + Math.sqrt(this.rng()) * (1 - minRadius)
    return [radius * Math.cos(angle), radius * Math.sin(angle)]
  }
}
