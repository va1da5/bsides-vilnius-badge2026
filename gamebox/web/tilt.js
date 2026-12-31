// Phone acceleration (m/s², its own axes) in g towards the screen's right and bottom edges.
// angle = screen.orientation.angle. Apple reports the opposite sign of everyone else.
function tilt_from_motion(x, y, angle, apple) {
  const g = (apple ? 1 : -1) / 9.81
  const right = x * g, down = -y * g // of the phone held upright
  if (angle === 90) return [down, -right]
  if (angle === 180) return [-right, -down]
  if (angle === 270) return [-down, right]
  return [right, down]
}
