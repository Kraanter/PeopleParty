# People Party — Changelog

*Started 2026-12-22. The releases before v0.6.0 are on the GitHub releases page (also in the app at
`/releases`).*

What players and the host notice, release by release. The owner writes each production release's
notes from it.

**How to use it:**
- **One short line per item**, written for players. Merge similar fixes into one line. Keep it
  uncluttered (owner, 2026-12-22).
- **Sections:** New minigames, New features, Changes, Bug fixes. New work goes under "Unreleased"
  at the top.
- **Bug fixes:** only bugs that were in the last release. To check, find the release tag with
  `git describe --tags --abbrev=0 origin/main` and look at the code with `git show <tag>:<path>`.
  A bug introduced since that release and fixed again is left out.
- **Not here:** internal work (refactors, tests, tooling, docs) gets no line of its own. Work that
  makes the game more reliable is covered by "Stability improvements". A `local_only` game is
  never listed.
- **At a release:** rename "Unreleased" to the version and date, and start a new, empty
  "Unreleased" above it.

---

## Unreleased (since v0.6.0, 2025-10-16)

### New minigames

- **Shell Shuffle:** follow the ball while the cups shuffle, then pick the right cup. The last
  player standing wins.
- **Teambased Pong:** play pong in random teams and steer your team's paddle together. The losing
  team is out.

### New features

- Players can now rejoin the game if their connection dropped for a short while.
- The party survives a short drop of the host's connection: the game pauses until the host is
  back.
- The host sees when a player loses connection, comes back or leaves.
- Holding a phone sideways shows a "rotate your phone" screen.
- Lists of players on the host screen scroll through everyone by themselves.
- Business Bailout plays the rest of the graph at double speed once everyone has sold.
- Memory Mixer shows who is still choosing.

### Changes

- Stability improvements.
- The host screen scales to every screen, from small laptops to 4K TVs.
- On tablets and computers, the player screen is a phone-sized column.
- Launch Party: no more warm-up round; two scored rounds that add up.
- Player names are 1 to 16 characters, and the join form says what's wrong with a name.
- Long names are shortened with "…".
- Business Bailout's result graph zooms out at the end, so every name can be read.
- Right on Time: the "Average" column is now called "Total" (it always showed the total).
- Marble Mania: holding the joystick keeps your marble moving while you place it.
- iPads now open the join page.
- Pages load faster on phones.

### Bug fixes

- Fixed server crashes: when the host left during a game, when Start was pressed with every
  minigame off, from a malformed join link, and rare ones in busy parties.
- Fixed wrong leaderboard places after a player left the party.
- Fixed endless mode stopping when a minigame was skipped for the number of players.
- Fixed pause not working at some moments in Launch Party, Memory Mixer and Right on Time.
- Fixed wrong placements in Rock Paper Scissors.
- Rock Paper Scissors: a player who leaves now loses their match at once.
- Right on Time: a perfect stop no longer counts as "Not pressed", and a second tap no longer
  changes your time.
- Business Bailout: a quick double tap no longer sells twice.
- Highway Hustle: fixed the score on your phone after crashing.
- Highway Hustle: a player joining during the introduction no longer breaks the game.
- Marble Mania: marbles no longer start on top of each other in bigger parties.
- Marble Mania: the results now show every player.
- Crazy Counting: the host now shows the last player who submitted.
- Memory Mixer: the host now shows the players who didn't pick as out.
- Fixed names with `/ ? # %` in them breaking joining or the game screens.
- Fixed buttons sometimes missing a tap near their edge.
- Launch Party: your press now counts when you touch the button, not when you let go.
- Fixed phone countdowns running half a second ahead of the host screen.
- Fixed phones going to sleep mid-party after switching apps.
- Fixed phone screens being cut off by the browser bar or the notch.
- Fixed game screens that didn't fit smaller phones.
- Fixed host lists and the leaderboard running off the screen with many players.
- Fixed the lobby and the game introductions being cut off on small laptops.
- Fixed the phone leaderboard's Vote Skip button covering a row.
- Fixed the join form on iPhone sometimes missing the name field.
- Fixed a few spelling mistakes.
