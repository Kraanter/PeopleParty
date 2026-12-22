// The player name policy (docs/ui-requirements.md §2), checked by the join form before it connects.
// The backend checks the same rules on the decoded name (backend/src/util/player_name.h).

export const PLAYER_NAME_MAX = 16

const REJECTED = /[/\\?#%]/
// C0 controls, DEL and C1 controls
// eslint-disable-next-line no-control-regex
const CONTROL = /[\u0000-\u001f\u007f-\u009f]/

export type PlayerNameCheck =
  | { name: string; error?: undefined }
  | { name?: undefined; error: string }

// The trimmed name, or why it can't be used. Length counts code points, so an emoji counts as 1
export function checkPlayerName(raw: string): PlayerNameCheck {
  const name = raw.replace(/^ +| +$/g, '')
  if (name.length === 0) return { error: 'Enter a name.' }
  if ([...name].length > PLAYER_NAME_MAX) {
    return { error: `A name is at most ${PLAYER_NAME_MAX} characters.` }
  }
  if (REJECTED.test(name)) return { error: "A name can't contain / \\ ? # or %." }
  if (CONTROL.test(name)) return { error: "The name contains a character that can't be used." }
  return { name }
}
