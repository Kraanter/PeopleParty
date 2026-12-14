import { LaunchPartyResultPayload, type MiniGamePayloadType } from '@/flatbuffers/messageClass'
import { readPayload } from '@/util/readPayload'

export interface LaunchPartyLights {
  lights: number // 1-4 = red, 5 = all green
}

export interface LauncPartyResultPair {
  player: string
  reaction_time: number // this round's time on a round result, the summed total on the final result
  round_times: number[] // the time per round played so far (ms)
}

export interface LaunchPartyResults {
  is_final: boolean // false: a round result, true: the final result
  round: number // the round just played (round result) or the last round (final result)
  max_rounds: number
  results: LauncPartyResultPair[]
}

export interface LaunchPartyPlayerFeedback {
  reaction_time: number
}

// A round time's meaning: penalties are 5 s + the wait left (pressed too early) or 10 s (no press)
export type LaunchPartyTimeKind = 'time' | 'too_early' | 'too_late'

export function launchPartyTimeKind(time: number): LaunchPartyTimeKind {
  if (time >= 10000 || time == -10000) return 'too_late'
  if (time >= 5000) return 'too_early'
  return 'time'
}

// The same payload carries a round result and the final result (is_final)
export function parseLaunchPartyResults(data: MiniGamePayloadType): LaunchPartyResults {
  const payload = readPayload(data, LaunchPartyResultPayload)

  const results: LauncPartyResultPair[] = []
  for (let i = 0; i < payload.minigameResultsLength(); i++) {
    const result = payload.minigameResults(i)
    if (!result) continue

    const round_times: number[] = []
    for (let r = 0; r < result.roundTimesLength(); r++) {
      round_times.push(Number(result.roundTimes(r) ?? 0))
    }

    results.push({
      player: decodeURI(result.name() || ''),
      reaction_time: Number(result.reactionTime()),
      round_times
    })
  }

  return {
    is_final: payload.isFinal(),
    round: data.round(),
    max_rounds: data.maxRounds(),
    results
  }
}
