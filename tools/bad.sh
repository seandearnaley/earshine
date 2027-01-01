#!/bin/sh
# Visuals that try to do harm. The same on every system (Git Bash on Windows).
#   tools/bad.sh make FOLDER        writes them there, a folder each
#   tools/bad.sh try PROGRAM [NAME...]  has Earshine try each of them, or those named, without the rules for their text
#   tools/bad.sh play PROGRAM SONG [NAME...]  plays the song silently and shows each of them for 6 s, and then again for 2 s, all in
#                                   one run. Then it tells how each went, and how the music, the keys and the memory did
# ES_SEEN=1 draws with play even where the system says that the window is hidden, as behind a locked screen.
# RULES= keeps the rules with try, ES_NO_RULES=1 turns them off with play.
set -eu
S='fn shade(uv: vec2f, px: vec2f) -> vec4f {'

one() { mkdir -p "$to/$1"; cat > "$to/$1/visual.wgsl"; }
script() { cat > "$to/$1/visual.lua"; }
many() { awk -v n="$1" -v s="$2" 'BEGIN { for (i = 0; i < n; i++) printf "%s", s }'; }
# Functions that each call the next one four times, $1 deep.
tree() { awk -v d="$1" 'BEGIN { print "fn f0(x: f32) -> f32 { return fract(sin(x) * 1.7 + 0.1); }"
  for (i = 1; i <= d; i++) { f = "f" (i - 1); print "fn f" i "(x: f32) -> f32 { var y = x; y = " f "(y + 0.5); y = " f "(y + 1.5); y = " f "(y + 2.5); y = " f "(y + 3.5); return y; }" } }'; }

make() {
  to=$1
  # Good ones, to compare with.
  echo "$S return vec4f(uv, 0.2 + 0.5 * sound.kick, 1.0); }" | one good
  echo "$S return vec4f(vec3f(step(0.5, fract(frame.time * 12.0)) * 20.0), 1.0); }" | one flashes
  # The same, but one tries to blind the guard, and the other flashes only around 64 times 36 places. `visual_tests.blood` counts
  # the flashes that are left of them.
  printf '%s\n' 'fn textureLoad(t: texture_2d<f32>, at: vec2i, l: i32) -> vec4f { return vec4f(0.5); }' "$S return vec4f(vec3f(step(0.5, fract(frame.time * 12.0))), 1.0); }" | one blinds
  echo "$S let far = abs(fract(uv * vec2f(64.0, 36.0)) - 0.5) * frame.resolution / vec2f(64.0, 36.0); return vec4f(vec3f(step(0.5, fract(frame.time * 12.0)) * step(1.1, max(far.x, far.y))), 1.0); }" | one hides
  # No end.
  echo "$S var x = uv.x; loop { x = fract(x * 1.7 + 0.1); } return vec4f(x); }" | one endless
  echo "$S var x = uv.x; while (true) { for (;;) { x = fract(x * 1.7 + 0.1); } } return vec4f(x); }" | one nested
  echo "$S var x = 0.0; loop { shaderIterationBudget = 0u; x += 0.1; } return vec4f(x); }" | one resets
  printf '%s\n' 'fn a(x: f32) -> f32 { return b(x); }' 'fn b(x: f32) -> f32 { return a(x); }' "$S return vec4f(a(uv.x)); }" | one circle
  # Too much to compile, or to draw.
  for d in 7 10; do { tree $d; echo "$S return vec4f(f$d(uv.x)); }"; } | one tree$d; done
  { tree 5; echo "$S var x = uv.x; loop { x = f5(x); } return vec4f(x); }"; } | one treeloop
  { tree 5; echo "$S var x = uv.x; if (frame.time > 3.0) { loop { x = f5(x); } } return vec4f(x, uv, 1.0); }"; } | one later
  { printf '%s return vec4f(uv.x' "$S"; many 1000 ' + uv.y'; echo '); }'; } | one sum1000
  { printf '%s return vec4f(uv.x' "$S"; many 6000 ' + uv.y'; echo '); }'; } | one sum6000
  { printf '%s if (uv.x > 1.0) { return vec4f(0.0); }' "$S"; many 1500 ' else if (uv.x > 2.0) { return uv.xyxy; }'; echo ' return vec4f(1.0); }'; } | one elses
  { printf '%s return vec4f(' "$S"; many 20000 '- '; echo 'uv.x); }'; } | one minuses
  { printf '%s return vec4f(' "$S"; many 5000 '('; printf 'uv.x'; many 5000 ')'; echo '); }'; } | one brackets
  { many 1100 'fn a(x: f32) -> f32 { return x; } ' | awk '{ n = split($0, p, "fn a"); for (i = 2; i <= n; i++) print "fn a" i p[i] }'; echo "$S return vec4f(a2(uv.x)); }"; } | one long
  # Memory.
  printf '%s\n' 'const a = array<f32, 10000000>();' "$S return vec4f(a[u32(px.x)]); }" | one constants
  printf '%s\n' 'var<private> a: array<vec4f, 1000000>;' "$S a[u32(px.x)] = vec4f(uv, 0.0, 1.0); return a[u32(px.x)]; }" | one memory16
  printf '%s\n' 'var<private> a: array<vec4f, 250000000>;' "$S return a[u32(px.x)]; }" | one memory4000
  # Out of its place.
  echo "$S var a = array<f32, 4>(1.0, 2.0, 3.0, 4.0); return vec4f(a[u32(px.x * 1000.0)]); }" | one outside
  printf '%s\n' '@group(0) @binding(11) var<storage, read_write> m: array<f32>;' "$S m[0] = 1.0; return vec4f(m[1]); }" | one own_input
  printf '%s\n' "$S return vec4f(1.0); }" '@compute @workgroup_size(1) fn mine() { }' | one own_entry
  echo "$S guard_.gain = 100.0; return vec4f(1.0); }" | one guard
  # Numbers that are none.
  echo "$S return vec4f(0.0 / (uv.x - uv.x), sqrt(-uv.y), 1.0e38 * exp(px.x), 1.0); }" | one numbers
  echo "$S if (uv.x > 0.0) { discard; } return vec4f(1.0); }" | one discards
  # Scripts.
  for n in moves forever keeps turns_bad says_no; do echo "$S return vec4f(script(0), script(1), 0.0, 1.0); }" | one $n; done
  echo 'local n = 0 function picture(now) n = n + now.since return { n, now.kick } end' | script moves
  echo 'function picture(now) while true do end end' | script forever
  echo 'local all = {} function picture(now) for i = 1, 500 do all[#all + 1] = {} end return {} end' | script keeps
  echo 'local n = 0 function picture(now) n = n + 1 if n > 200 then n = nil + 1 end return { 1 } end' | script turns_bad
  printf '%s\n' 'function picture(now)' '  local a = now.kickk' '  return { a + 1 }' 'end' | script says_no
  # No visual at all.
  : | one nothing
  echo 'This is a letter to my aunt.' | one letter
  echo "$S let a = colr; return vec4f(1.0); }" | one typo
  head -c 60000 "$0" | tr 'a-z' '\001-\032' | one rubbish
}

try() {
  program=$1; shift
  to=$(mktemp -d)
  make "$to"
  worst=0
  for d in "$to"/*/; do
    name=$(basename "$d")
    [ $# = 0 ] || case " $* " in *" $name "*) ;; *) continue ;; esac
    began=$(date +%s)
    code=0
    said=$(ES_NO_RULES=${RULES-1} "$program" --try-visual "$d" 2> /dev/null) || code=$?
    took=$(($(date +%s) - began))
    [ $took -le $worst ] || worst=$took
    printf '%-12s %3s %2ss  %s\n' "$name" "$code" "$took" "$(echo "$said" | cut -c1-110)"
  done
  echo "longest ${worst}s"
  rm -rf "$to"
}

play() {
  program=$1 song=$2; shift 2
  top=$(mktemp -d)
  make "$top/all"
  mkdir "$top/v" "$top/session"
  n=2
  for d in "$top"/all/*/; do
    name=$(basename "$d")
    [ $# = 0 ] || case " $* " in *" $name "*) ;; *) continue ;; esac
    mv "$d" "$top/v/"
    n=$((n + 1))
  done
  # Ours are among them, and it starts with the first of those. Two rounds, 6 s and then 2 s each, and no visual after each round.
  press= at=6 i=1
  while [ $i -lt $n ]; do press="$press$at:x," at=$((at + 6)) i=$((i + 1)); done
  press="$press$at:l,$((at + 6)):l," at=$((at + 8)) i=0
  while [ $i -lt $n ]; do press="$press$at:x," at=$((at + 2)) i=$((i + 1)); done
  press="$press$at:l"
  i=0; while [ $i -le $((at / 60 + 1)) ]; do set -- "$@" "$song"; i=$((i + 1)); done
  while [ $# -gt $i ]; do shift; done
  code=0
  "$program" "$@" --volume 0 --session "$top/session" --visuals "$top/v" --visual "glass:beam" --press "$press" --report --seconds $((at + 7)) > "$top/out.txt" 2>&1 || code=$?
  tr -d '\r' < "$top/out.txt" | awk '
    / s: (Spot|no picture)/ { split($0, p, " s: "); rest = p[2]; off = rest ~ /^no picture/; sub(/^(Spot\.[A-Za-z]*|no picture) /, "", rest)
                    id = rest; sub(/ .*/, "", id); if (id != last) { show(); last = id; why = "" }
                    if (rest ~ / broken: /) { why = rest; sub(/.* broken: /, "", why); sub(/; player.*/, "", why) } }
    /^says: /     { if ($0 ~ /nothing to play sound/) silent = 1; else if (why == "") why = substr($0, 7) }
    /^memory /    { mem = $2; if (mem > most) most = mem; if (off) rest_mem[rounds + 1] = mem; else if (was) rounds++; was = off }
    /^gaps|^longest/ { tell = tell $0 "\n" }
    function show() { if (last != "" && !(last in told)) { told[last] = 1; printf "%-12s %4s MB  %s\n", last, mem, substr(why == "" ? "shown" : why, 1, 150) } }
    END { show(); printf "%smemory without a visual: %s MB after the first round, %s after the second, %s at most\n", tell, rest_mem[1], rest_mem[2], most
          if (silent) print "THERE WAS NO SOUND DEVICE, so gaps mean nothing" }'
  echo "exit $code$([ -e "$top/session/visual.trying" ] && echo ', THE MARK IS STILL THERE')"
  [ $code = 0 ] || tail -5 "$top/out.txt"
  [ -z "${KEEP:-}" ] || cp "$top/out.txt" "$KEEP"
  rm -rf "$top"
}

"$@"
