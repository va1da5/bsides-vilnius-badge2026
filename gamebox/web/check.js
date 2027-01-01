// Runs the browser build in Node: random buttons and tilt in every game of the menu. A crash or a stack overflow fails it.
const assert = require('node:assert')

// The motion sensor must tilt the badge the same way however the phone is turned. At rest it reads up: -x when the right edge is lowered.
const { readFileSync } = require('node:fs')
const tilt_from_motion = new Function(`${readFileSync(`${__dirname}/tilt.js`)}; return tilt_from_motion`)()
for (const [x, y, angle, right, down] of [
  [-9.81, 0, 0, 1, 0], [0, 9.81, 0, 0, 1], [0, 9.81, 90, 1, 0], [9.81, 0, 90, 0, 1],
  [0, -9.81, 270, 1, 0], [-9.81, 0, 270, 0, 1], [9.81, 0, 180, 1, 0],
])
  for (const apple of [false, true]) {
    const t = tilt_from_motion(apple ? -x : x, apple ? -y : y, angle, apple)
    assert(Math.abs(t[0] - right) < 1e-9 && Math.abs(t[1] - down) < 1e-9, `turned ${angle}: ${t}`)
  }

// Virtual time, so minutes of play take seconds.
let now = 0
Object.defineProperty(globalThis, 'performance', { value: { now: () => now } })
globalThis.setTimeout = (done, ms) => setImmediate(() => { now += Math.max(1, ms || 0); done() })

let seed = 1
const random = (n) => (seed = (seed * 48271) % 2147483647) % n

function* player() {
  const tap = function* (bit) { yield bit; yield 0 }
  yield* tap(2) // skips the welcome animation
  for (let game = 0; game < GAMES.length; game++) {
    pictures = new Set()
    yield* tap(16)
    for (let i = 0; i < 4000; i++) yield i % 8 ? badge.held : 2 << random(5) & 30 // no MENU, sometimes nothing
    assert(pictures.size > 5, `game ${game} shows only ${pictures.size} pictures`)
    if (GAMES[game] === 'PATCH NIGHT') // hold MENU, QUIT, then EXIT on the title; a few times, as the first may only leave the report
      for (let i = 0; i < 20 && !in_menu(); i++) {
        for (let k = 0; k < 20; k++) yield 1
        for (const bit of [0, 2, 16, 8]) if (!in_menu()) yield* tap(bit)
      }
    else if (['OWLWELL', 'AETHER ORB'].includes(GAMES[game])) // have their own pause menus: these buttons lead out of every screen sooner or later
      for (let i = 0; i < 400 && !in_menu(); i++) yield* tap([1, 1, 2, 8, 16][random(5)])
    else for (let i = 0; i < 120; i++) yield 1 // leaves
    assert(in_menu(), `${GAMES[game]} cannot be left`)
    yield* tap(4)
  }
}

const GAMES = readFileSync(`${__dirname}/../main.c`, 'utf8').match(/^ {2}\{"[^"]+", "[^"]+", \w+, \w+\},$/gm).map((line) => line.split('"')[1])
let pictures = new Set(), saves = 0, screen
const in_menu = () => GAMES.every((_, i) => screen[(67 + i * 12) * 320 + 315] === 0xffff) // its column of dots
const play = player()

globalThis.badge = {
  held: 0,
  pressed: 0,
  take_pressed() {
    const pressed = badge.pressed
    badge.pressed = 0
    return pressed
  },
  show(panel) {
    screen = panel
    let hash = 0
    for (const c of panel) hash = (hash * 31 + c) | 0
    pictures.add(hash)
    const { value, done } = play.next()
    if (done) {
      assert(saves > 0, 'nothing was saved')
      console.log(`${GAMES.length} games played, ${Math.round(now / 1000)} s of badge time, ${saves} saves`)
      process.exit(0)
    }
    badge.pressed |= value & ~badge.held
    badge.held = value
  },
  leds() {},
  backlight() {},
  tilt: () => [Math.sin(now / 700) / 2, Math.cos(now / 900) / 2],
  air: (what) => [224, 450][what],
  battery: () => 3900,
  charging: () => false,
  load: () => [],
  save: () => saves++,
  wants: () => false,
}
require('../build/web/gamebox.js')
