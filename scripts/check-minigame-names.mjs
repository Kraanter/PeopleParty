#!/usr/bin/env node
// Checks the name coupling between backend minigames and their frontend components, which no
// compiler links across the two languages:
//   - GameManager.vue routes on the backend's get_camel_case_name() string, dynamically importing
//     frontend/src/components/<name>/{Host,Player}View.vue — a mismatch fails silently at runtime
//   - the snake_case backend folder name is the IsMiniGameEnabled("...") settings key in game.cpp
//   - the frontend derives logo paths from camelCase(folder name) (confettiStore.ts)
// Run from anywhere: `npm run check:minigames` at the repo root. Zero dependencies.
import { readdirSync, readFileSync, statSync } from 'node:fs'
import { dirname, join, relative } from 'node:path'
import { fileURLToPath } from 'node:url'

const root = join(dirname(fileURLToPath(import.meta.url)), '..')
const backendMinigames = join(root, 'backend/src/minigames')
const frontendComponents = join(root, 'frontend/src/components')
const gameCpp = join(root, 'backend/src/game.cpp')
const gameH = join(root, 'backend/src/game.h')
const playerBoundsTs = join(root, 'frontend/src/components/partyManagment/minigamePlayerBounds.ts')
const gameLogos = join(root, 'frontend/public/assets/games')

const errors = []
const warnings = []
const rel = (file) => relative(root, file)
const error = (msg, file, line) => errors.push({ msg, file, line })
const warning = (msg, file, line) => warnings.push({ msg, file, line })

// Mirrors nameToCamelCase in frontend/src/stores/confettiStore.ts exactly
const toCamelCase = (name) =>
  name.replace(/([-_][a-z])/gi, (m) => m.toUpperCase().replace('-', '').replace('_', ''))

const stripComments = (src) =>
  src.replace(/\/\*[\s\S]*?\*\//g, (m) => m.replace(/[^\n]/g, ' ')).replace(/\/\/.*$/gm, '')

const lineOf = (src, index) => src.slice(0, index).split('\n').length

const listDirs = (dir) =>
  readdirSync(dir).filter((name) => statSync(join(dir, name)).isDirectory())

const listFilesRecursive = (dir) =>
  readdirSync(dir).flatMap((name) => {
    const path = join(dir, name)
    return statSync(path).isDirectory() ? listFilesRecursive(path) : [path]
  })

// --- backend: one get_camel_case_name() literal per minigame folder --------------------------
const camelNamePattern = /get_camel_case_name\s*\(\s*\)[^{};]*\{\s*return\s+"([^"]*)"\s*;/g
const backend = listDirs(backendMinigames).map((folder) => {
  const sources = listFilesRecursive(join(backendMinigames, folder))
    .filter((file) => /\.(h|hpp|cpp)$/.test(file))
    .map((file) => ({ file, src: stripComments(readFileSync(file, 'utf8')) }))

  const matches = sources.flatMap(({ file, src }) =>
    [...src.matchAll(camelNamePattern)].map((m) => ({
      name: m[1],
      file,
      // Line of the returned literal itself, which is below the signature in multi-line bodies
      line: lineOf(src, m.index + m[0].lastIndexOf(`"${m[1]}"`))
    }))
  )
  const folderPath = join(backendMinigames, folder)
  if (matches.length !== 1) {
    error(
      `backend/src/minigames/${folder} must define get_camel_case_name() returning a string ` +
        `literal exactly once (found ${matches.length})`,
      matches[1]?.file ?? folderPath,
      matches[1]?.line
    )
  }
  const match = matches[0]
  if (match) {
    // Hardcoded copies of the name drift on the next rename — use get_camel_case_name() instead
    for (const { file, src } of sources) {
      for (const m of src.matchAll(new RegExp(`"${match.name}"`, 'g'))) {
        const line = lineOf(src, m.index)
        if (file === match.file && line === match.line) continue
        error(
          `hardcoded copy of the minigame name "${match.name}" — use get_camel_case_name()`,
          file,
          line
        )
      }
    }
  }
  return { folder, camelName: match?.name, source: match }
})

// --- frontend: minigame folders are the ones with a *View.vue pair ---------------------------
const frontendDirs = listDirs(frontendComponents)
const frontendMinigames = frontendDirs.filter((dir) => {
  const files = readdirSync(join(frontendComponents, dir))
  return files.includes('HostView.vue') || files.includes('PlayerView.vue')
})

for (const game of backend) {
  if (!game.camelName) continue
  const expected = toCamelCase(game.folder)
  if (game.camelName !== expected) {
    error(
      `get_camel_case_name() returns "${game.camelName}" but camelCase of folder ` +
        `"${game.folder}" is "${expected}" — they must match`,
      game.source.file,
      game.source.line
    )
  }
  // Exact-case comparison against readdirSync output — existsSync is case-insensitive on macOS
  if (!frontendDirs.includes(game.camelName)) {
    error(
      `no frontend folder frontend/src/components/${game.camelName} (exact case) for backend ` +
        `minigame ${game.folder}`,
      game.source.file,
      game.source.line
    )
    continue
  }
  const files = readdirSync(join(frontendComponents, game.camelName))
  for (const view of ['HostView.vue', 'PlayerView.vue']) {
    if (!files.includes(view)) {
      error(`missing frontend/src/components/${game.camelName}/${view}`, game.source.file)
    }
  }
}

const backendCamelNames = new Set(backend.map((game) => game.camelName))
for (const dir of frontendMinigames) {
  if (!backendCamelNames.has(dir)) {
    error(
      `frontend minigame folder frontend/src/components/${dir} has no backend minigame whose ` +
        `get_camel_case_name() returns "${dir}"`,
      join(frontendComponents, dir)
    )
  }
}

// --- game.cpp registration keys and game.h includes -------------------------------------------
const backendFolders = new Set(backend.map((game) => game.folder))

const gameCppSrc = stripComments(readFileSync(gameCpp, 'utf8'))
const registered = [...gameCppSrc.matchAll(/IsMiniGameEnabled\(\s*"([^"]+)"\s*\)/g)].map((m) => ({
  key: m[1],
  line: lineOf(gameCppSrc, m.index)
}))
for (const { key, line } of registered) {
  if (!backendFolders.has(key)) {
    error(
      `IsMiniGameEnabled("${key}") — the key must be a backend/src/minigames folder name ` +
        `(snake_case), no such folder exists`,
      gameCpp,
      line
    )
  }
}
const registeredKeys = new Set(registered.map((r) => r.key))

const gameHSrc = stripComments(readFileSync(gameH, 'utf8'))
const included = new Set([...gameHSrc.matchAll(/#include\s+"minigames\/([^/"\n]+)\//g)].map((m) => m[1]))

for (const game of backend) {
  if (!registeredKeys.has(game.folder)) {
    error(
      `backend minigame ${game.folder} is not registered in Game::add_minigames() — add ` +
        `IsMiniGameEnabled("${game.folder}")`,
      gameCpp
    )
  }
  if (!included.has(game.folder)) {
    error(`backend minigame ${game.folder} has no #include "minigames/${game.folder}/..."`, gameH)
  }
}

// --- warnings: need a product decision or an asset, not a code fix ----------------------------
const boundsSrc = readFileSync(playerBoundsTs, 'utf8')
for (const m of boundsSrc.matchAll(/name:\s*'([^']+)'\s*,\s*min:\s*(-?\d+)\s*,\s*max:\s*(-?\d+)/g)) {
  const [, name, min, max] = m
  const line = lineOf(boundsSrc, m.index)
  if (!backendFolders.has(name)) {
    error(`minigamePlayerBounds.ts entry "${name}" is not a backend minigame folder`, playerBoundsTs, line)
    continue
  }
  const cpp = listFilesRecursive(join(backendMinigames, name))
    .filter((file) => file.endsWith('.cpp'))
    .map((file) => stripComments(readFileSync(file, 'utf8')))
    .join('\n')
  const backendMin = cpp.match(/\bmin_players\s*=\s*(-?\d+)\s*;/)?.[1] ?? '1'
  const backendMax = cpp.match(/\bmax_players\s*=\s*(-?\d+)\s*;/)?.[1] ?? '-1'
  if (min !== backendMin || max !== backendMax) {
    warning(
      `minigamePlayerBounds.ts says ${name} is ${min}..${max} players, backend says ` +
        `${backendMin}..${backendMax}`,
      playerBoundsTs,
      line
    )
  }
}

const logoDirs = new Set(listDirs(gameLogos))
for (const game of backend) {
  const camel = toCamelCase(game.folder)
  const logo = `${camel}Logo.svg`
  if (!logoDirs.has(camel) || !readdirSync(join(gameLogos, camel)).includes(logo)) {
    warning(`missing logo frontend/public/assets/games/${camel}/${logo}`)
  }
}

// --- report -----------------------------------------------------------------------------------
const table = backend.map((game) => ({
  'backend folder': game.folder,
  'get_camel_case_name()': game.camelName ?? '(missing)',
  'frontend folder': frontendDirs.includes(game.camelName) ? game.camelName : '(missing)',
  registered: registeredKeys.has(game.folder) ? 'yes' : 'NO'
}))
console.table(table)

const inCi = process.env.GITHUB_ACTIONS === 'true'
const report = (level, { msg, file, line }) => {
  if (inCi) {
    const location = file ? ` file=${rel(file)}${line ? `,line=${line}` : ''}` : ''
    console.log(`::${level}${location}::${msg}`)
  } else {
    const location = file ? `${rel(file)}${line ? `:${line}` : ''}: ` : ''
    console.log(`${level}: ${location}${msg}`)
  }
}
warnings.forEach((w) => report('warning', w))
errors.forEach((e) => report('error', e))

if (errors.length > 0) {
  console.log(`\n${errors.length} minigame name error(s)`)
  process.exit(1)
}
console.log(`\nAll ${backend.length} minigames match (${warnings.length} warning(s))`)
