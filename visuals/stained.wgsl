// @shader name("Stained") tags(animated, audio)
// @about("A window of coloured glass. Snares break it, and it grows together in another pattern.")

// The fourth number counts the patterns.

struct Piece { mid: vec2f, id: vec2f, to_edge: f32 }

fn middle(cell: vec2f, seed: f32) -> vec2f { return 0.5 + 0.42 * (hash22(cell + seed * 17.0) * 2.0 - 1.0); }

fn piece(p: vec2f, seed: f32) -> Piece {
  let i = floor(p);
  let f = fract(p);
  var best = 9.0;
  var cell = vec2f(0.0);
  var off = vec2f(0.0);
  for (var y = -1; y <= 1; y++) { for (var x = -1; x <= 1; x++) {
    let c = vec2f(f32(x), f32(y));
    let d = c + middle(i + c, seed) - f;
    if (dot(d, d) < best) { best = dot(d, d); cell = c; off = d; }
  } }
  var edge = 9.0;
  for (var y = -2; y <= 2; y++) { for (var x = -2; x <= 2; x++) {
    let c = cell + vec2f(f32(x), f32(y));
    let d = c + middle(i + c, seed) - f;
    let between = d - off;
    if (dot(between, between) > 0.0001) { edge = min(edge, dot(0.5 * (d + off), normalize(between))); }
  } }
  return Piece(p + off, i + cell, edge);
}

fn glass(k: f32) -> vec3f {
  let a = array<vec3f, 7>(vec3f(0.80, 0.02, 0.03), vec3f(0.95, 0.26, 0.02), vec3f(0.95, 0.60, 0.06), vec3f(0.02, 0.34, 0.12), vec3f(0.01, 0.10, 0.62), vec3f(0.02, 0.40, 0.70), vec3f(0.34, 0.03, 0.42));
  return a[i32(fract(k) * 6.999)];
}

// The light that comes through one pattern. `grown`: 0 only leads, 1 whole.
fn window_(p: vec2f, seed: f32, grown: f32, fine: f32) -> vec3f {
  let w = piece(p, seed);
  let pick = hash32(w.id + seed * 3.0);
  let lead = 0.035 + (1.0 - grown) * (0.30 + 0.35 * pick.y);
  let inside = smoothstep(lead, lead + fine, w.to_edge);
  let pitch = fract(pick.x * 0.6 + 0.4 * clamp(w.mid.y * 0.12 + 0.5, 0.0, 1.0));
  let loud = band(pitch);
  let streaks = 0.82 + 0.22 * gnoise(p * vec2f(3.0, 9.0) + pick.yz * 40.0) + 0.12 * gnoise(p * 17.0 + pick.xy * 9.0);
  // Thicker towards the lead, and a bright edge where the light breaks.
  let thick = mix(0.55, 1.0, smoothstep(0.0, 0.28, w.to_edge));
  let shine = exp(-pow((w.to_edge - lead - 0.035) * 34.0, 2.0)) * 0.35;
  let base = glass(pick.z + 0.13 * floor(sound.kick_count / 16.0));
  return base * inside * streaks * thick * (0.16 + 1.5 * loud * loud + shine);
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let t = frame.time;
  let size = frame.resolution / min(frame.resolution.x, frame.resolution.y);
  let scale = mix(5.6, 3.4, clamp((size.x - 1.9) / 2.5, 0.0, 1.0));
  let p = aspect_uv(px);

  let s = sound.snare_since;
  let count = before(uv).a + select(0.0, 1.0, s < since_before() && t > 0.3);
  let fine = 0.02 + 4.0 * scale / min(frame.resolution.x, frame.resolution.y);

  // The sun behind the window goes slowly to and fro and jumps up on a kick.
  let sun = vec2f(sin(t * 0.13) * 0.3 * size.x, 0.12 + 0.12 * sin(t * 0.09));
  let away = length((p - sun) / vec2f(size.x * 0.75, 1.0));
  let day = (0.35 + 0.75 * sound.loud + 1.1 * sound.kick) * exp(-away * 1.7) + 0.14 + 0.16 * sound.loud;

  let growth = smoothstep(0.0, 1.0, clamp((s - 0.10) / 0.42, 0.0, 1.0));
  var col = window_(p * scale, count, growth, fine) * growth;
  if (s < 0.38) {
    // The old pieces fly apart and go out.
    let burst = s * (0.9 + 1.2 * s);
    let from_ = p * scale / (1.0 + burst * 0.9);
    col += window_(from_ + 0.12 * burst * gnoise(p * 3.0), count - 1.0, 1.0 - 0.8 * clamp(s / 0.38, 0.0, 1.0), fine) * pow(1.0 - s / 0.38, 1.5) * 1.6;
    // White light through the cracks.
    let w = piece(from_, count - 1.0);
    col += vec3f(1.0, 0.92, 0.78) * exp(-w.to_edge * 30.0) * sound.snare * exp(-s * 9.0) * 0.9;
  }
  col *= day * 1.9;
  // Light in the dusty air in front of it.
  col += before(uv + (uv - 0.5 - vec2f(sun.x, -sun.y) / size) * -0.02).rgb * fade(0.35) * 0.35;
  col *= 1.0 - 0.45 * smoothstep(0.5, 1.2, length(p / vec2f(size.x, 1.0)) * 1.5);
  return vec4f(col, count);
}
