---
name: create-minigame-schemas
description: "Create FlatBuffer schema (.fbs) files for a new PeopleParty minigame. Use when: adding a new minigame, creating .fbs schemas, adding FlatBuffer payloads for a game, or setting up minigame data definitions under schemes/minigamedata/."
---

# Create Minigame Schemas

Create the FlatBuffer `.fbs` schema files for a new PeopleParty minigame under
`schemes/minigamedata/`.

## When to Use

- User asks to create a new minigame
- User asks to create or add FlatBuffer schemas/payloads for a game
- User mentions `.fbs` files for a minigame
- User asks to set up the data layer for a new game

## Procedure

### Step 1 — Gather Context

Before writing any schemas, read existing examples to match established patterns.

**Required reading — reference games** (read ALL schemas in each folder):
- `schemes/minigamedata/TeambasedPong/` — multi-round with RoundPrep, RoundResult, separate
  Player and Host payloads
- `schemes/minigamedata/ShellShuffle/` — newest addition; phase enum (`ShellShufflePhase`) driving
  host/player payloads
- `schemes/minigamedata/HighwayHustle/` — entity-based with host entities, player state, results
- `schemes/minigamedata/MarbleMania/` — complex with `FBVec2` helper tables, unions, entity types
  — but see the naming caveat below, don't copy its enum style verbatim

**Required reading — shared payloads** (at the root of `schemes/minigamedata/`):
- `JoystickDataPayload.fbs`
- `JoystickEventPayload.fbs`
- `MiniGameIntroductionPayload.fbs`

**Required reading — build system**:
- `schemes/builder.sh` — understand how auto-generation works:
  - Phase 1 recursively scans `schemes/minigamedata/*.fbs`, strips `"Payload"` from table names to
    build `enum GameStateType`, and writes `schemes/payloadtypes/MiniGamePayloadType.fbs`: the enum,
    `union GameStatePayload` and the `MiniGamePayloadType` wrapper every minigame frame travels in.
    The wrapper carries `minigame` (the camelCase name), the type/union pair, and `round`/`max_rounds`,
    which the backend fills for round games (`MiniGame::send<T>`)
  - Phase 2 scans `schemes/payloadtypes/*.fbs` (non-recursive), strips `"PayloadType"` from
    filenames to build `enum MessageType`, and writes `schemes/messageClass.fbs`. It also includes
    `schemes/shared/*.fbs`: tables that are neither a message nor a game state type, such as
    `FBStateTimer`, the root `Message.timer` (the state's public time-left, stamped by the server on
    every frame)
  - Enum integer values depend on filesystem order — **never hardcode them**
  - Never put a new minigame file in `payloadtypes/` or `shared/`: only `minigamedata/` files become
    `GameStateType` values

### Step 2 — Determine Required Files

Ask the user about game mechanics if not already clear. Then decide which files to create.

**MINIMUM required files** (every minigame needs these):

| File | Direction | Purpose |
|------|-----------|---------|
| `{GameName}HostPayload.fbs` | server → host screen | Big screen display data |
| `{GameName}PlayerInputPayload.fbs` | player → server | Player actions/input |
| `{GameName}ResultPayload.fbs` | server → all | Final game results |

**OPTIONAL files** (based on game design):

| File | Direction | When to include |
|------|-----------|-----------------|
| `{GameName}PlayerPayload.fbs` | server → player | Player needs per-player state on their phone |
| `{GameName}HostEntitiesPayload.fbs` | server → host | Host updates are entity-heavy (separate from timer/state data) |
| `{GameName}PlayerUpdatePayload.fbs` | server → player | Per-tick player state updates |
| `{GameName}RoundResultPayload.fbs` | server → all | Game has multiple rounds with results between them |
| `{GameName}RoundPrepPayload.fbs` | server → all | Game needs a setup phase before each round (e.g., team assignments) |

### Step 3 — Create the Schema Files

Create directory `schemes/minigamedata/{GameName}/` using **PascalCase** for the folder name.

Follow these rules strictly — auto-generation depends on correct naming:

#### Naming Conventions

| Element | Convention | Example |
|---------|-----------|---------|
| Directory | PascalCase | `TeambasedPong/`, `ShellShuffle/` |
| Schema files | PascalCase + purpose suffix | `TeambasedPongHostPayload.fbs` |
| Table names | PascalCase + purpose suffix | `TeambasedPongHostPayload` |
| Helper/sub-tables | `FB` prefix + PascalCase | `FBTeamPlayer`, `FBVec2`, `FBHighwayHustleEntity` |
| Field names | snake_case | `time_left`, `x_pos`, `is_dead` |
| Enum names | PascalCase | `PongTeam`, `ShellShufflePhase` |
| Enum values (protocol) | PascalCase | `Host`, `Join`, `MiniGame` |
| Enum values (game constants) | SCREAMING_SNAKE_CASE | `TEAM_A`, `ROCK`, `BALLOON`, `REVEAL`, `SHUFFLE` |
| Enum underlying type | `: byte` default | Use `: ubyte` only when explicitly needed |

**Known deviation — don't copy it**: `MarbleMania/MarbleManiaHostPayload.fbs` defines
`enum FBEntityType: ubyte { Marble = 0, Obstacle = 1 }` — `ubyte` underlying type with PascalCase
values, breaking both conventions above. It's legacy, not a pattern to follow. Similarly, a couple
of payloads (`MarbleMania`'s `game_phase: ubyte`, `ShellShufflePlayerPayload`'s `phase: byte`) use
a raw integer field that's meant to mirror an enum defined elsewhere in the same schema set,
instead of just using the enum type directly. Prefer declaring the field with the actual enum
type — there's no reason to duplicate it as a raw byte in new schemas.

#### Schema File Rules

- Every file **must** end with `root_type {MainTableName};` — this is followed with zero
  exceptions across all existing `.fbs` files, don't skip it
- **No namespaces** — never add `namespace` declarations (zero exceptions in the codebase)
- **No file_identifiers** — never add `file_identifier` (zero exceptions in the codebase)
- Helper tables (`FB`-prefixed) are defined in the **same file** as the table that uses them
- Enums are defined in the same file as the table that uses them. **When two payload files need the
  same enum or helper table**, define it once and `include` that file from the other:
  `include "{GameName}HostPayload.fbs";` as the first line (precedent:
  `RPSBracket/RPSBracketPlayerInputPayload.fbs`). All schemas share one global namespace, so a
  second definition clashes. Don't fall back to a raw `byte` field instead
- FlatBuffer strings/vectors must be created before the table referencing them (relevant for C++
  usage, but the schema itself just declares them)

#### Common Field Type Guidelines

| Use case | FlatBuffer type |
|----------|----------------|
| Timestamps | `ulong` |
| Milliseconds (timers) | `int` |
| Positions / coordinates | `float` |
| Small counters / indices | `ushort` |
| Boolean flags | `bool` |
| Names / text | `string` |
| Lists of player names | `[string]` |

#### Common Patterns

**Result payload** — always follows this pattern:
```fbs
table FB{GameName}ResultPair {
  name: string;
  placement: ushort;
}

table {GameName}ResultPayload {
  results: [FB{GameName}ResultPair];
}

root_type {GameName}ResultPayload;
```

**Host payload** — typically includes a timer:
```fbs
table {GameName}HostPayload {
  time_left: int;  // milliseconds; -1 when there is no timer or it's secret
  // ... game-specific fields
}

root_type {GameName}HostPayload;
```

A payload `time_left` is still needed: the frontend doesn't read `Message.timer` yet. It follows
the backend's countdown rule (`countdown.start_hidden`): **a phase whose length gives the answer
away** (a random wait, a secret end time) sends -1, and **no field may carry that length or end
time**. A player payload needs a `time_left` only if the phone shows a timer; the same rule applies.

**Secrets in general:** everything in a payload reaches the client, even fields the view doesn't
render. A value drawn before its reveal (the signal that will show, the cup with the ball, the
target) must have a neutral value for the frames sent before the reveal: an enum `NONE = 0` member,
or -1. Design the field so that value exists.

**Player input payload** — minimal, only the action. The backend's dev scenario bots and the chaos
client (`scripts/chaos-client/bots.mts`) build it too, so keep it to what the phone decides. A bare
button press can be an **empty table** (`table {GameName}PlayerInputPayload {}`): the message's
type says what happened, and flatc generates `Create{GameName}PlayerInputPayload(builder)`:
```fbs
table {GameName}PlayerInputPayload {
  // ... input fields (e.g., answer: string, direction: ushort)
}

root_type {GameName}PlayerInputPayload;
```

**Player payload** — only what that specific player needs:
```fbs
table {GameName}PlayerPayload {
  // ... per-player state
}

root_type {GameName}PlayerPayload;
```

**Joystick-based games** — do NOT create new joystick schemas. Reuse the existing shared payloads:
- `schemes/minigamedata/JoystickDataPayload.fbs`
- `schemes/minigamedata/JoystickEventPayload.fbs`

**Entity-heavy host updates** — use a helper table per entity type:
```fbs
table FB{GameName}Entity {
  id: string;
  x_pos: float;
  y_pos: float;
  // ... entity-specific fields
}

table {GameName}HostPayload {
  entities: [FB{GameName}Entity];
  time_left: int;
}

root_type {GameName}HostPayload;
```

**Multi-round / multi-phase games** — add a phase enum plus RoundPrep and/or RoundResult payloads
(see `ShellShuffle/ShellShufflePhase` or `TeambasedPong` for reference). **Don't add a round
number field**: the backend's `RoundMiniGame` fills the wrapper's `round`/`max_rounds` on every
frame, and the frontend reads `data.round()`/`data.maxRounds()` (see `launchParty/HostView.vue`).
The `round`/`current_round` fields in older schemas predate the wrapper fields.
```fbs
table {GameName}RoundPrepPayload {
  time_left: int;
  // ... round setup data
}

root_type {GameName}RoundPrepPayload;
```

**Round result vs final result** — a round game shows a round result after *every* round (the last
one included), then the final result. Give them separate tables (`{GameName}RoundResultPayload`,
`{GameName}ResultPayload`) unless one shape fits both (`LaunchPartyResultPayload` is reused with
per-round times vs summed totals).

### Step 4 — Post-Creation Reminder

After creating all schema files, remind the user:

> Run `npm run build:macos` (or `npm run build:nix` / `npm run build:windows`) to regenerate the
> C++ and TypeScript bindings from the updated schemas. Never edit generated files — they are
> overwritten on each build.

The generated outputs will be:
- **C++**: `backend/src/flatbuffer/messageClass_generated.h`
- **TypeScript**: `frontend/src/flatbuffers/*.ts` (barrel: `messageClass.ts`)
