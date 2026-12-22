export interface RightOnTimeData {
  round: number
  target: number
  time: number
  fade_out: boolean
  submitted: string[]
}

// round result
export interface RightOnTimeRoundResultPair {
  player: string
  diff: number
  rank: number // players as close to the target share a rank
}

export interface RightOnTimeRoundResults {
  round: number
  target: number
  results: RightOnTimeRoundResultPair[]
}

// result
export interface RightOnTimeResultPair {
  name: string
  round_one_diff: number
  round_two_diff: number
  round_three_diff: number
  total_diff: number // the sum of the rounds' distances to the target, which the ranking uses
  missed: boolean[] // per round: not pressed in time (that round's diff is then its target)
  rank: number // players with the same total share a rank
}

export interface RightOnTimeResults {
  results: RightOnTimeResultPair[]
}
