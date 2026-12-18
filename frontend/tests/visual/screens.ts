// The screens that must account for every player (docs/ui-requirements.md §3, rule H3), as screen-key
// patterns. Pinned from what each game's backend sends (T3). A game that gets finished adds its rows
// here, in the same session as its tests; the report lists every row no fixture matched, so a
// renamed payload can't silently switch H3 off.
//
// Every frame of a round game carries /r<n>, its final results too (round_number() is the round
// being played). `rounds: 'first'`: in an elimination game a round screen lists the players still
// in, so H3 checks it in round 1, when that is everyone (owner, 2026-12-18).

export interface H3Screen {
  game: string // a registry key, or '*' for every game
  pattern: RegExp // the screen key, anchored
  rounds?: 'first'
  what: string // the §3 table's words
}

export const H3_SCREENS: H3Screen[] = [
  { game: '*', pattern: /^host\/lobby$/, what: 'Lobby: the player cards' },
  {
    game: '*',
    pattern: /^(host|player)\/leaderboard\/[^/]+$/,
    what: 'Leaderboard: rows and podium'
  },
  {
    game: 'business_bailout',
    pattern: /^host\/minigame\/BusinessBailoutResult$/,
    what: 'Final result graph (canvas)'
  },
  {
    game: 'crazy_counting',
    pattern: /^host\/minigame\/CrazyCountingHostEntities$/,
    what: '"Submitted" list'
  },
  {
    game: 'crazy_counting',
    pattern: /^host\/minigame\/CrazyCountingResult$/,
    what: 'Final results'
  },
  {
    game: 'highway_hustle',
    pattern: /^host\/minigame\/HighwayHustleResult$/,
    what: 'Final results (canvas)'
  },
  {
    game: 'launch_party',
    pattern: /^host\/minigame\/LaunchPartyResult\/r\d+\/round-result$/,
    what: 'Round result'
  },
  {
    game: 'launch_party',
    pattern: /^host\/minigame\/LaunchPartyResult\/r\d+$/,
    what: 'Final results'
  },
  {
    game: 'marble_mania',
    pattern: /^host\/minigame\/MarbleManiaResult$/,
    what: 'Final results (canvas)'
  },
  {
    game: 'memory_mixer',
    pattern: /^host\/minigame\/MemoryMixer(Grid|RoundResult)\/r\d+$/,
    rounds: 'first',
    what: '"Submitted" list'
  },
  {
    game: 'memory_mixer',
    pattern: /^(host|player)\/minigame\/MemoryMixerResult\/r\d+$/,
    what: 'Final results'
  },
  {
    game: 'right_on_time',
    pattern: /^host\/minigame\/RightOnTimeRoundResult\/r\d+$/,
    what: 'Round results'
  },
  {
    game: 'right_on_time',
    pattern: /^(host|player)\/minigame\/RightOnTimeResult\/r\d+$/,
    what: 'Final results'
  },
  {
    // Not a round game: one key, captured as the finished bracket, whose first column is every player
    game: 'rps_bracket',
    pattern: /^host\/minigame\/RPSBracketHost$/,
    what: "The bracket's first round (canvas)"
  },
  {
    game: 'shell_shuffle',
    pattern: /^host\/minigame\/ShellShuffleRoundResult\/r\d+$/,
    rounds: 'first',
    what: 'Round result rows'
  },
  {
    game: 'shell_shuffle',
    pattern: /^host\/minigame\/ShellShuffleResult\/r\d+$/,
    what: 'Final podium and the rest'
  },
  {
    game: 'teambased_pong',
    pattern: /^host\/minigame\/TeambasedPong(RoundPrep|RoundResult)\/r\d+$/,
    rounds: 'first',
    what: 'Both team rosters (round prep and next teams)'
  },
  {
    game: 'teambased_pong',
    pattern: /^host\/minigame\/TeambasedPongResult\/r\d+$/,
    what: 'Final results'
  }
]

// The §3 row a screen of `game` falls under, if any
export function h3Screen(game: string, key: string): H3Screen | null {
  for (const row of H3_SCREENS) {
    if (row.game !== '*' && row.game !== game) continue
    if (!row.pattern.test(key)) continue
    const round = /\/r(\d+)(\/|$)/.exec(key)
    if (row.rounds === 'first' && round && Number(round[1]) !== 1) continue
    return row
  }
  return null
}
