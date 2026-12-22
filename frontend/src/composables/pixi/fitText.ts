import type { Text } from 'pixi.js'

// Sets `text` to `full`, or to its longest prefix (by code point) plus "…" that is at most `maxWidth`
// wide: a canvas name shown whole or truncated with an ellipsis (docs/ui-requirements.md §2)
export function fitText(text: Text, full: string, maxWidth: number): void {
  text.text = full
  if (text.width <= maxWidth) return
  const chars = [...full]
  let lo = 0
  let hi = chars.length - 1
  while (lo < hi) {
    const mid = Math.ceil((lo + hi) / 2)
    text.text = `${chars.slice(0, mid).join('').trimEnd()}…`
    if (text.width <= maxWidth) lo = mid
    else hi = mid - 1
  }
  text.text = `${chars.slice(0, lo).join('').trimEnd()}…`
}
