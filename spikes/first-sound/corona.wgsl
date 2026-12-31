// @shader name("Corona") tags(animated, audio)
// @about("An eclipse whose corona is the song's spectrum: bass at the bottom, treble at the top.")
struct Params {
  // Sixteen frequency bands, low to high, each 0..1.
  // @vec default(0, 0, 0, 0)
  bands_a: vec4f,
  // @vec default(0, 0, 0, 0)
  bands_b: vec4f,
  // @vec default(0, 0, 0, 0)
  bands_c: vec4f,
  // @vec default(0, 0, 0, 0)
  bands_d: vec4f,
  // @range(0, 1) default(0)
  bass: f32,
  // @range(0, 1) default(0)
  treble: f32,
  // Jumps to 1 on a kick, then falls away.
  // @range(0, 1) default(0)
  kick: f32,
  // Seconds since that kick.
  // @range(0, 10) default(10)
  since: f32,
}

// The level at x = 0..15, blended between neighbouring bands.
fn level(x: f32) -> f32 {
  let k = vec4f(0.0, 1.0, 2.0, 3.0);
  let one = vec4f(1.0);
  let zero = vec4f(0.0);
  return dot(params.bands_a, max(zero, one - abs(k - vec4f(x))))
    + dot(params.bands_b, max(zero, one - abs(k + vec4f(4.0) - vec4f(x))))
    + dot(params.bands_c, max(zero, one - abs(k + vec4f(8.0) - vec4f(x))))
    + dot(params.bands_d, max(zero, one - abs(k + vec4f(12.0) - vec4f(x))));
}

fn heat(t: f32) -> vec3f {
  let ember = vec3f(1.0, 0.22, 0.05);
  let gold = vec3f(1.0, 0.72, 0.28);
  let ice = vec3f(0.35, 0.75, 1.0);
  return mix(mix(ember, gold, smoothstep(0.0, 0.45, t)), ice, smoothstep(0.45, 1.0, t));
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let p = aspect_uv(px) * (1.0 - 0.035 * params.kick);
  let r = length(p);
  let n = p / max(r, 0.0001);
  let t = frame.time;

  // 0 at the bottom, 1 at the top, the same on both sides.
  let turn = abs(atan2(p.x, -p.y)) / PI;
  let lv = level(turn * 15.0);

  // Slow smoke behind everything, pushed outward by the bass.
  let drift = vec2f(t * 0.03, -t * 0.02);
  let warp = vec2f(gnoise(p * 2.2 + drift), gnoise(p * 2.2 - drift + vec2f(5.2, 1.3)));
  let smoke = fbm(p * (2.4 - 0.5 * params.bass) + warp * 1.6 - drift, 3) * 0.55 + 0.5;
  var col = mix(vec3f(0.012, 0.010, 0.028), vec3f(0.16, 0.035, 0.12), smoothstep(0.35, 0.95, smoke)) * (0.55 + 0.9 * params.bass);

  // The corona: flame height follows the band at this angle.
  let edge = 0.165 + 0.018 * params.bass + 0.022 * params.kick;
  let d = r - edge;
  // Noise on the direction alone has no seam; sliding it over time makes the rays waver.
  let flick = gnoise(n * (4.5 + r) + vec2f(t * 0.55, -t * 0.4)) * 0.7 + 0.5;
  let fine = gnoise(n * (15.0 + 2.0 * r) + vec2f(-t * 0.9, t * 0.7)) * 0.7 + 0.5;
  let reach = 0.012 + (0.05 + 0.20 * lv) * lv * (0.55 + 0.9 * flick);
  let flame = exp(-max(d, 0.0) / reach) * smoothstep(-0.006, 0.004, d);
  col += heat(turn) * flame * (0.30 + 1.9 * lv) * (0.65 + 0.7 * fine);

  // A thin bright rim, and a wide soft halo.
  let rim = exp(-abs(d) / 0.0028);
  col += mix(vec3f(1.0, 0.86, 0.7), heat(turn), 0.35) * rim * (0.55 + 1.1 * lv + 0.8 * params.kick);
  col += heat(turn) * 0.05 * (0.4 + 1.4 * params.bass) / (0.12 + max(d, 0.0) * 3.0) * smoothstep(-0.01, 0.01, d);

  // Each kick throws off one ring.
  let ring = edge + 0.02 + params.since * 0.75;
  let wave = exp(-abs(r - ring) / (0.004 + 0.012 * params.since)) * exp(-params.since * 4.5);
  col += vec3f(1.0, 0.55, 0.32) * wave * 0.65;

  // Sparks with the treble: at most one round point per cell.
  let grid = p * 34.0;
  let cell = floor(grid);
  let pick = hash32(cell);
  let off = grid - cell - vec2f(0.2) - 0.6 * pick.xy;
  let lit = step(0.955, pick.z) * (0.5 + 0.5 * sin(t * 5.0 + pick.x * TAU));
  let spark = exp(-dot(off, off) * 420.0) + 0.16 * exp(-dot(off, off) * 60.0);
  col += vec3f(0.8, 0.9, 1.0) * spark * lit * (0.25 + 2.2 * params.treble) * smoothstep(edge, edge + 0.12, r);

  // The dark disc, then a soft shoulder so bright parts roll off instead of clipping.
  col *= mix(0.05, 1.0, smoothstep(-0.012, 0.0, d));
  col = vec3f(1.0) - exp(-col * 1.45);
  col *= 1.0 - 0.45 * smoothstep(0.45, 1.05, r);
  let g = grain(px, 0.012);
  return vec4f(clamp(col + vec3f(g), vec3f(0.0), vec3f(1.0)), 1.0);
}
