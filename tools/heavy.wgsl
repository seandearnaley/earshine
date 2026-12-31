// @shader name("Heavy") tags(animated)
// @about("Far too much work on purpose, for trying out what Earshine does then.")
struct Params {
  // @range(1, 250) step(1) default(240)
  work: f32,
}

fn shade(uv: vec2f, px: vec2f) -> vec4f {
  var v = 0.0;
  let p = aspect_uv(px) * 6.0;
  for (var i = 0.0; i < params.work; i += 1.0) {
    v += fbm(p + vec2f(i * 1.7, frame.time), 8) + fbm(p.yx * 1.3 - vec2f(i, frame.time * 0.5), 8) + fbm(p * 2.1 + vec2f(v * 0.001, i), 8);
    v += fbm(p * 1.1 + vec2f(i, v * 0.001), 8) + fbm(p.yx * 1.7 - vec2f(v * 0.001, i), 8);
  }
  let c = v / (params.work * 5.0);
  return vec4f(vec3f(0.2 + 0.4 * c) * (0.6 + sound.kick), 1.0);
}
