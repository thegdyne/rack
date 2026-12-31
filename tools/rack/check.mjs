// Rack's page against the plugin: the same settings, riff and tempo through both, and how far apart what comes out is.
//   node tools/rack/check.mjs <the Tests program>          run after a build. Nothing is heard, nothing is changed
//   node tools/rack/check.mjs <program> strict             for one compiled without fast maths: then the two have to be 60 dB apart or better
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";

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
const base = { volume: 0.8, power: 1, s5_seed: 247, s6_seed: 247 };
KINDS.forEach((kind, s) => {
  base[`s${s + 1}_part`] = PARTS[kind].findIndex(p => p.id === fresh.parts[s]); base[`s${s + 1}_sw`] = 0; base[`s${s + 1}_sync`] = 0; base[`s${s + 1}_hit`] = 0;
  for (let k = 1; k < 5; k++) { base[`s${s + 1}_d${k}_amt`] = 0; base[`s${s + 1}_d${k}_by`] = 0; }
});
for (let a = 0; a < 4; a++) { base[`col${a + 1}_source`] = a; base[`row${a + 1}_target`] = a; for (let b = 1; b < 5; b++) base[`col${a + 1}_row${b}`] = 0; }
Object.assign(base, fresh.set);

// In its first block, 2.7 ms, the page doesn't know yet how late Whalesong is, so what waits for it starts waiting a block late. Put right here, or every comparison starts apart.
const late = "slots[b].part?.late ?? 0", sound = code("sound").replace(late, "partIn(b, c[IDS[b].part]).late ?? 0");
// And each block it is asked whether Whalesong is singing by itself.
const song = "notch: part(3) }).run(fed);", parts = code("parts").replace(song, "notch: part(3) }).run(fed, globalThis.sang ||= o.sings());");
if (!code("parts").includes(song) || !code("sound").includes(late)) throw new Error("rack.html has changed: look at how this check starts it");
let Sketch = null;
globalThis.currentTime = 0;
new Function("sampleRate", "registerProcessor", "AudioWorkletProcessor", `${parts}${sound}\n(${thread.trim()})();`)(RATE, (_, C) => { Sketch = C; },
  class { constructor() { this.port = { postMessage(m) { if (m.error) throw new Error(m.error); } }; } });
function pagePlays(changes, seconds) {
  const c = Object.fromEntries(Object.entries(base).map(([id, v]) => [id, Math.fround(v)]));
  c.tempo = BPM; c.drums = { beat: 0, at: 0, bpm: BPM };
  const node = new Sketch({ processorOptions: { values: c, blocks: bytes } }), none = [[new Float32Array(128)]], out = [[new Float32Array(128), new Float32Array(128)]], all = new Float32Array(2 * Math.ceil(RATE * seconds / 128) * 128);
  let next = 0;
  for (let at = 0; at < RATE * seconds; at += 128) {
    currentTime = at / RATE;
    for (; next < changes.length && changes[next][0] <= at; next++) c[changes[next][1]] = Math.fround(changes[next][2]);
    node.process(none, out);
    for (let i = 0; i < 128; i++) { all[2 * (at + i)] = out[0][0][i]; all[2 * (at + i) + 1] = out[0][1][i]; }
  }
  return all;
}
function pluginPlays(changes, seconds, { block = 128, frames = 1 } = {}) {
  const from = join(folder, "asks.txt"), to = join(folder, "sound.f32");
  writeFileSync(from, [`rate ${RATE}`, `bpm ${BPM}`, `seconds ${seconds}`, `block ${block}`, `frames ${frames}`, ...changes.map(x => x.join(" "))].join("\n") + "\n");
  execFileSync(tests, ["[.rack-file]"], { stdio: "ignore", env: { ...process.env, RACK_ASKS: from, RACK_OUT: to } });
  const data = readFileSync(to);
  return new Float32Array(data.buffer, data.byteOffset, data.length / 4);
}
// How loud the difference is against the sound, in dB, over each half second, and the worst of them.
function apart(a, b, seconds) {
  let worst = -200, loudest = 0; const total = Math.floor(2 * RATE * seconds);
  for (let i = 0; i < total; i++) loudest = Math.max(loudest, Math.abs(a[i]));
  for (let from = 0; from < total; from += RATE) {
    let x = 0, d = 0;
    for (let i = from; i < Math.min(total, from + RATE); i++) { x += a[i] * a[i]; d += (a[i] - b[i]) ** 2; }
    worst = Math.max(worst, 10 * Math.log10((d + 1e-15) / (x + 1e-7)));
  }
  return { worst, loudest };
}

let failed = 0;
const say = (good, text) => { if (!good) failed++; console.log(`${good ? "pass" : "FAIL"}  ${text}`); };
const set = changes => Object.entries(changes).map(([id, v]) => [0, id, v]);
const all = { col1_row1: 0.4, col2_row1: 0.6, col3_row1: 0.6, col4_row1: 0.6 }, into = { col1_row2: 0.7, col1_row3: 0.7, col1_row4: 0.7 };

// What the plugin opens with is what the page opens with.
const told = execFileSync(tests, ["[.rack-defaults]"], { encoding: "utf8", env: { ...process.env, RACK_OUT: join(folder, "defaults.txt") } }) && readFileSync(join(folder, "defaults.txt"), "utf8");
const odd = told.trim().split("\n").map(l => l.split(" ")).filter(([id, v]) => !(id in base) || Math.abs(base[id] - Number(v)) > 1e-6);
say(odd.length === 0, `opens on his start patch${odd.length ? `, but for ${odd.slice(0, 5).map(x => x[0]).join(", ")}` : ""}`);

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
let seed = 20261231; const roll = () => (seed = (seed * 48271) % 2147483647) / 2147483647;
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
}
// Compiled strictly, all of these are 70 to 145 dB down. The plugin is built with fast maths, which rounds the last digits another way, and a voice that feeds
// itself drifts a little for it: 30 dB is the limit SynthVoice's own test has for that, and it has to be as loud throughout. A Whalesong that sings by
// itself starts from those last digits, so it is held to its loudness: the plugin compiled two ways differs from itself as much. The page's own Whalesong says
// whether it sang, and then the same run is played again with it on Calm, where it doesn't, and has to be as near as any other.
const LIMIT = process.argv[3] === "strict" ? -60 : -30, loops = new Set(["sent back round the matrix", "Whalesong howling into itself"]);   // these two sing by going round the matrix
cases["Whalesong howling into itself"] = set({ ...all, ...into, col3_row3: 0.75 });
const loud = (x, h) => { let sum = 0; for (let i = h * RATE; i < (h + 1) * RATE; i++) sum += x[i] * x[i]; return 10 * Math.log10(sum / RATE + 1e-7); };
function compare(name, changes) {
  globalThis.sang = false;
  const a = pagePlays(changes, 8), sings = globalThis.sang || loops.has(name), b = pluginPlays(changes, 8), { worst, loudest } = apart(a, b, 8), off = Math.max(...Array.from({ length: 16 }, (_, h) => Math.abs(loud(a, h) - loud(b, h))));
  say((worst < LIMIT || sings) && off < 0.25 && loudest > 0.01, `${name}: ${worst.toFixed(0)} dB apart at the worst${sings ? " (it sings)" : ""}, ${off.toFixed(2)} dB in loudness, peak ${loudest.toFixed(2)}`);
  if (globalThis.sang) compare(`${name}, on Calm`, changes.filter(([, id]) => id !== "s3_sw"));
}
for (const [name, changes] of Object.entries(cases)) compare(name, changes);
// The host's block changes nothing.
const round = cases["sent back round the matrix"], plain = pluginPlays(round, 8);
for (const block of [64, 100, 256, 441, 1024]) { const { worst } = apart(plain, pluginPlays(round, 8, { block }), 8); say(worst < -100, `blocks of ${block}: ${worst.toFixed(0)} dB from blocks of 128`); }
console.log(failed ? `${failed} NOT THE SAME` : "THE SAME as the page"); process.exitCode = failed ? 1 : 0;
