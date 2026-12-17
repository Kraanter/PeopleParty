// PP_VISUAL_DEBUG=1 logs the driver's steps, for a replay that hangs
const DEBUG = process.env.PP_VISUAL_DEBUG === '1'

export function debug(...parts: unknown[]) {
  if (DEBUG) console.log('[visual]', ...parts)
}
