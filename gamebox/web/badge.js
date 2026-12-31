// The page's side of web.c: canvas, LEDs, buttons, tilt, sliders and saved numbers.
const MAX_TILT = 45 // degrees
const KEY_TILT = 15

const $ = (selector) => document.querySelector(selector)
const board = $('#board')
const lcd = $('#lcd').getContext('2d')
const image = lcd.createImageData(320, 240)
const pixels = new Uint32Array(image.data.buffer)

// ---- Buttons ----

const KEYS = { Escape: 1, KeyM: 1, ArrowUp: 2, ArrowDown: 4, ArrowLeft: 8, ArrowRight: 16 } // the BTN_ bits of badge.h
const buttons = [...document.querySelectorAll('#buttons button')]

function set_button(bit, down) {
  if (down) badge.pressed |= bit & ~badge.held
  badge.held = down ? badge.held | bit : badge.held & ~bit
  buttons.forEach((b, i) => b.classList.toggle('down', !!((badge.held >> i) & 1)))
}

buttons.forEach((b, i) => {
  b.addEventListener('pointerdown', (e) => {
    b.setPointerCapture(e.pointerId)
    set_button(1 << i, true)
  })
  b.addEventListener('lostpointercapture', () => set_button(1 << i, false))
})

// ---- Tilt: drag the board, or hold WASD; a phone's motion sensor (phone.js) replaces both ----

const TILT_KEYS = { KeyA: [-1, 0], KeyD: [1, 0], KeyW: [0, -1], KeyS: [0, 1] }
const tilt_keys = new Set()
let tilt_right = 0 // degrees
let tilt_down = 0

function set_tilt(right, down) {
  const limit = (v) => Math.max(-MAX_TILT, Math.min(MAX_TILT, v))
  tilt_right = limit(right)
  tilt_down = limit(down)
  board.style.transform = right || down ? `rotateX(${-tilt_down}deg) rotateY(${tilt_right}deg)` : ''
}

let drag = null
board.addEventListener('pointerdown', (e) => {
  if (e.target.closest('button')) return
  board.setPointerCapture(e.pointerId)
  drag = { x: e.clientX, y: e.clientY }
})
board.addEventListener('pointermove', (e) => {
  if (drag) set_tilt((e.clientX - drag.x) / 5, (e.clientY - drag.y) / 5)
})
board.addEventListener('lostpointercapture', (e) => {
  if (e.target !== board) return // a button's
  drag = null
  set_tilt(0, 0)
})

function key(e, down) {
  if (down && (e.ctrlKey || e.metaKey || e.altKey)) return // leave browser shortcuts alone
  if (down && e.target instanceof HTMLInputElement && e.code !== 'Escape') return // the arrows move the focused slider
  if (e.code in KEYS) set_button(KEYS[e.code], down)
  else if (e.code in TILT_KEYS) {
    if (down) tilt_keys.add(e.code)
    else tilt_keys.delete(e.code)
    let right = 0, bottom = 0
    for (const k of tilt_keys) {
      right += TILT_KEYS[k][0] * KEY_TILT
      bottom += TILT_KEYS[k][1] * KEY_TILT
    }
    set_tilt(right, bottom)
  } else return
  e.preventDefault()
}
addEventListener('keydown', (e) => key(e, true))
addEventListener('keyup', (e) => key(e, false))
addEventListener('contextmenu', (e) => e.preventDefault()) // a long press or right click must not interrupt a game
// iPhones still select text or show the magnifier on a long press, whatever the CSS says. This also stops clicks on the board.
board.addEventListener('touchstart', (e) => e.preventDefault(), { passive: false })
addEventListener('blur', () => { // key releases are not reported to an unfocused page
  set_button(31, false)
  tilt_keys.clear()
  set_tilt(0, 0)
})

// The arrows go back to the game once the mouse lets go of a slider.
document.querySelectorAll('aside input').forEach((input) => input.addEventListener('pointerup', () => input.blur()))

// ---- Crashes, and the address that names a game ----

const crashed = (error) => {
  $('#crash').textContent = `Crashed, see the console: ${error?.message ?? error}`
}
addEventListener('error', (e) => crashed(e.error ?? e.message))
addEventListener('unhandledrejection', (e) => crashed(e.reason))
addEventListener('hashchange', () => location.reload())

// ---- What web.c calls ----

const leds = Array.from({ length: 14 }, (_, i) => $(`#led${i}`))
let stats_at = 0
let frames = 0
let sent_ms = 0

globalThis.badge = {
  held: 0,
  pressed: 0, // since the last take_pressed()
  take_pressed() {
    const pressed = badge.pressed
    badge.pressed = 0
    return pressed
  },

  show(panel, send_ms) {
    if (send_ms) {
      for (let i = 0; i < panel.length; i++) {
        const c = panel[i], r = c >> 11, g = (c >> 5) & 63, b = c & 31
        pixels[i] = 0xff000000 | (((b << 3) | (b >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | (r << 3) | (r >> 2)
      }
      lcd.putImageData(image, 0, 0)
    }
    frames++
    sent_ms += send_ms
    const now = performance.now()
    if (now - stats_at < 500) return
    $('#stats').textContent = `${Math.round((frames * 1000) / (now - stats_at))} fps, LCD ${(sent_ms / frames).toFixed(1)} ms per frame`
    stats_at = now
    frames = sent_ms = 0
  },

  leds(rgb) {
    // LEDs are linear and very bright, screens are not: the 45 of 255 that games use at most is full brightness here.
    const screen = (v) => Math.min(255, Math.round(560 * (v / 255) ** 0.45))
    leds.forEach((led, i) => {
      const [r, g, b] = rgb.subarray(i * 3, i * 3 + 3)
      const on = r || g || b
      const glow = `rgb(${screen(r)} ${screen(g)} ${screen(b)})`
      const white = 0.3 * screen(Math.max(r, g, b)) // the lamp itself looks paler than its glow
      led.style.fill = on ? `rgb(${screen(r) + white} ${screen(g) + white} ${screen(b) + white})` : ''
      led.style.filter = on ? `drop-shadow(0 0 10px ${glow}) drop-shadow(0 0 24px ${glow}) drop-shadow(0 0 50px ${glow})` : ''
    })
  },

  // The LED behind the LCD is linear, screens are not.
  backlight(percent) { lcd.canvas.style.filter = percent < 100 ? `brightness(${(percent / 100) ** 0.45})` : '' },

  // In g, towards the screen's right and bottom edges.
  tilt: () => sensor ?? [tilt_right, tilt_down].map((degrees) => Math.sin((degrees * Math.PI) / 180)),
  air: (what) => ($('#air-ok').checked ? Math.round($(['#temperature', '#humidity'][what]).valueAsNumber * 10) : -1000),
  battery: () => $('#battery').valueAsNumber,
  charging: () => $('#charging').checked,

  load: () => JSON.parse(localStorage.getItem('gamebox-flash')) ?? [],
  save: (words) => localStorage.setItem('gamebox-flash', JSON.stringify(words)),
  wants: (name) => name.toLowerCase().replaceAll(' ', '-') === location.hash.slice(1),
}
