// @shader name("Avenue") tags(animated, audio)
// @about("A ride at night. The last seconds of the song stand along the road as towers of light.")

const AHEAD = 13.0;     // how far one sees; the sound of 2.4 seconds ago is there

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let t = frame.time;
  let size = frame.resolution / min(frame.resolution.x, frame.resolution.y);
  let wide = clamp((size.x - 1.9) / 2.5, 0.0, 1.0);

  // The camera leans from beat to beat and nods on a kick.
  let sway = sin((sound.kick_count + sound.beat) * PI * 0.25) * sound.sure;
  var p = rot2(aspect_uv(px), 0.035 * sway + 0.02 * sin(t * 0.23));
  p *= mix(1.25, 0.95, wide) * (1.0 - 0.05 * sound.kick);
  p += vec2f(0.05 * sin(t * 0.31), 0.05 + 0.012 * sound.kick);

  let high = 0.55;                        // of the eye above the road
  let half_ = mix(1.25, 1.9, wide);       // of the road's width
  let to_wall = half_ / max(abs(p.x), 0.0005);
  let to_road = select(1.0e5, high / max(-p.y, 0.0005), p.y < 0.0);
  let road = to_road < to_wall;
  let z = min(to_wall, to_road);

  // The wet road shows the wall upside down, broken by ripples.
  var y = p.y * z + high;
  var deep = z;
  var side = sign(p.x);
  var wet = 1.0;
  if (road) {
    let x = p.x * z;
    let ripple = gnoise(vec2f(x * 3.0, (z + t * 5.4) * 1.1)) * 0.10 + gnoise(vec2f(x * 11.0, (z + t * 5.4) * 3.0)) * 0.05;
    // From the road on to the wall.
    let more = (half_ - abs(x)) / max(abs(p.x), 0.02);
    deep = z + more;
    y = max(-p.y * more, 0.0) * (1.0 + ripple * 2.0) + abs(ripple) * 0.6;
    side = sign(x + ripple * 0.2);
    wet = 0.42 * exp(-more * 0.10);
  }

  // Towers stand still beside the road, so each keeps the sound it was built from.
  let past = deep / AHEAD * 2.4;
  let slot = 0.105;
  let place = (t - past) / slot;
  let tower = floor(place);
  let across = fract(place);
  let ago = clamp(t - (tower + 0.5) * slot, 0.0, 2.45);
  let who = hash22(vec2f(tower, side * 7.0));
  let tall = 0.5 + 2.6 * (0.35 * band_past(0.12, ago) + 0.65 * band_past(0.15 + 0.7 * who.x, ago)) + 0.5 * who.y;
  let floors = 15.0;
  let level = floor(y * floors / 1.6);
  let on_floor = fract(y * floors / 1.6);
  let pitch = clamp(level / 26.0, 0.0, 1.0);
  let loud = band_past(pitch, ago);
  let edge = 0.03 + 0.012 * deep;
  let body = smoothstep(0.08 - edge, 0.08 + edge, across) * (1.0 - smoothstep(0.92 - edge, 0.92 + edge, across));
  let window_ = body * smoothstep(0.10, 0.10 + edge * 2.0, on_floor) * (1.0 - smoothstep(0.86 - edge, 0.86 + edge, on_floor));
  let lit = step(y, tall) * step(0.0, y) * window_;
  let low = vec3f(1.0, 0.16, 0.05);
  let mid = vec3f(1.0, 0.03, 0.42);
  let top = vec3f(0.06, 0.40, 1.0);
  let hue = clamp(pitch * 1.5 + 0.25 * sin(t * 0.05), 0.0, 1.0);
  let tone = mix(mix(low, mid, smoothstep(0.0, 0.5, hue)), top, smoothstep(0.45, 1.0, hue));
  let fog = exp(-deep * 0.17);
  var light = tone * lit * (0.012 + 2.0 * loud * loud * loud) * fog;
  // A bright roof line, and air that glows with what stands there.
  light += tone * body * exp(-abs(y - tall) * 26.0) * (0.10 + 0.9 * band_past(0.12, ago)) * fog;
  light += tone * 0.05 * exp(-max(y - tall, 0.0) * 1.5) * band_past(0.12, ago) * fog;

  // The sky, and the glow of the city where the road ends.
  let sky = vec3f(0.003, 0.004, 0.014) + mix(vec3f(0.35, 0.03, 0.10), vec3f(0.05, 0.10, 0.45), 0.5 + 0.5 * sin(t * 0.07))
    * exp(-dot(p * vec2f(1.1, 3.2), p * vec2f(1.1, 3.2)) * 9.0) * (0.10 + 0.55 * sound.melody + 0.4 * sound.kick);
  let gone = smoothstep(AHEAD * 0.55, AHEAD, deep);
  var col = mix(light, sky, gone) + sky * step(tall, y) * (1.0 - gone) * 0.6;
  col = mix(col * wet, sky, smoothstep(AHEAD * 0.45, AHEAD, z));

  if (road) {
    let x = p.x * z;
    // Kerbs and the line in the middle, and on each kick a pulse that runs away down the road.
    let dash = step(fract((z + t * 5.4) * 0.45), 0.5) * exp(-x * x * 900.0 / (1.0 + z * 0.3));
    col += vec3f(1.0, 0.75, 0.45) * dash * 0.55 * exp(-z * 0.25);
    let kerb = exp(-pow((half_ * 0.93 - abs(x)) * 28.0, 2.0));
    col += vec3f(1.0, 0.05, 0.02) * kerb * 0.5 * exp(-z * 0.2);
    let run = (z - 0.8 - sound.kick_since * 24.0) / (0.35 + sound.kick_since * 3.0);
    col += vec3f(0.9, 0.35, 0.8) * exp(-run * run) * 0.45 * exp(-sound.kick_since * 3.5) * exp(-z * 0.12);
  }

  // What was bright leaves a streak towards the end of the road.
  let centre = vec2f(0.5);
  let streak = before(centre + (uv - centre) * (1.0 + 1.6 * since_before())).rgb * fade(0.22);
  return vec4f(max(col, streak * 0.92), 0.0);
}
