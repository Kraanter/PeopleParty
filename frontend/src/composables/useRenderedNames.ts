import { watch, type Ref } from 'vue'

// The test hook of a canvas that draws player names on a screen that must account for every player
// (docs/ui-requirements.md §3 and §5, H3): its container lists the names drawn now
// (data-rendered-names, the full names, even when a label is drawn truncated) and how many players it
// counts without drawing them (data-hidden-count, only with a "+M more" drawn on the canvas).
// Returns report(shown, hidden), which writes the two attributes when they change. A static canvas
// calls it once after drawing; an animated one from its render callback. A report made before the
// container is mounted (a scene built from an immediate watch) is written once it is.
export function useRenderedNames(container: Ref<HTMLElement | null>) {
  let last = ''
  let pending: { names: string; hidden: number } | null = null
  const write = (el: HTMLElement, names: string, hidden: number) => {
    el.setAttribute('data-rendered-names', names)
    el.setAttribute('data-hidden-count', String(hidden))
  }
  watch(container, (el) => {
    if (!el || !pending) return
    write(el, pending.names, pending.hidden)
    pending = null
  })
  return function report(shown: string[], hidden = 0) {
    const names = JSON.stringify(shown)
    const key = `${names}|${hidden}`
    if (key === last) return
    last = key
    const el = container.value
    if (el) write(el, names, hidden)
    else pending = { names, hidden }
  }
}
