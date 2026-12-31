// @shader name("Ink") tags(animated, audio)
// @about("Ink dropped into water on bright paper: the melody pours it, each kick drops some, hats stir.")

const PAPER = vec3f(0.90, 0.865, 0.79);

fn mixed(at: vec2i) -> vec2f {
  var v = bitcast<vec2u>(at) * 1664525u + 1013904223u;
  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;
  v ^= v >> vec2u(16u);
  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;
  return vec2f(v >> vec2u(16u)) / 32767.5 - 1.0;
}

// Smooth noise and how it rises to the right and up. Turned by a quarter, that is a current that keeps the water together.
fn current(p: vec2f) -> vec2f {
  let i = vec2i(floor(p));
  let f = fract(p);
  let u = f * f * (3.0 - 2.0 * f);
  let du = 6.0 * f * (1.0 - f);
  let a = mixed(i).x;
  let b = mixed(i + vec2i(1, 0)).x;
  let c = mixed(i + vec2i(0, 1)).x;
  let d = mixed(i + vec2i(1, 1)).x;
  let rise = du * (vec2f(b - a, c - a) + (a - b - c + d) * u.yx);
  return vec2f(rise.y, -rise.x);
}

// How much of the paper's light each colour of ink takes away. Dark blue, red, ochre, green-blue.
fn ink(k: f32) -> vec3f {
  let w = fract(k) * 4.0;
  let a = vec3f(2.6, 1.5, 0.35);
  let b = vec3f(0.22, 2.5, 1.9);
  let c = vec3f(0.10, 0.75, 2.6);
  let d = vec3f(2.4, 0.55, 0.65);
  let t = smoothstep(0.25, 0.75, fract(w));
  if (w < 1.0) { return mix(a, b, t); }
  if (w < 2.0) { return mix(b, c, t); }
  if (w < 3.0) { return mix(c, d, t); }
  return mix(d, a, t);
}

// The first picture has nothing before it, which is black, but not ink: the fourth number tells.
fn taken(uv: vec2f) -> vec3f {
  let was = before(uv);
  return -log(clamp(was.rgb / PAPER, vec3f(0.004), vec3f(1.0))) * step(0.5, was.a);
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let t = frame.time;
  let dt = min(since_before(), 0.05);
  let p = aspect_uv(px);
  let size = frame.resolution / min(frame.resolution.x, frame.resolution.y);

  // Where the last drop fell, and how it pushes the water aside.
  let where_ = mixed(vec2i(i32(sound.kick_count), 31));
  let drop = where_ * vec2f(0.42 * size.x, 0.34 * size.y);
  let from_drop = p - drop;
  let far = length(from_drop);
  let push = from_drop / max(far, 0.01) * exp(-sound.kick_since * 5.0) * 0.85 * smoothstep(0.0, 0.05, far) * exp(-far * 6.0);

  var wind = current(p * 1.6 + vec2f(t * 0.05, -t * 0.03)) * (0.045 + 0.075 * sound.loud)
    + current(p * 4.3 + vec2f(-t * 0.11, t * 0.09)) * (0.020 + 0.050 * sound.mid)
    + current(p * 11.0 + vec2f(t * 0.3, t * 0.2)) * (0.006 + 0.028 * sound.hat);
  wind += push + vec2f(0.0, -0.012);
  let back = uv - vec2f(wind.x, -wind.y) * dt / size;

  // What the water carried here. A little sharper each time, against the blur of moving it.
  let one = 1.0 / frame.resolution;
  let here = taken(back);
  let r = taken(back + vec2f(one.x, 0.0));
  let l = taken(back - vec2f(one.x, 0.0));
  let u = taken(back + vec2f(0.0, one.y));
  let d = taken(back - vec2f(0.0, one.y));
  // Never beyond what is there: otherwise it would make ink out of nothing.
  let sharp = here + (here - (r + l + u + d) * 0.25) * 0.16;
  var a = clamp(sharp, min(here, min(min(r, l), min(u, d))), max(here, max(max(r, l), max(u, d)))) * fade(9.0);

  // The kick's drop, with an uneven edge.
  let rough = gnoise(from_drop * 16.0 + where_ * 9.0) * 0.4 + gnoise(from_drop * 41.0) * 0.18;
  let round_ = 0.028 + 0.075 * sqrt(clamp(sound.kick_since * 4.0, 0.0, 1.0));
  let falls = step(sound.kick_since, 0.22) * (1.0 - smoothstep(0.55, 1.0, far / round_ + rough));
  a += ink(sound.kick_count * 0.137) * falls * dt * 9.0;

  // The melody pours from two pens that draw slow loops.
  for (var k = 0; k < 2; k++) {
    let f = f32(k);
    let pen = vec2f(sin(t * (0.31 + 0.13 * f) + f * 2.4) * 0.40 * size.x, sin(t * (0.47 - 0.11 * f) + f * 4.0) * 0.32 * size.y);
    let high = band(0.35 + 0.3 * f);
    let width = 0.008 + 0.030 * high;
    let off = length(p - pen + 0.012 * mixed(vec2i(i32(t * 30.0), k)));
    a += ink(0.33 + 0.4 * f + t * 0.013 + 0.25 * sound.melody) * exp(-off * off / (width * width)) * high * high * dt * 60.0;
  }

  a = min(a, vec3f(5.0));
  return vec4f(PAPER * exp(-a), 1.0);
}
