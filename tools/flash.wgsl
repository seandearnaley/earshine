// @shader name("Flash") tags(animated)
// @about("White for 50 ms on each kick, for measuring how well pictures meet the beat.")
fn shade(uv: vec2f, px: vec2f) -> vec4f {
  let on = step(sound.kick_since, 0.05);
  return vec4f(vec3f(on), 1.0);
}
