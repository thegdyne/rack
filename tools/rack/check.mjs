// Rack's page against the plugin: the same settings, riff and tempo through both, and how far apart what comes out is.
//   node tools/rack/check.mjs <the Tests program>          run after a build. Nothing is heard, nothing is changed
//   node tools/rack/check.mjs <program> fast <words>       only the runs with those words in their names
//   node tools/rack/check.mjs <program> strict             for one compiled without fast maths: then the two have to be 60 dB apart or better
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { made } from "./parts.mjs";

const tests = resolve(process.argv[2] ?? "Builds/local/Tests"), RATE = 48000, BPM = 117, folder = mkdtempSync(join(tmpdir(), "rack-"));
const read = path => readFileSync(new URL(`../../source/${path}`, import.meta.url), "utf8"), sketch = name => read(`library/rumination-lab/sketch/${name}`);
globalThis.window = {}; globalThis.Lab = {};
const lab = sketch("lab-sketch.js"), page = read("capsules/rack/sketch/rack.html");
(0, eval)(sketch("sound.js"));
const bytes = Uint8Array.from(Buffer.from(window.RUMINATION_SOUND, "base64"));
const thread = lab.match(/function soundThread\(\) \{[\s\S]*?\n  \}\n/)[0];
const code = id => page.match(new RegExp(`<script[^>]* id="${id}">([\\s\\S]*?)</script>`))[1];

// His start patch, as the page writes it.
const fresh = new Function(`${code("parts")}
  const start = ${page.match(/const start = (\[.*?\])/)[1]}, first = {};
  ${page.match(/const fresh = \{[\s\S]*?\} \};/)[0]}
  return fresh;`)();
const PARTS = new Function(`${code("parts")}; return PARTS;`)(), KINDS = ["source", "effect", "effect", "effect", "mover", "mover"];
const base = { volume: 0.8, power: 1, s5_seed: 247, s6_seed: 247, drift_speed: 0.5, in_key: 0, key: 0, scale: 2 };
KINDS.forEach((kind, s) => {
  base[`s${s + 1}_part`] = PARTS[kind].findIndex(p => p.id === fresh.parts[s]); base[`s${s + 1}_sw`] = 0; base[`s${s + 1}_sync`] = 0; base[`s${s + 1}_hit`] = 0;
  for (let k = 1; k < 5; k++) for (const end of ["amt", "by", "at"]) base[`s${s + 1}_d${k}_${end}`] = 0;
});
for (let a = 0; a < 4; a++) { base[`col${a + 1}_source`] = a; base[`col${a + 1}_source_at`] = 0; base[`row${a + 1}_target`] = a; for (let b = 1; b < 5; b++) for (const end of ["", "_amt", "_by", "_at"]) base[`col${a + 1}_row${b}${end}`] = 0; }
Object.assign(base, fresh.set);

// In its first block, 2.7 ms, the page doesn't know yet how late Whalesong is, so what waits for it starts waiting a block late. Put right here, or every comparison starts apart.
const late = "slots[b].part?.late ?? 0", heard = "s.hears.input = coming > 1e-4 ? s.ears.input(input, n) : s.hears.input * 0.98;";
// The plugin listens to what comes in a block late, as it can have to start before all of it is there. So does the page here.
// While a drone that Melody plays is fading out after a swap, the page bends it by its note again in every block, so for 12 ms it shoots off. The plugin doesn't, and nor does it here.
const bent = "slot.v[0] *= Math.pow(2, s.up / 12);";
const sound = code("sound").replace(bent, "if (same) " + bent).replace(late, "(slots[b].part ?? partIn(b, c[IDS[b].part])).late ?? 0").replace(heard, "s.hears.input = s.later ?? 0; s.later = coming > 1e-4 ? s.ears.input(input, n) : s.hears.input * 0.98;");
// And each block it is asked whether Whalesong is singing by itself.
const song = "notch: part(3) }).run(fed);", parts = code("parts").replace(song, "notch: part(3) }).run(fed, globalThis.sang ||= o.sings());");
if (!code("parts").includes(song) || !code("sound").includes(late) || !code("sound").includes(heard) || !code("sound").includes(bent)) throw new Error("rack.html has changed: look at how this check starts it");
let Sketch = null;
globalThis.currentTime = 0;
new Function("sampleRate", "registerProcessor", "AudioWorkletProcessor", `${parts}${sound}\n(${thread.trim()})();`)(RATE, (_, C) => { Sketch = C; },
  class { constructor() { this.port = { postMessage(m) { if (m.error) throw new Error(m.error); } }; } });
// What comes in: a beat of short tones, not the same on both sides.
const coming = new Float32Array(2 * 8 * RATE + 512);
for (let i = 0; i < 8 * RATE; i++) { const t = (i % 17000) / RATE, a = 0.6 * Math.exp(-9 * t) * Math.min(1, t * 600); coming[2 * i] = a * Math.sin(2 * Math.PI * 220 * t); coming[2 * i + 1] = 0.7 * a * Math.sin(2 * Math.PI * 331 * t); }
writeFileSync(join(folder, "coming.f32"), coming);
function pagePlays(changes, seconds) {
  const c = Object.fromEntries(Object.entries(base).map(([id, v]) => [id, Math.fround(v)]));
  c.tempo = BPM; c.drums = { beat: 0, at: 0, bpm: BPM };
  const node = new Sketch({ processorOptions: { values: c, blocks: bytes } }), none = [[new Float32Array(128), new Float32Array(128)]], out = [[new Float32Array(128), new Float32Array(128)]], all = new Float32Array(2 * Math.ceil(RATE * seconds / 128) * 128);
  let next = 0;
  for (let at = 0; at < RATE * seconds; at += 128) {
    currentTime = at / RATE;
    for (; next < changes.length && changes[next][0] <= at; next++) c[changes[next][1]] = Math.fround(changes[next][2]);
    for (let i = 0; i < 128; i++) { none[0][0][i] = coming[2 * (at + i)] ?? 0; none[0][1][i] = coming[2 * (at + i) + 1] ?? 0; }
    node.process(none, out);
    for (let i = 0; i < 128; i++) { all[2 * (at + i)] = out[0][0][i]; all[2 * (at + i) + 1] = out[0][1][i]; }
  }
  return all;
}
function pluginPlays(changes, seconds, { block = 128, frames = 1 } = {}) {
  const from = join(folder, "asks.txt"), to = join(folder, "sound.f32");
  writeFileSync(from, [`rate ${RATE}`, `bpm ${BPM}`, `seconds ${seconds}`, `block ${block}`, `frames ${frames}`, `input ${join(folder, "coming.f32")}`, ...changes.map(x => x.join(" "))].join("\n") + "\n");
  execFileSync(tests, ["[.rack-file]"], { stdio: "ignore", env: { ...process.env, RACK_ASKS: from, RACK_OUT: to } });
  const data = readFileSync(to);
  return new Float32Array(data.buffer, data.byteOffset, data.length / 4);
}
// How loud the difference is against the sound, in dB, over each half second, and the worst of them.
function apart(a, b, seconds) {
  let worst = -200, loudest = 0, first = null; const total = Math.floor(2 * RATE * seconds);
  for (let i = 0; i < total; i++) loudest = Math.max(loudest, Math.abs(a[i]));
  for (let from = 0; from < total; from += RATE) {
    let x = 0, d = 0;
    for (let i = from; i < Math.min(total, from + RATE); i++) { x += a[i] * a[i]; d += (a[i] - b[i]) ** 2; }
    worst = Math.max(worst, 10 * Math.log10((d + 1e-15) / (x + 1e-7))); first ??= worst;
  }
  return { worst, loudest, first };
}

let failed = 0;
const say = (good, text) => { if (!good) failed++; console.log(`${good ? "pass" : "FAIL"}  ${text}`); };
const set = changes => Object.entries(changes).map(([id, v]) => [0, id, v]);
const all = { col1_row1: 0.4, col2_row1: 0.6, col3_row1: 0.6, col4_row1: 0.6 }, into = { col1_row2: 0.7, col1_row3: 0.7, col1_row4: 0.7 };

// What the plugin opens with is what the page opens with.
const told = execFileSync(tests, ["[.rack-defaults]"], { encoding: "utf8", env: { ...process.env, RACK_OUT: join(folder, "defaults.txt") } }) && readFileSync(join(folder, "defaults.txt"), "utf8");
const odd = told.trim().split("\n").map(l => l.split(" ")).filter(([id, v]) => !(id in base) || Math.abs(base[id] - Number(v)) > 1e-6);
for (const id of Object.keys(base)) if (!/^(power|tempo|s[1-4]_sync)$/.test(id) && !told.includes(`${id} `)) odd.push([id]);
say(odd.length === 0, `opens on his start patch${odd.length ? `, but for ${odd.slice(0, 5).map(x => x[0]).join(", ")}` : ""}`);

// The plugin's list of parts is the page's.
for (const [name, text] of Object.entries(made())) say(readFileSync(new URL(`../../source/capsules/rack/${name}`, import.meta.url), "utf8") === text, `${name} is what the page says`);

const cases = {
  "his start patch, as it opens": [],
  "every effect up": set({ ...all, ...into }),
  "in a chain: Wash, Whalesong, Echo": set({ ...all, col1_row2: 0.7, col2_row3: 0.8, col3_row4: 0.8 }),
  "sent back round the matrix": set({ ...all, ...into, col4_row2: 0.5, col3_row3: 0.35, col4_row3: 0.4, col2_row4: 0.45 }),
  "envelope on Whalesong's cutoff, set off by each note": set({ ...all, ...into, s6_sw: 2, s6_d1: 0.1, s6_d2: 0.6, s3_d1_amt: 0.7, s3_d1_by: 2, s1_d3_amt: -0.5, s1_d3_by: 1 }),
  "movement through the matrix": set({ ...all, ...into, col3_source: 5, row3_target: 12, col3_row3: 0.6, col3_row4: 0.8, row2_target: 9, col2_row2: 0.3 }),
  "echo in time": set({ ...all, ...into, s4_sw: 1, s4_d1: 0.6875, s4_d1_amt: 0.2, s4_d1_by: 2 }),
  "wash held, shimmer, wild": [...set({ ...all, ...into, s2_sw: 2, s3_sw: 1 }), [96000, "s2_hit", 1], [144000, "s2_hit", 0]],
  "busy riffs, rests, another scale": set({ ...all, ...into, s5_sw: 1, s5_d1: 0.9, s5_d2: 0.3, s5_d3: 0.15, s5_d4: 0.6, s5_seed: 90210 }),
};
["Waves", "Filter", "Folder", "FM", "Pluck", "Table", "Organ", "Chords"].forEach((name, n) => { cases[`voice: ${name}`] = set({ ...all, ...into, s1_sw: n }); });
const part = (box, id) => PARTS[KINDS[box - 1]].findIndex(p => p.id === id), labels = (kind, id) => PARTS[kind].find(p => p.id === id).switch?.labels ?? [""];
const puts = (box, id, dials, sw = 0) => ({ [`s${box}_part`]: part(box, id), [`s${box}_sw`]: sw, ...Object.fromEntries(dials.map((v, k) => [`s${box}_d${k + 1}`, v])) });
labels("source", "complex").forEach((name, n) => {
  cases[`complex, ${name}, played by Melody`] = set({ ...all, ...into, ...puts(1, "complex", [0.4, 0.45, 0.5, 0.3], n) });
  cases[`complex, ${name}, a drone, moved`] = set({ col1_row1: 0.5, ...puts(1, "complex", [0.3, 0.6, 0.4, 0.5], n), ...puts(5, "lfo", [0.7, 0.5, 0.5, 1]), s1_d1_amt: 0.5, s1_d1_by: 1, s1_d3_amt: 0.6, s1_d3_by: 2 });
});
cases["tones, played by Melody"] = set({ ...all, ...into, ...puts(1, "tones", [0.4, 0.3, 0.6, 0.4]) });
cases["tones, a drone, moved"] = set({ col1_row1: 0.5, ...puts(1, "tones", [0.3, 0.5, 0.4, 0.2]), ...puts(5, "drift", [0.8, 0.5, 0.4, 1]), s1_d4_amt: 0.8, s1_d4_by: 1, s1_d2_amt: 0.5, s1_d2_by: 2 });
cases["what comes in, through every effect"] = set({ ...all, ...into, ...puts(1, "input", [0.7, 0.3, 0.55, 0.6]) });
for (const [id, dials] of [["wash", [0.4, 0.7, 0.6, 0.4]], ["spring", [0.5, 0.6, 0.7, 0.4]], ["whalesong", [0.6, 0.5, 0.4, 0.5]], ["grains", [0.5, 0.7, 0.3, 0.85]], ["echo", [0.5, 0.6, 0.3, 0.5]], ["heat", [0.6, 0.4, 0.3, 0.7]], ["empty", [0, 0, 0, 0]]])
  labels("effect", id).forEach((name, n) => { const box = 2 + n % 3; cases[`${id}${name && `, ${name}`}, in box ${box}`] = [...set({ ...all, ...into, ...puts(box, id, dials, n) }), [96000, `s${box}_hit`, 1], [120064, `s${box}_hit`, 0]]; });
for (const [id, dials] of [["lfo", [0.7, 0.3, 0.6, 0.8]], ["envelope", [0.3, 0.5, 0.7, 0.9]], ["drift", [0.9, 0.6, 0.5, 0.9]], ["follower", [0.3, 0.5, 0.55, 0.9]], ["melody", [0.6, 0.2, 0, 0.4]]])
  labels("mover", id).forEach((name, n) => { cases[`${id}${name && `, ${name}`}, moving a filter, an echo and a send`] = [...set({ ...all, ...into, ...puts(6, id, dials, n), s3_d1_amt: 0.6, s3_d1_by: 2, s4_d2_amt: -0.8, s4_d2_by: 2, col4_source: 5, row4_target: 0, col4_row4: 0.7 }), [96000, "s6_hit", 1], [120064, "s6_hit", 0]]; });
cases["LFO in time, on both sides"] = set({ ...all, ...into, ...puts(5, "lfo", [0.4, 0.5, 0.5, 1], 1), ...puts(6, "melody", [0.5, 0, 0, 0.1]), s5_sync: 1, s3_d1_amt: 0.7, s3_d1_by: 1 });
cases["LFO in time at its fastest, 1/128"] = set({ ...all, ...into, ...puts(5, "lfo", [0.96, 0.5, 0.5, 1], 0), ...puts(6, "melody", [0.5, 0, 0, 0.1]), s5_sync: 1, s3_d1_amt: 0.5, s3_d1_by: 1 });
// The matrix's own small knobs: sends opened from shut and shut from open, beside others that wait for Whalesong; as fast as an LFO goes; and one that moves a dial.
cases["sends opened and shut by the envelope"] = set({ ...all, ...into, col1_row2: 0, col1_row2_amt: 0.9, col1_row2_by: 2, col3_row1_amt: -1, col3_row1_by: 2, col1_row4_amt: 0.5, col1_row4_by: 1 });
cases["sends moved by a fast LFO, free"] = set({ ...all, ...into, ...puts(5, "melody", [0.5, 0, 0, 0.1]), ...puts(6, "lfo", [0.97, 0.5, 0.5, 1]), col1_row1_amt: 0.6, col1_row1_by: 2, col2_row1_amt: -0.7, col2_row1_by: 2 });
cases["a small knob on a send of movement"] = set({ ...all, ...into, col3_source: 5, row3_target: 12, col3_row3: 0.2, col3_row3_amt: 0.7, col3_row3_by: 1, col3_row4: 0.6, col3_row4_amt: -0.5, col3_row4_by: 2 });
// Everything one mover moves, each at its own place in the round; and the Drift that is always there, on dials, sends, a column and a way in.
for (const [id, dials] of [["lfo", [0.8, 0.35, 0.5, 0.9]], ["drift", [0.9, 0.4, 0.5, 0.9]], ["envelope", [0.3, 0.5, 0.7, 0.9]]])
  labels("mover", id).forEach((name, n) => { cases[`${id}${name && `, ${name}`}, at many places in its round`] = set({ ...all, ...into, ...puts(6, id, dials, n), s3_d1_amt: 0.5, s3_d1_by: 2, s3_d1_at: 1, s4_d2_amt: 0.6, s4_d2_by: 2, s4_d2_at: 6, s2_d3_amt: 0.5, s2_d3_by: 2, s2_d3_at: 13, col2_row1_amt: 0.5, col2_row1_by: 2, col2_row1_at: 2, col3_row1_amt: -0.5, col3_row1_by: 2, col3_row1_at: 11, col4_source: 5, col4_source_at: 3, row4_target: 9, col4_row4: 0.4 }); });
cases["LFO in time, spread"] = set({ ...all, ...into, ...puts(6, "lfo", [0.4, 0.5, 0.5, 1], 1), s6_sync: 1, s3_d1_amt: 0.5, s3_d1_by: 2, col1_row3_amt: -0.6, col1_row3_by: 2, col1_row3_at: 1, col1_row4_amt: -0.6, col1_row4_by: 2, col1_row4_at: 2 });
cases["the drift that is always there"] = set({ ...all, ...into, drift_speed: 0.9, s3_d1_amt: 0.5, s3_d1_by: 3, s2_d3_amt: 0.6, s2_d3_by: 3, s2_d3_at: 2, col2_row1_amt: 0.5, col2_row1_by: 3, col2_row1_at: 1, col3_source: 6, col3_source_at: 4, col3_row3: 0.6, row4_target: 9, col3_row4: 0.4 });
cases["two of the same in a row"] = set({ ...all, col1_row2: 0.7, col2_row3: 0.8, col3_row4: 0.8, ...puts(2, "echo", [0.5, 0.7, 0, 0.4]), ...puts(3, "echo", [0.3, 0.7, 0, 0.4]) });
// In key: every source, each scale, movement on Pitch, and the key turned as it plays, the whole way round.
["Mixolydian", "Dorian", "Minor", "Phrygian"].forEach((name, n) => { cases[`in key, ${name}, riffs on Voice`] = set({ ...all, ...into, s5_sw: 1, s5_d4: 0.9, in_key: 1, key: 3 * n + 1, scale: n }); });
cases["in key, Pitch bent by the envelope"] = set({ ...all, ...into, in_key: 1, key: 4, s1_d1: 0.7, s1_d1_amt: 0.3, s1_d1_by: 2 });
cases["in key, Tones played by Melody"] = set({ ...all, ...into, ...puts(1, "tones", [0.4, 0.3, 0.6, 0.4]), in_key: 1, key: 9, scale: 1 });
cases["in key, a Complex drone"] = set({ col1_row1: 0.5, ...puts(1, "complex", [0.3, 0.6, 0.4, 0.5], 1), ...puts(5, "lfo", [0.5, 0.5, 0.5, 1]), in_key: 1, key: 7 });
cases["the key turned as it plays, and Pitch, and back to Free"] = [...set({ ...all, ...into }), [24064, "in_key", 1], ...Array.from({ length: 24 }, (_, i) => [36096 + 12032 * i, i % 4 === 3 ? "s1_d1" : i % 7 === 6 ? "scale" : "key", i % 4 === 3 ? i / 24 : i % 7 === 6 ? i % 4 : (5 * i) % 12]), [336000, "in_key", 0]];
// Swapped while it plays, back again too, with sound going round.
const swaps = [["s2_part", "spring"], ["s1_part", "complex"], ["s3_part", "heat"], ["s4_part", "grains"], ["s2_part", "echo"], ["s1_part", "tones"], ["s6_part", "lfo"], ["s3_part", "empty"], ["s2_part", "wash"], ["s1_part", "voice"], ["s4_part", "whalesong"], ["s5_part", "drift"], ["s5_part", "melody"], ["s3_part", "spring"], ["s1_part", "input"], ["s2_part", "spring"], ["s2_part", "wash"]];
cases["every box swapped as it plays"] = [...set({ ...all, ...into }), ...swaps.map(([id, to], i) => [Math.round((i + 1) * 20000 / 128) * 128, id, part(Number(id[1]), to)])];
let seed = 20261231; const roll = () => (seed = (seed * 48271) % 2147483647) / 2147483647;
let second = 247; const other = () => (second = (second * 48271) % 2147483647) / 2147483647;   // dice of its own, so what is thrown for the rest stays the same
for (let n = 1; n <= 6; n++) {   // everything turned at random, every half second, but nothing fed back hard enough to run away
  const list = set({ ...all, ...into });
  for (let t = 24064; t < 8 * RATE; t += 24064) for (let i = 0; i < 6; i++) {
    const q = 1 + Math.floor(6 * roll()), k = 1 + Math.floor(4 * roll()), what = roll(), at = Math.round(1000 * roll()) / 1000;
    if (what < 0.6) list.push([t, `s${q}_d${k}`, q === 2 && k === 4 ? 0.45 * at : q === 3 && k === 2 ? 0.85 * at : q === 4 && k === 4 ? 0.8 * at : at]);
    else if (what < 0.75) list.push([t, `s${q}_d${k}_amt`, 2 * at - 1], [t, `s${q}_d${k}_by`, 1 + Math.floor(2 * roll())]);
    else if (what < 0.9) { const row = 1 + Math.floor((k - 1) * roll()); list.push([t, `col${k}_row${row}`, 0.7 * at]); }   // back round, but never straight into itself
    else list.push([t, `s${q}_sw`, Math.floor(8 * roll()) % [8, 3, 2, 2, 2, 3][q - 1]]);
  }
  cases[`everything turned at random, ${n}`] = list;
  if (n <= 3) cases[`the same, with sends moved, ${n}`] = [...list, ...[1, 2, 3, 4].flatMap(col => Array.from({ length: col }, (_, r) => r + 1).filter(row => row < col || row === 1).flatMap(row => { const t = 24064 * (1 + Math.floor(8 * other())); return [[t, `col${col}_row${row}_amt`, Math.round(1000 * (other() - 0.5)) / 1000], [t, `col${col}_row${row}_by`, 1 + Math.floor(2 * other())]]; }))].sort((a, b) => a[0] - b[0]);
}
for (let n = 1; n <= 8; n++) {   // the same with any parts, swapped at random. The effects' last dials are what goes round again, so they stay low
  const list = set({ ...all, ...into });
  for (let t = 24064; t < 8 * RATE; t += 24064) for (let i = 0; i < 6; i++) {
    const q = 1 + Math.floor(6 * roll()), k = 1 + Math.floor(4 * roll()), what = roll(), at = Math.round(1000 * roll()) / 1000;
    if (what < 0.5) list.push([t, `s${q}_d${k}`, q > 1 && q < 5 && k === 4 ? 0.45 * at : q > 1 && q < 5 && k === 2 ? 0.8 * at : at]);
    else if (what < 0.6) list.push([t, `s${q}_d${k}_amt`, 2 * at - 1], [t, `s${q}_d${k}_by`, 1 + Math.floor(2 * roll())]);
    else if (what < 0.7) list.push([t, `col${k}_row1`, 0.7 * at]);
    else if (what < 0.8) list.push([t, `s${q}_sw`, Math.floor(8 * roll())]);
    else if (what < 0.85) list.push([t, `s${q}_hit`, 1], [t + 12800, `s${q}_hit`, 0]);
    else list.push([t, `s${q}_part`, Math.floor(PARTS[KINDS[q - 1]].length * roll())]);
  }
  cases[`any parts, swapped at random, ${n}`] = list.sort((a, b) => a[0] - b[0]);
}
// Compiled strictly, all of these are 70 to 145 dB down. The plugin is built with fast maths, which rounds the last digits another way, and a voice that feeds
// itself drifts a little for it: 30 dB is the limit SynthVoice's own test has for that, and it has to be as loud throughout. A Whalesong that sings by
// itself starts from those last digits, so it is held to its loudness: the plugin compiled two ways differs from itself as much. The page's own Whalesong says
// whether it sang, and then the same run is played again with it on Calm, where it doesn't, and has to be as near as any other.
const LIMIT = process.argv[3] === "strict" ? -60 : -30, loops = new Set(["sent back round the matrix", "Whalesong howling into itself"]);   // these two sing by going round the matrix
cases["Whalesong howling into itself"] = set({ ...all, ...into, col3_row3: 0.75 });
const loud = (x, h) => { let sum = 0; for (let i = h * RATE; i < (h + 1) * RATE; i++) sum += x[i] * x[i]; return 10 * Math.log10(sum / RATE + 1e-7); };
// Two parts carry the last digits on for good: Drift is chaos, and Complex's oscillators push each other and never start again. The page nudged by a hair leaves itself
// as fast. (So can a long run with everything turned at random, a little: 20 dB there.) Compiled strictly they still have to follow the page closely; with fast maths they are held to how loud they are.
// Each processor rounds in its own way, so a Drift starts about a thousandth from the page's on a Mac and is somewhere else within seconds. The page with its Drift nudged by a
// billionth is up to 10 dB from itself in a half second, so 12 is the limit there. What a real fault can't hide from is the start: the first half second has to be near, before they part.
const has = (changes, box, id) => changes.some(([, one, v]) => one === `s${box}_part` && v === part(box, id));
function compare(name, changes) {
  globalThis.sang = false;
  const wild = has(changes, 5, "drift") || has(changes, 6, "drift") || changes.some(([, one, v]) => (/_by$/.test(one) && v === 3) || (/_source$/.test(one) && v === 6)), free = wild || has(changes, 1, "complex"), strict = LIMIT < -30;
  const a = pagePlays(changes, 8), sings = globalThis.sang || loops.has(name), b = pluginPlays(changes, 8), { worst, loudest, first } = apart(a, b, 8), off = Math.max(...Array.from({ length: 16 }, (_, h) => Math.abs(loud(a, h) - loud(b, h))));
  const near = free ? (!wild || first < -30) && (!strict || worst < -14) : worst < (!strict && name.includes("random") ? -20 : LIMIT), most = !free ? 0.25 : strict ? 0.5 : wild ? 12 : 1;
  say((near || sings) && off < most && loudest > 0.01, `${name}: ${worst.toFixed(0)} dB apart at the worst${sings ? " (it sings)" : wild ? ` (it runs free, from ${first.toFixed(0)})` : free ? " (it runs free)" : ""}, ${off.toFixed(2)} dB in loudness, peak ${loudest.toFixed(2)}`);
  if (globalThis.sang) compare(`${name}, on Calm`, changes.filter(([, one, v]) => !(/^s[234]_sw$/.test(one) && v > 0)));
}
for (const [name, changes] of Object.entries(cases)) if (name.includes(process.argv[4] ?? "")) compare(name, changes);
// The host's block changes nothing.
const round = cases["sent back round the matrix"], plain = pluginPlays(round, 8);
for (const block of [64, 100, 256, 441, 1024]) { const { worst } = apart(plain, pluginPlays(round, 8, { block }), 8); say(worst < -100, `blocks of ${block}: ${worst.toFixed(0)} dB from blocks of 128`); }
console.log(failed ? `${failed} NOT THE SAME` : "THE SAME as the page"); process.exitCode = failed ? 1 : 0;
