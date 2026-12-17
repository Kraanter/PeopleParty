// The host's replays (one per fixture) and the host landing page, in the host project
import { listJobs } from './fixtures'
import { replayJob, staticPage } from './driver'
import { test } from './harness'
import { visualOptions } from './paths'

const options = visualOptions()

for (const job of listJobs('host')) {
  test(`${job.scenario} ${job.label}`, async ({ page, context, groupId }) => {
    test.setTimeout(options.realtime ? 0 : 20 * 60_000)
    await replayJob(job, page, context, groupId)
  })
}

// Pages without a fixture run with the whole suite, or alone with --game pages
const pages = !options.realtime && (options.games.length === 0 || options.games.includes('pages'))
const hostPages = pages && (options.role === '' || options.role === 'host')

if (hostPages) {
  test('page landing', async ({ page, context, groupId }) => {
    await staticPage('landing', 'host', page, context, groupId, { kind: 'refuse' }, async (s) => {
      await s.goto('/host')
      await s.advance(500)
    })
  })
}
