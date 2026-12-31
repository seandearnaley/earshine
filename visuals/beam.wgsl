// @shader name("Beam") tags(animated, audio)
// @about("Two beams draw the sound itself on old glass: left above, right below.")

fn curved(uv: vec2f) -> vec2f {
  let c = uv * 2.0 - 1.0;
  return c * (1.0 + 0.035 * dot(c.yx, c.yx));
}

// How near the beam comes to this point, in points of the picture; and how fast it goes there.
fn nearest(at: vec2f, middle: f32, reach: f32, right: bool) -> vec2f {
  let w = frame.resolution.x;
  let h = frame.resolution.y;
  let i = floor(at.x * 511.0);
  var best = vec2f(1.0e6, 0.0);
  var from_ = vec2f(0.0);
  for (var k = -7; k <= 8; k++) {
    let x = (i + f32(k)) / 511.0;
    var y = 0.0;
    if (right) { y = wave_right(x); } else { y = wave_left(x); }
    let to = vec2f(x * w, (middle - y * reach) * h);
    if (k > -7) {
      let line = to - from_;
      let s = clamp(dot(at * vec2f(w, h) - from_, line) / max(dot(line, line), 0.0001), 0.0, 1.0);
      let d = length(at * vec2f(w, h) - from_ - line * s);
      if (d < best.x) { best = vec2f(d, length(line)); }
    }
    from_ = to;
  }
  return best;
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let c = curved(uv);
  let at = c * 0.5 + 0.5;
  let short = min(frame.resolution.x, frame.resolution.y);
  let thin = max(0.9, short / 620.0);
  let step_x = frame.resolution.x / 511.0;

  let gain = 0.20 + 0.10 * (1.0 - sound.loud);
  let a = nearest(at, 0.30, gain, false);
  let b = nearest(at, 0.70, gain, true);
  // The faster the beam, the less light it leaves.
  let la = sqrt(step_x / max(a.y, step_x));
  let lb = sqrt(step_x / max(b.y, step_x));
  let core = exp(-a.x * a.x / (thin * thin)) * la + exp(-b.x * b.x / (thin * thin)) * lb;
  let halo = (exp(-a.x / (short * 0.012)) * la + exp(-b.x / (short * 0.012)) * lb) * 0.10
    + (exp(-a.x / (short * 0.07)) * la + exp(-b.x / (short * 0.07)) * lb) * 0.022;

  // The glass goes on glowing, green, after the blue-white of the beam is gone.
  let slow = max(before(uv).a * fade(0.75), (core + halo * 1.2) * 0.5);
  var col = vec3f(0.55, 0.95, 1.0) * core * (1.5 + 1.2 * sound.kick) + vec3f(0.10, 0.62, 0.48) * halo;
  col += vec3f(0.015, 0.30, 0.10) * slow + vec3f(0.10, 0.35, 0.02) * slow * slow * 0.5;

  // Lines etched in the glass, ten across for each beam.
  let grid = vec2f(at.x * 20.0, at.y * 10.0);
  let g = abs(fract(grid + 0.5) - 0.5) * frame.resolution / vec2f(20.0, 10.0);
  let main_ = exp(-pow(abs(at.y - 0.30) * frame.resolution.y, 2.0)) + exp(-pow(abs(at.y - 0.70) * frame.resolution.y, 2.0));
  col += vec3f(0.05, 0.10, 0.085) * (exp(-g.x * g.x) + exp(-g.y * g.y)) * 0.11 + vec3f(0.05, 0.10, 0.085) * main_ * 0.18;

  // Old glass: darker towards the edge, a faint shine of the room.
  let e = max(abs(c.x), abs(c.y));
  let inside = 1.0 - smoothstep(0.985, 1.0, e);
  col += vec3f(0.0030, 0.0055, 0.0050) * (1.0 - 0.6 * dot(c, c) * 0.5);
  col *= inside * (1.0 - 0.45 * pow(dot(c, c) * 0.5, 1.5));
  col += vec3f(0.010, 0.012, 0.014) * smoothstep(0.55, 0.0, length((c - vec2f(-0.55, -0.75)) * vec2f(0.8, 2.2))) * inside;
  return vec4f(col, slow);
}
