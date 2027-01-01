// @shader name("Corona") tags(animated, audio)
// @about("An eclipse on fire with the song: bass burns at the bottom, treble at the top.")
struct Params {
  // @range(0.4, 1.6) step(0.01) default(1) label("Flames") hint("How far they reach")
  flames: f32,
  // @range(0, 1) step(0.01) default(1) label("Changing colours")
  wander: f32,
}

// The fourth number of every point is its heat. It streams away from the disc, whirls and cools.

fn mixed(at: vec2i) -> vec2f {
  var v = bitcast<vec2u>(at) * 1664525u + 1013904223u;
  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;
  v ^= v >> vec2u(16u);
  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;
  return vec2f(v >> vec2u(16u)) / 32767.5 - 1.0;
}

// Two smooth random numbers from -1 to 1.
fn wander2(p: vec2f) -> vec2f {
  let i = vec2i(floor(p));
  let f = fract(p);
  let u = f * f * (3.0 - 2.0 * f);
  return mix(mix(mixed(i), mixed(i + vec2i(1, 0)), u.x), mix(mixed(i + vec2i(0, 1)), mixed(i + vec2i(1, 1)), u.x), u.y);
}

// Three sets of colours, from the bottom over the sides to the top: fire, dusk and sea. `which` goes round, one a set.
fn colours(turn: f32, which: f32) -> vec3f {
  let side = smoothstep(0.02, 0.42, turn);
  let top = smoothstep(0.46, 0.86, turn);
  let fire = mix(mix(vec3f(1.0, 0.085, 0.012), vec3f(1.0, 0.36, 0.055), side), vec3f(0.10, 0.42, 1.0), top);
  let dusk = mix(mix(vec3f(1.0, 0.035, 0.16), vec3f(1.0, 0.20, 0.13), side), vec3f(0.30, 0.14, 1.0), top);
  let sea = mix(mix(vec3f(0.05, 0.13, 1.0), vec3f(0.03, 0.52, 0.80), side), vec3f(0.62, 0.72, 0.95), top);
  let w = fract(which / 3.0) * 3.0;
  let to = smoothstep(0.0, 1.0, fract(w));
  if (w < 1.0) { return mix(fire, dusk, to); }
  if (w < 2.0) { return mix(dusk, sea, to); }
  return mix(sea, fire, to);
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let t = frame.time;
  let punch = sound.kick * sound.kick;
  let p = aspect_uv(px) * (1.0 - 0.045 * punch);
  let size = frame.resolution / min(frame.resolution.x, frame.resolution.y);
  // On the wide glass the disc is larger, and the wind blows to the sides.
  let wide = clamp((size.x - 1.9) / 2.5, 0.0, 1.0);

  let breath = sound.sure * (0.5 + 0.5 * cos(sound.beat * TAU));
  let edge = mix(0.17, 0.25, wide) * (1.0 + 0.05 * sound.bass + 0.02 * breath + 0.15 * punch);
  let r = length(p);
  let n = p / max(r, 0.0001);
  let d = r - edge;
  let around = atan2(p.x, -p.y);
  let turn = abs(around) / PI;       // 0 at the bottom, 1 at the top, the same on both sides
  // High notes are weaker in most songs: they get more.
  let lv = min(pow(band(turn), 0.8) * (0.95 + 0.55 * turn), 1.2);

  // Each kick throws off a wave that bends what is behind it.
  let ks = sound.kick_since;
  let from_wave = (d - 0.02 - ks * 0.95) / (0.018 + 0.05 * ks);
  let wave = exp(-from_wave * from_wave - ks * 3.4);
  let q = p - n * from_wave * wave * (0.05 + 0.10 * ks);

  // Heat. What burns at the edge is carried off, a little further with each picture.
  let dt = min(since_before(), 0.05);
  let away = clamp(d / 0.35, 0.0, 1.0);
  let big = wander2(p * 3.6 - n * t * 0.8 + vec2f(3.1, t * 0.23));
  let small = wander2(p * 12.0 - n * t * 2.4 + vec2f(t * 0.31, 7.7));
  let speed = (0.20 + 0.50 * lv + 0.22 * sound.loud + 0.5 * wave) * params.flames;
  var wind = n * speed + (big * (0.10 + 0.30 * away) + small * (0.08 + 0.20 * away)) * (0.45 + 0.65 * sound.loud);
  wind.x += wide * sign(p.x) * smoothstep(0.1, 0.6, abs(p.x)) * (0.35 + 0.9 * sound.loud);
  wind.y *= 1.0 - 0.45 * wide;
  let back = wind * dt / size;
  let old = before(uv - vec2f(back.x, -back.y)).a;
  let cooled = max(old * fade((1.0 + 0.8 * wide) * params.flames) - 0.06 * dt, 0.0);
  let lick = wander2(n * 4.5 + vec2f(t * 0.7, -t * 0.5)).x * 0.5 + wander2(n * 13.0 + vec2f(-t * 1.1, t * 0.9)).y * 0.45
    + wander2(n * 34.0 + vec2f(t * 1.7, t * 1.3)).x * 0.35;
  let fuel = lv * clamp(0.60 + lick, 0.0, 1.5) * (0.85 + 0.75 * punch);
  let burns = exp(-d * d / 0.0011) * (1.0 - exp(-dt * 34.0));
  let hot = select(cooled + max(fuel - cooled, 0.0) * burns, 0.0, d < -0.05);

  // Fibres in it, drawn out along the wind.
  let along = vec2f(around * 13.0 + small.x * 0.5 * away + big.x * 1.2 * away, d * 5.5 - t * 1.5);
  let fibre = wander2(along).x * 0.55 + wander2(along * vec2f(2.7, 1.9) + 17.0).y * 0.45;
  let seen = hot * (0.72 + 0.62 * fibre);

  // Its colour goes round the disc, and wanders with the song.
  let tone = colours(turn, params.wander * (t / 75.0 + 0.45 * (sound.melody - sound.drums)) + 3.0);
  let far = colours(0.9 - turn * 0.8, params.wander * (t / 75.0) + 3.4);
  let x = max(seen, 0.0);
  let close = exp(-max(d, 0.0) * 9.0);
  var col = tone * (0.07 * x + (2.5 + 2.6 * close) * x * x) + mix(tone, vec3f(1.0, 0.93, 0.84), 0.6) * x * x * x * (0.9 + 5.0 * close);

  // Behind it: dust and stars.
  let bend = wander2(q * 1.3 + vec2f(t * 0.021, -t * 0.013));
  let dust = wander2(q * 2.1 + bend * 1.3 - vec2f(t * 0.017, 0.0)) + 0.45 * wander2(q * 5.3 - bend * 1.9 + vec2f(0.0, t * 0.02));
  let cloud = smoothstep(-0.45, 1.0, dust.x + 0.45 * dust.y);
  var sky = (far * 0.016 + vec3f(0.002, 0.004, 0.016)) * cloud * cloud * (0.35 + 0.9 * sound.mid) + vec3f(0.0010, 0.0009, 0.0020);
  let grid = q * 23.0;
  let cell = floor(grid);
  let pick = mixed(vec2i(cell)) * 0.5 + 0.5;
  let more = mixed(vec2i(cell) + vec2i(911, 77)) * 0.5 + 0.5;
  let gone = (grid - cell - 0.15 - 0.7 * more) / 23.0;
  let point = max(0.0011, 0.75 / min(frame.resolution.x, frame.resolution.y));
  sky += mix(vec3f(1.0, 0.72, 0.5), vec3f(0.55, 0.75, 1.0), more.x) * step(0.80, pick.x) * pick.y * pick.y
    * exp(-dot(gone, gone) / (point * point)) * (0.75 + 0.25 * sin(t * (1.0 + 3.0 * more.y) + 40.0 * more.x));
  col += sky * exp(-x * 5.0);

  // Sparks: each leaves the disc at its own speed, as bright as the hats were when it left.
  let lane = (around / TAU + 0.5) * 64.0;
  let own = mixed(vec2i(i32(floor(lane)), 5)) * 0.5 + 0.5;
  let pace = 0.28 + 0.55 * own.x;
  let row = (t - d / pace) * 5.0 + own.y * 9.0;
  let which = mixed(vec2i(i32(floor(lane)), i32(floor(row)) + 60)) * 0.5 + 0.5;
  let age = d / pace;
  if (d > 0.0 && age < 1.7 && which.x > 0.80) {
    let off = vec2f((fract(lane) - 0.3 - 0.4 * which.y) * TAU * r / 64.0, (fract(row) - 0.5) * pace / 5.0);
    let was = band_past(0.90, age);
    let spark = exp(-(off.x * off.x + off.y * off.y * 0.035) / (0.0000020 + 0.0000022 * which.y));
    col += mix(tone, vec3f(1.0, 0.62, 0.25), 0.5) * spark * was * was * 13.0 * (1.0 - age / 1.7);
  }

  // The wave itself, thin.
  col += (tone * 0.30 + vec3f(0.06, 0.05, 0.05)) * wave * wave + tone * x * wave * 1.3;

  // The rim, and light around it.
  let near = max(d, 0.0);
  col += tone * (0.010 + 0.030 * sound.loud + 0.11 * punch) / (0.06 + near * near * 14.0) * 0.35;
  let rim = exp(-abs(d) / (0.0022 + 0.0016 * sound.kick));
  col += mix(vec3f(1.0, 0.80, 0.62), tone, 0.45) * rim * (0.5 + 1.8 * lv + 2.4 * punch);

  // The disc is a dark ball. Loud passages tear it open.
  if (d < 0.004) {
    let s = p / edge;
    let ball = s / (0.55 + sqrt(max(1.0 - dot(s, s), 0.0)));
    let crust = vec2f(gnoise(ball * 1.7 + vec2f(t * 0.05, t * 0.03)), gnoise(ball * 1.7 + vec2f(9.2, -t * 0.04)));
    let vein = abs(gnoise(ball * 2.6 + crust * 1.5 - vec2f(t * 0.03, 0.0)));
    let hair = abs(gnoise(ball * 6.5 + crust * 2.2 + vec2f(0.0, t * 0.05)));
    let open = clamp(smoothstep(0.45, 1.0, sound.loud) * (0.35 + 0.65 * sound.bass) + 0.3 * sound.kick * sound.loud, 0.0, 1.0);
    let melt = exp(-vein / (0.012 + 0.10 * open)) * (0.55 + 0.45 * exp(-hair * 7.0)) * smoothstep(-0.35, 0.35, crust.y + 0.5 * open - 0.1);
    let lava = mix(colours(0.03, params.wander * t / 75.0 + 3.0), vec3f(1.0, 0.75, 0.45), melt * melt * 0.8);
    let inner = vec3f(0.0030, 0.0025, 0.0036) * (1.0 + 1.4 * crust.x) * (0.3 + dot(s, s)) + lava * melt * melt * open * 1.5;
    col = mix(max(inner, vec3f(0.0)) + tone * rim * 0.6, col, smoothstep(-0.0025, 0.0015, d));
  }

  col *= 1.0 - 0.35 * smoothstep(0.45, 1.1, r / max(1.0, size.x * 0.6));
  return vec4f(col, hot);
}
