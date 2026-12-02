// The session a client can resume after its WebSocket drops (see /resume/:room/:token in the
// backend). sessionStorage, not localStorage: it survives a reload of this tab but is per tab, so
// several players can still be tested from one browser. Every access is guarded because storage
// can be unavailable (private mode, blocked site data).

export type SessionRole = 'host' | 'player'

export interface StoredSession {
  room: string
  token: string
  name: string
}

const storageKey = (role: SessionRole) => `peopleparty:session:${role}`

export function saveSession(role: SessionRole, session: StoredSession) {
  try {
    sessionStorage.setItem(storageKey(role), JSON.stringify(session))
  } catch {
    // reconnecting still works from memory, only a full reload can't resume
  }
}

export function loadSession(role: SessionRole): StoredSession | null {
  try {
    const raw = sessionStorage.getItem(storageKey(role))
    if (!raw) return null
    const parsed = JSON.parse(raw)
    if (
      typeof parsed?.room === 'string' &&
      typeof parsed?.token === 'string' &&
      typeof parsed?.name === 'string'
    ) {
      return parsed
    }
  } catch {
    // fall through
  }
  return null
}

export function clearSession(role: SessionRole) {
  try {
    sessionStorage.removeItem(storageKey(role))
  } catch {
    // nothing to clear
  }
}
