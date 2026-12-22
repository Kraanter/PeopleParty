import type { MiniGamePayloadType } from '@/flatbuffers/mini-game-payload-type'
import { RightOnTimePayload } from '@/flatbuffers/right-on-time-payload'
import { RightOnTimeResultPayload } from '@/flatbuffers/right-on-time-result-payload'
import type {
  RightOnTimeData,
  RightOnTimeResultPair,
  RightOnTimeResults,
  RightOnTimeRoundResultPair,
  RightOnTimeRoundResults
} from './RightOnTimeModels'
import { RightOnTimeRoundResultPayload } from '@/flatbuffers/right-on-time-round-result-payload'
import { readPayload } from '@/util/readPayload'

// Standard competition ranking ("1224") over rows already sorted best first: a row as good as the
// one before it shares its rank
function shareRanks<T extends { rank: number }>(rows: T[], score: (row: T) => number) {
  rows.forEach((row, i) => {
    const before = rows[i - 1]
    row.rank = before && score(before) === score(row) ? before.rank : i + 1
  })
}

export function parseRightOnTimePayload(data: MiniGamePayloadType): RightOnTimeData {
  const payload = readPayload(data, RightOnTimePayload)

  const submitted: string[] = []
  for (let i = 0; i < payload.submittedLength(); i++) {
    submitted.push(payload.submitted(i))
  }

  return {
    round: payload.round(),
    target: payload.target(),
    time: Number(payload.time()),
    fade_out: payload.fadeOut(),
    submitted: submitted
  }
}

export function parseRightOnTimeRoundResults(data: MiniGamePayloadType): RightOnTimeRoundResults {
  const miniGameResultPayload = readPayload(data, RightOnTimeRoundResultPayload)

  const results: RightOnTimeRoundResultPair[] = []
  for (let i = 0; i < miniGameResultPayload.resultsLength(); i++) {
    const result = miniGameResultPayload.results(i)
    if (!result) continue
    results.push({
      player: result.name() || '',
      diff: Number(result.diff()),
      rank: 0
    })
  }
  results.sort((a, b) => Math.abs(a.diff) - Math.abs(b.diff))
  shareRanks(results, (r) => Math.abs(r.diff))

  return {
    results: results,
    round: miniGameResultPayload.round(),
    target: miniGameResultPayload.target()
  }
}

export function parseRightOnTimeResults(data: MiniGamePayloadType): RightOnTimeResults {
  const miniGameResultPayload = readPayload(data, RightOnTimeResultPayload)

  const results: RightOnTimeResultPair[] = []
  for (let i = 0; i < miniGameResultPayload.minigameResultsLength(); i++) {
    const result = miniGameResultPayload.minigameResults(i)
    if (!result) continue

    results.push({
      name: result.name() || '',
      round_one_diff: Number(result.roundOneDiff()),
      round_two_diff: Number(result.roundTwoDiff()),
      round_three_diff: Number(result.roundThreeDiff()),
      total_diff: Number(result.totalDiff()),
      missed: [result.roundOneMissed(), result.roundTwoMissed(), result.roundThreeMissed()],
      rank: 0
    })
  }
  // In the backend's ranking order, by the total
  shareRanks(results, (r) => r.total_diff)

  return {
    results: results
  }
}
