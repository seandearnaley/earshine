// @shader name("Beam") tags(animated, audio)
// @about("Two beams draw the sound itself on old glass: left above, right below.")
struct Params {
  // @enum(green, amber, blue) default(green) label("Glass")
  glass: u32,
  // @range(0.2, 3) step(0.05) default(1.1) label("Afterglow") hint("Seconds until it is gone")
  glow: f32,
}

// The fourth number of every point is how much the glass still glows there.

fn curved(uv: vec2f) -> vec2f {
  let c = uv * 2.0 - 1.0;
  return c * (1.0 + 0.022 * dot(c.yx, c.yx));
}

// How far the beam is from this point, in points of the picture; and how fast it goes there.
fn nearest(at: vec2f, middle: f32, reach: f32, right: bool) -> vec2f {
  let size = frame.resolution;
  let p = at * size;
  let i = floor(at.x * 511.0);
  var best = vec2f(1.0e6, 0.0);
  var last = vec2f(0.0);
  for (var k = -7; k <= 8; k++) {
    let x = (i + f32(k)) / 511.0;
    var y = 0.0;
    if (right) { y = wave_right(x); } else { y = wave_left(x); }
    let to = vec2f(x, middle - y * reach) * size;
    if (k > -7) {
      let line = to - last;
      let s = clamp(dot(p - last, line) / max(dot(line, line), 0.0001), 0.0, 1.0);
      let d = length(p - last - line * s);
      if (d < best.x) { best = vec2f(d, length(line)); }
    }
    last = to;
  }
  return best;
}

// A line one point of the window wide, `d` points of the picture away.
fn etched(d: f32) -> f32 { return exp(-d * d / (frame.dpr * frame.dpr * 0.5)); }

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let size = frame.resolution;
  let c = curved(uv);
  let at = c * 0.5 + 0.5;
  let short = min(size.x, size.y);

  // What the beam is made of, what glows after it, and what is left of that at the very end.
  var beam = vec3f(0.60, 1.0, 0.90);
  var fresh = vec3f(0.05, 0.62, 0.30);
  var old = vec3f(0.02, 0.26, 0.09);
  if (params.glass == 1u) { beam = vec3f(1.0, 0.80, 0.45); fresh = vec3f(0.85, 0.33, 0.03); old = vec3f(0.36, 0.09, 0.01); }
  if (params.glass == 2u) { beam = vec3f(0.70, 0.90, 1.0); fresh = vec3f(0.10, 0.38, 0.95); old = vec3f(0.05, 0.10, 0.42); }

  // Switched on, the beams open from the middle.
  let on = smoothstep(0.0, 0.9, frame.time);
  let open = smoothstep(0.0, 0.02, on * 1.05 - abs(c.x));

  let reach = 0.205 * on;
  let a = nearest(at, 0.27, reach, false);
  let b = nearest(at, 0.73, reach, true);
  // The faster the beam, the less light it leaves.
  let even = size.x / 511.0;
  let light = vec2f(sqrt(even / max(a.y, even)), sqrt(even / max(b.y, even))) * open;
  let d = vec2f(a.x, b.x);
  // A kick drives the beam harder: brighter and a little wider.
  let thin = max(0.95, short / 560.0) * (1.0 + 0.45 * sound.kick);
  let core = dot(exp(-d * d / (thin * thin)), light);
  let near = dot(exp(-d / (short * 0.010)), light);
  let far = dot(exp(-d / (short * 0.060)), light);

  // The glass forgets bright light quickly and faint light slowly, and the light creeps a little to the sides.
  let one = 1.5 * frame.dpr / size;
  let here = before(uv).a;
  let beside = (before(uv + vec2f(one.x, 0.0)).a + before(uv - vec2f(one.x, 0.0)).a + before(uv + vec2f(0.0, one.y)).a + before(uv - vec2f(0.0, one.y)).a) * 0.25;
  let creep = 1.0 - exp(-since_before() * 5.0);
  let was = max(mix(here, beside, creep), 0.0);
  let left = was * fade(params.glow) / (1.0 + 5.0 * was * since_before());
  let glow = max(left, core * 0.62 + near * 0.10);

  var col = beam * core * (1.35 + 1.5 * sound.kick) + fresh * (near * 0.20 + far * (0.030 + 0.045 * sound.kick));
  col += mix(old, fresh, smoothstep(0.05, 0.55, glow)) * glow * 0.75;

  // Etched into the glass: squares, eight of them high, and a scale along the middle of each beam. The glow lights them.
  let square = size.y / 8.0;
  let from_ = (at - 0.5) * size;
  let g = abs(fract(from_ / square + 0.5) - 0.5) * square;
  let fine = abs(fract(from_.x / square * 5.0 + 0.5) - 0.5) * square * 0.2;
  let row = min(abs(at.y - 0.27), abs(at.y - 0.73)) * size.y;
  let marks = etched(fine) * (1.0 - smoothstep(square * 0.09, square * 0.09 + 1.0, row));
  let lines = max(max(etched(g.x), etched(g.y)) * 0.55, max(etched(row), marks));
  col += (fresh * 0.4 + 0.03) * lines * (0.075 + 0.9 * far + 0.25 * glow);

  // Old glass: rounded corners, darker towards the edge, and the faint shine of a window in the room.
  let edge = (abs(c) - 1.0) * size * 0.5 + short * 0.05;
  let inside = 1.0 - smoothstep(-1.5, 0.5, (length(max(edge, vec2f(0.0))) + min(max(edge.x, edge.y), 0.0) - short * 0.05) / frame.dpr);
  col += old * (0.020 + 0.030 * sound.bass * sound.loud);
  col *= 1.0 - 0.40 * pow(dot(c, c) * 0.5, 1.6);
  let shine = smoothstep(0.9, 0.0, length((c - vec2f(-0.62, -0.95)) * vec2f(0.9, 1.5)));
  col += vec3f(0.010, 0.012, 0.014) * shine * shine;
  return vec4f(col * inside, glow * inside);
}
