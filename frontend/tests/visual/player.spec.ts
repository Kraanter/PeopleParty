// The players' replays (the recipients fixtures.ts picks) and the join form's pages, in every player
// project (phones, tablet, desktop joiner, edge-to-edge modes)
import { enterJoins } from './checks'
import { listJobs } from './fixtures'
import { replayJob, staticPage, type Session } from './driver'
import type { ReplayRecord } from './records'
import { test } from './harness'
import { visualOptions } from './paths'

const options = visualOptions()

for (const job of listJobs('player')) {
  test(`${job.scenario} ${job.label}`, async ({ page, context, groupId }) => {
    test.setTimeout(options.realtime ? 0 : 20 * 60_000)
    await replayJob(job, page, context, groupId)
  })
}

// The join form (docs/ui-requirements.md §4). There is no backend: a join is refused the way the
// backend refuses an unknown code or a taken name (HTTP 400 on the upgrade).
const SIXTEEN = 'WWWWWWWWWWWWWWWW'
const CODE = '4821'

async function joinWith(s: Session, name: string) {
  await s.openJoinForm(CODE, name)
  await s.advance(50)
  await s.page.locator('#joinButton').click()
  await s.advance(300)
}

const JOIN_PAGES: [string, (s: Session) => Promise<void | Pick<ReplayRecord, 'enterJoins'>>][] = [
  [
    'join-empty',
    async (s) => {
      await s.goto('/join')
      await s.advance(300)
    }
  ],
  [
    'join-name-16',
    async (s) => {
      await s.openJoinForm(CODE, SIXTEEN)
      await s.advance(100)
    }
  ],
  [
    // Past the name policy's 16 characters (docs/ui-requirements.md §2): the form says so and hides Join
    'join-name-17',
    async (s) => {
      await s.openJoinForm(CODE, SIXTEEN + 'W')
      await s.advance(100)
    }
  ],
  ['join-wrong-code', (s) => joinWith(s, 'Ann')],
  ['join-name-taken', (s) => joinWith(s, 'Ann')],
  [
    // H10: the keyboard's Go key joins, for when the on-screen keyboard covers the Join button
    'join-enter',
    async (s) => {
      await s.openJoinForm(CODE, 'Ann')
      await s.advance(50)
      const path = `/confetti/join/${CODE}/Ann`
      return {
        enterJoins: await enterJoins(
          s.page.getByPlaceholder('Username'),
          () => s.socketPaths.includes(path),
          () => s.advance(300)
        )
      }
    }
  ]
]

const pages = !options.realtime && (options.games.length === 0 || options.games.includes('pages'))
const playerPages = pages && (options.role === '' || options.role === 'player')

if (playerPages) {
  for (const [label, show] of JOIN_PAGES) {
    test(`page ${label}`, async ({ page, context, groupId }) => {
      await staticPage(label, 'player', page, context, groupId, { kind: 'refuse' }, show)
    })
  }
}
