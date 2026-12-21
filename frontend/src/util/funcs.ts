export const debounce = (func: Function, wait: number) => {
  let timeout: number | undefined
  return (...args: any[]) => {
    clearTimeout(timeout)
    timeout = setTimeout(() => {
      func(...args)
    }, wait)
  }
}

// A countdown's time left as m:ss, rounded up like the host screens (`Math.ceil`): 1.3 s left shows
// 0:02, and 0:00 only once the time is up. Rounding to the nearest second instead made the phones
// show each second half a second early (and 59.5 s as 0:60).
export function formatMilliseconds(miliseconds: number) {
  const totalSeconds = Math.max(0, Math.ceil(miliseconds / 1000))
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60
  return `${minutes}:${seconds < 10 ? '0' : ''}${seconds}`
}

export function unLerp(start: number, end: number, t: number) {
  return (t - start) / (end - start)
}

export function lerp(start: number, end: number, t: number) {
  return start * (1 - t) + end * t
}
