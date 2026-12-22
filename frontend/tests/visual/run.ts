// npm run test:visual [-- options]: records the fixtures from the current backend build, runs the
// Playwright suite, judges its check results against the known-issues ledger, then builds the
// contact sheets, the gallery and the report. A wrapper because Playwright's CLI rejects options of
// its own, the fixtures must exist before Playwright lists the tests, and NEW and FIXED results are
// only known once every test has run. See docs/archive/test-infrastructure-plan.md (T2, T3).
import { spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import { GROUPS, groupOfDevice, type Role } from './devices'
import { evaluate, isRed, loadLedger, pruneFixed, recordNew, writeLedger } from './ledger'
import { FRONTEND_DIR, RECORDS_DIR, REPO_DIR, SHEETS_DIR, SHOTS_DIR, VISUAL_DIR } from './paths'
import { readRecords } from './records'
import { buildReport } from './sheets'

const HELP = `npm run test:visual [-- options]

  --game <key>[,<key>…]   only these games (registry keys); "pages" for the pages without a fixture,
                          "audit" for the checks' proofs on synthetic pages (audit.spec.ts)
  --fixture basic|crowd   only one fixture kind
  --role host|player|player:<name>
                          only the host, the players, or one player (the name as typed)
  --fixtures <dir>        replay these fixtures instead of recording them from backend/build
  --workers <n>           Playwright workers (default: half the cores)
  --headed                show the browsers
  --realtime              watch one replay at 1× (needs --game and --role; implies --headed)
  --device <id>           the device of a realtime replay (default: macbook for the host,
                          iphone-15 for a player; ids in docs/ui-requirements.md §1)
  --record-ledger         add every NEW failure to tests/visual/known-issues.json, "untriaged"
                          (a triage; never for a new game's own screens: the verify-ui skill)
  --prune-ledger          remove FIXED and STALE results from the ledger
  -- <args>               passed on to playwright test

Output: frontend/test-results/visual/ (report.md, gallery.html, sheets/, shots/, records/).
Exit status: red on a harness failure, a NEW or FIXED check result, a STALE ledger entry (an
unfiltered run) or a malformed ledger.`

interface Args {
  games: string[]
  fixture: string
  role: string
  fixtures: string
  workers: string
  headed: boolean
  realtime: boolean
  device: string
  recordLedger: boolean
  pruneLedger: boolean
  passthrough: string[]
}

function fail(message: string): never {
  console.error(`test:visual: ${message}`)
  process.exit(2)
}

function parse(argv: string[]): Args {
  const args: Args = {
    games: [],
    fixture: '',
    role: '',
    fixtures: '',
    workers: '',
    headed: false,
    realtime: false,
    device: '',
    recordLedger: false,
    pruneLedger: false,
    passthrough: []
  }
  for (let i = 0; i < argv.length; i++) {
    const flag = argv[i]
    const value = () => argv[++i] ?? fail(`${flag} needs a value`)
    switch (flag) {
      case '--game':
        args.games.push(...value().split(','))
        break
      case '--fixture':
        args.fixture = value()
        if (!['basic', 'crowd'].includes(args.fixture)) fail('--fixture is basic or crowd')
        break
      case '--role':
        args.role = value()
        break
      case '--fixtures':
        args.fixtures = path.resolve(value())
        break
      case '--workers':
        args.workers = value()
        break
      case '--headed':
        args.headed = true
        break
      case '--realtime':
        args.realtime = true
        break
      case '--device':
        args.device = value()
        break
      case '--record-ledger':
        args.recordLedger = true
        break
      case '--prune-ledger':
        args.pruneLedger = true
        break
      case '--':
        args.passthrough = argv.slice(i + 1)
        i = argv.length
        break
      case '--help':
      case '-h':
        console.log(HELP)
        process.exit(0)
        break
      default:
        fail(`unknown option ${flag}\n\n${HELP}`)
    }
  }
  return args
}

function run(command: string, commandArgs: string[], cwd: string, env: NodeJS.ProcessEnv = {}) {
  const result = spawnSync(command, commandArgs, {
    cwd,
    stdio: 'inherit',
    env: { ...process.env, ...env }
  })
  return result.status ?? 1
}

// The fixtures come from the backend build in backend/build, rebuilt first so its GameStateType
// order matches the frontend's generated FlatBuffers (both come from the same schema build)
function recordFixtures(dir: string, games: string[]) {
  const backend = path.join(REPO_DIR, 'backend')
  if (!fs.existsSync(path.join(backend, 'build', 'CMakeCache.txt'))) {
    fail(
      'backend/build is not configured. From backend/:\n' +
        '  conan install . --output-folder=build --build=missing --settings=build_type=Debug\n' +
        '  cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug'
    )
  }
  if (run('cmake', ['--build', 'build', '--target', 'Tests'], backend) !== 0) {
    fail('building the backend Tests failed')
  }
  fs.rmSync(dir, { recursive: true, force: true })
  const scenarios = games.map((game) => `${game}_*`).join(',')
  const status = run(
    './build/Tests',
    ['-tc=Scenarios', ...(scenarios ? [`-sc=${scenarios}`] : [])],
    backend,
    { PP_SCENARIO_RECORD: dir }
  )
  if (status !== 0) fail('recording the fixtures failed (the Scenarios test case is red)')
}

const args = parse(process.argv.slice(2))
const fixturesDir = args.fixtures || path.join(VISUAL_DIR, 'fixtures')
// "pages" and "audit" aren't games: no fixtures to record for them
const games = args.games.filter((g) => g !== 'pages' && g !== 'audit')
const audit =
  !args.realtime && args.role === '' && (args.games.length === 0 || args.games.includes('audit'))
const replays = args.games.length === 0 || args.games.some((g) => g !== 'audit')

let role: Role | '' = ''
if (args.role === 'host') role = 'host'
else if (args.role === 'player' || args.role.startsWith('player:')) role = 'player'
else if (args.role !== '') fail('--role is host, player or player:<name>')

const playwright = ['playwright', 'test']
if (args.realtime) {
  if (games.length !== 1 || role === '') fail('--realtime needs one --game and a --role')
  args.device ||= role === 'host' ? 'macbook' : 'iphone-15'
  args.fixture ||= 'basic'
  playwright.push(`--project=${groupOfDevice(args.device, role).id}`, '--headed', '--workers=1')
} else {
  if (replays) {
    for (const g of GROUPS.filter((g) => role === '' || g.role === role)) {
      playwright.push(`--project=${g.id}`)
    }
  }
  if (audit) playwright.push('--project=audit-chromium', '--project=audit-webkit')
  if (args.headed) playwright.push('--headed')
}
playwright.push(...args.passthrough)

if (!args.fixtures && (games.length > 0 || args.games.length === 0)) {
  recordFixtures(fixturesDir, games)
}
if (replays && !fs.existsSync(fixturesDir)) fail(`no fixtures in ${fixturesDir}`)

for (const dir of [SHOTS_DIR, RECORDS_DIR, SHEETS_DIR])
  fs.rmSync(dir, { recursive: true, force: true })
for (const file of ['gallery.html', 'report.md', 'shots.sha1']) {
  fs.rmSync(path.join(VISUAL_DIR, file), { force: true })
}

const status = run('npx', playwright, FRONTEND_DIR, {
  PP_VISUAL_FIXTURES: fixturesDir,
  PP_VISUAL_GAME: args.games.join(','),
  PP_VISUAL_FIXTURE: args.fixture,
  PP_VISUAL_ROLE: args.role,
  PP_VISUAL_REALTIME: args.realtime ? '1' : '',
  PP_VISUAL_DEVICE: args.device,
  PP_VISUAL_WORKERS: args.workers
})

let red = status !== 0
if (!args.realtime) {
  // An unfiltered run judges STALE entries: every screen of every finished game was audited
  const full = args.games.length === 0 && args.fixture === '' && args.role === '' && !args.fixtures
  const records = readRecords()
  const ledger = loadLedger()
  let evaluation = evaluate(records, ledger.entries, full, ledger.invalid)
  if ((args.recordLedger || args.pruneLedger) && ledger.invalid.length > 0) {
    fail(`the ledger is malformed, fix it first:\n  ${ledger.invalid.join('\n  ')}`)
  }
  if (args.recordLedger || args.pruneLedger) {
    let entries = evaluation.entries
    if (args.pruneLedger) entries = pruneFixed(evaluation)
    if (args.recordLedger) entries = recordNew({ ...evaluation, entries })
    await writeLedger(entries)
    const updated = loadLedger()
    evaluation = evaluate(records, updated.entries, full, updated.invalid)
  }
  await buildReport(evaluation, records)
  const fresh = evaluation.failures.filter((f) => f.outcome === 'NEW').length
  const known = evaluation.failures.length - fresh
  const harness = records.filter((r) => r.status === 'failed').length
  red ||= isRed(evaluation) || harness > 0
  const relative = path.relative(process.cwd(), VISUAL_DIR) || '.'
  console.log(
    `\ntest:visual: ${red ? 'RED' : 'green'}: ${fresh} NEW, ${evaluation.fixed.length} FIXED, ` +
      `${full ? `${evaluation.stale.length} STALE, ` : ''}${known} known, ${harness} harness failure(s)` +
      (evaluation.invalid.length ? `, ${evaluation.invalid.length} ledger problem(s)` : '') +
      `\n  report:  ${path.join(relative, 'report.md')}\n  gallery: ${path.join(relative, 'gallery.html')}`
  )
}
process.exit(red ? 1 : 0)
