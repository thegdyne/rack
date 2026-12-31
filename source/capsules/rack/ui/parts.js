// Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit.
const unit = x => Math.max(0, Math.min(1, x));
const times = (low, high) => x => low * Math.pow(high / low, x), where = (low, high, v) => Math.log(v / low) / Math.log(high / low);
const percent = v => Math.round(100 * v) + "%", either = v => (Math.round(100 * v) > 0 ? "+" : "") + Math.round(100 * v) + "%";
const decibels = v => (v > 0.05 ? "+" : "") + (Math.abs(v) < 0.05 ? "0" : v.toFixed(1)) + " dB";
const hertz = v => v >= 10000 ? (v / 1000).toFixed(1) + " kHz" : v >= 1000 ? (v / 1000).toFixed(2) + " kHz" : v.toFixed(v < 10 ? 2 : 0) + " Hz";
const lasts = v => v < 0.1 ? (1000 * v).toFixed(v < 0.01 ? 1 : 0) + " ms" : v.toFixed(v < 10 ? 2 : 0) + " s";
const noteOf = hz => { const at = 69 + 12 * Math.log2(hz / 440), near = Math.round(at), off = Math.round(100 * (at - near)); return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][(near % 12 + 12) % 12] + (Math.floor(near / 12) - 1) + (Math.abs(off) > 5 ? ` ${off > 0 ? "+" : ""}${off}c` : ""); };
const dial = (name, def, help, at = x => x, words = percent, reach = 0.5) => ({ name, def, help, at, words, reach });
const AMOUNT = () => dial("Amount", 1, "How much of it comes out. At the bottom it moves nothing"), OFFSET = () => dial("Offset", 0.5, "Moves the whole swing up or down", x => 2 * x - 1, either);
const held = v => Math.max(-1, Math.min(1, v));
const PITCH = () => dial("Pitch", where(32, 880, 82.407), "The note it plays", times(32, 880), noteOf, 0.122);
// Grains' pitch rests on a few intervals, as the engine does (Grains.cpp, semitonesFor).
const restsOn = knob => { const steps = [0, 1, 3, 4, 7, 12, 24, 24], turn = 2 * knob - 1, at = Math.min(Math.abs(turn) * 6, 6), i = Math.floor(at), p = unit((at - i - 1 / 3) * 1.5), s = p * p * (3 - 2 * p); return Math.sign(turn) * (steps[i] + ((steps[i + 1] ?? 24) - steps[i]) * s); };
const shapeOf = v => { const at = 3 * v, k = Math.min(3, Math.round(at)), names = ["Low", "Band", "High", "Notch"]; return Math.abs(at - k) < 0.04 ? names[k] : names[Math.floor(at)] + " / " + names[Math.floor(at) + 1]; };
const stereo = () => ({ left: new Float32Array(128), right: new Float32Array(128) });
// How loud a sound is against its own loudest lately, over 18 dB, 0 to 1.
function hearing(rate) {
  let now = 0, loudest = 0.0079;
  return (sound, n) => {
    for (let i = 0; i < n; i++) { const a = Math.max(Math.abs(sound.left[i]), Math.abs(sound.right[i])); now += (a - now) * (a > now ? 0.02 : 0.0007); }
    loudest = Math.max(now, loudest * Math.pow(10, -3 / 20 * n / rate), 0.0079);
    return unit(1 + 20 * Math.log10((now + 1e-9) / loudest) / 18);
  };
}

// A dial in time with the song: it steps through note lengths. Movement doesn't step it: the part is given how far it is pushed.
const NOTES = { "4 bars": [1, 16], "2 bars": [2, 8], "1 bar": [3, 4], "1/2": [4, 2], "1/4 dot": [5, 1.5], "1/4": [6, 1], "1/8 dot": [7, 0.75], "1/4 trip": [8, 2 / 3], "1/8": [9, 0.5], "1/8 trip": [10, 1 / 3], "1/16": [11, 0.25] };   // its place in Division.h, and how many quarter notes
const inTime = (name, lengths, start, help, reach) => ({ ...dial(name, (lengths.indexOf(start) + 0.5) / lengths.length, help, x => lengths[Math.min(lengths.length - 1, Math.floor(x * lengths.length))],
  (v, bpm) => { const s = NOTES[v][1] * 60 / bpm; return `${v} = ${s < 1 ? Math.round(1000 * s) + " ms" : s.toFixed(1) + " s"}`; }, reach), steps: true });
const ECHO_NOTES = inTime("Time", ["1/16", "1/8 trip", "1/8", "1/4 trip", "1/8 dot", "1/4", "1/4 dot", "1/2"], "1/4", "How long before it comes back, as a note length. Movement bends it off the beat", 0.144);
const LFO_NOTES = inTime("Rate", ["4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/8 trip", "1/16"], "1 bar", "How often it goes round, as a note length. Nothing moves it until it is Free", 0);
const SCALES = [["Minor", 2], ["Dorian", 1], ["Phrygian", 3], ["Mixolydian", 0]];

const DAMP = dial("Damp", 0.5, "Stack: how tall the stack is. Burst: how soon each burst dies");
// Voice's models: the ones whose notes die away as Decay says, of the 24 in SynthVoice.h. The two dials in the middle are each one's own.
// set: those two and Decay to the engine's harmonics, timbre and morph. Pluck rings by its morph, so its Decay goes there.
const VOICES = [
  { name: "Waves", model: 8, gain: 1, a: dial("Detune", 0.53, "How far apart its two waves are. In the middle they are together", x => 2 * x - 1, either), b: dial("Shape", 0.7, "From a soft triangle to a bright saw"), set: (a, b) => [a, 0.5, b] },
  { name: "Filter", model: 0, gain: 1.7, a: dial("Cutoff", 0.45, "How bright it is"), b: dial("Resonance", 0.35, "How much the filter rings"), set: (a, b) => [b, a, 0.5] },
  { name: "Folder", model: 9, gain: 1.25, a: dial("Fold", 0.4, "Turns the wave back on itself, for more overtones"), b: dial("Wave", 0.3, "The wave it starts from"), set: (a, b) => [b, a, 0.5] },
  { name: "FM", model: 10, gain: 1.15, a: dial("Ratio", 0.5, "How the two sines are tuned: bells, keys and basses"), b: dial("Bright", 0.35, "How much one pushes the other"), set: (a, b) => [a, b, 0.5] },
  { name: "Pluck", model: 19, gain: 4, a: dial("Stretch", 0.2, "How far its overtones are out of tune, from a string to something stranger"), b: dial("Bright", 0.5, "How hard it is plucked"), set: (a, b, decay) => [a, b, 0.75 * decay] },
  { name: "Table", model: 13, gain: 1.3, a: dial("Table", 0.15, "Which set of waves"), b: dial("Position", 0.4, "Which wave in the set"), set: (a, b) => [a, b, 0.5] },
  { name: "Organ", model: 12, gain: 0.95, a: dial("Overtone", 0.3, "Which overtone stands out"), b: dial("Width", 0.5, "How many stand out with it"), set: (a, b) => [0, a, b] },
  { name: "Chords", model: 14, gain: 1.5, a: dial("Chord", 0.3, "Which chord, of eleven", x => x, v => String(1 + Math.round(10 * v))), b: dial("Wave", 0.3, "The wave it is made of"), set: (a, b) => [a, 0.3, b] }];
const midiOf = hz => 69 + 12 * Math.log2(hz / 440);

const PARTS = {
  source: [
    { id: "complex", name: "Complex", says: "Two oscillators pushing each other", pitched: true, switch: { name: "Way", labels: ["Push", "Stack", "Burst"], help: "How the two meet" },
      dials: [PITCH(), dial("Ratio", where(0.25, 8, 1.5), "The second oscillator, as a multiple of the first. Whole numbers ring, in between it clangs", times(0.25, 8), v => v.toFixed(2) + " x", 0.2),
        dial("Modulate", 0, "How much one pushes the other"), dial("Fold", 0, "Turns the wave back on itself, for more overtones")],
      // In Stack and Burst the third dial is Damp, which does more there.
      ways: [null, { 2: DAMP }, { 2: DAMP }],
      make(lab, rate) { const o = lab.complex(), out = stereo(); return { own: [o], run([hz, ratio, third, fold], { sw }) { const made = o.set({ hzA: hz, hzB: hz * ratio, fold, mod: sw ? 0 : third, damp: sw ? third : 0, way: sw }).run().left; for (let i = 0; i < 128; i++) out.left[i] = out.right[i] = 0.55 * made[i]; return out; } }; } },
    { id: "tones", name: "Tones", says: "Three sines, two of them beating", pitched: true,
      dials: [PITCH(), dial("Interval", where(1, 4, 1.5), "The third sine, as a multiple of the first", times(1, 4), v => v.toFixed(2) + " x", 0.25),
        dial("Beat", where(0.02, 18, 0.5), "How fast the first two beat against each other", times(0.02, 18), hertz, 0.3), dial("Fold", 0, "Turns the wave back on itself, for more overtones")],
      make(lab, rate) {
        const out = stereo(), turn = 2 * Math.PI / rate / 2; let a = 0, b = 1.3, d = 2.1, f = 0, p = 0, was = [0, 0];
        return { run([hz, interval, beat, fold], { n }) {
          p ||= hz;
          for (let i = 0; i < n; i++) {
            f += (fold - f) * 0.001; p += (hz - p) * 0.002;
            const on = Math.min(1, f * 20), deep = 0.25 + 13.2 * Math.pow(f, 0.95), folded = x => x + (0.72 * Math.sin(x * 1.266 * deep) / Math.min(deep, 1.35) - x) * on;
            let l = 0, r = 0;
            for (let o = 0; o < 2; o++) {   // twice over, as the fold makes overtones
              a = (a + p * turn) % (2 * Math.PI); b = (b + (p + beat) * turn) % (2 * Math.PI); d = (d + p * interval * turn) % (2 * Math.PI);
              const x = Math.sin(a), y = Math.sin(b), z = Math.sin(d), nl = folded(x * 0.3 + y * 0.36 + z * 0.13), nr = folded(x * 0.3 + y * 0.24 + z * 0.24);
              l += 0.25 * (nl + was[0]); r += 0.25 * (nr + was[1]); was = [nl, nr];
            }
            out.left[i] = 0.8 * l; out.right[i] = 0.8 * r;
          }
          return out;
        } };
      } },
    // struck: it is silent until a note comes. Notes from Melody go by Pitch: that is the riff's lowest home note.
    { id: "voice", name: "Voice", says: "A synth voice, one note at a time", struck: true, switch: { name: "Model", labels: VOICES.map(v => v.name), help: "Which kind of sound" }, button: { name: "Strike", help: "Plays the note Pitch is on" },
      dials: [{ ...PITCH(), def: where(32, 880, 164.81) }, VOICES[0].a, VOICES[0].b, dial("Decay", 0.45, "How long a note takes to die away")], ways: VOICES.map(v => ({ 1: v.a, 2: v.b })),
      make(lab) {
        const o = lab.voice(), out = stereo(); let was = -1, loud = 1;
        return { own: [o], run([hz, a, b, decay], { sw, pressed, notes, n }) {
          const v = VOICES[sw], [harmonics, timbre, morph] = v.set(a, b, decay);
          if (sw !== was) { loud = was < 0 ? 1 : 0; was = sw; }   // another model is a cut: come up from nothing
          o.set({ model: v.model, frequency: midiOf(hz), harmonics, timbre, morph, decay });
          if (pressed) o.strike(hz, 1);
          for (const e of notes ?? []) e.isOn ? o.strike(hz * Math.pow(2, e.up / 12), e.force) : o.release();
          const made = o.run().left;
          for (let i = 0; i < n; i++) { loud = Math.min(1, loud + 0.004); out.left[i] = out.right[i] = v.gain * loud * made[i]; }
          return out;
        } };
      } },
    { id: "input", name: "Input", says: "What comes in: a microphone, a file or the test sounds",
      dials: [...[["Low", "The bass"], ["Mid", "The middle"], ["High", "The top"]].map(([name, what]) => dial(name, 0.5, what + ". In the middle it is as it came, at the bottom it is gone", x => 2 * x - 1, either)),
        dial("Level", 0.5, "How loud what comes in is. In the middle it is as it came", x => 4 * x * x, v => v < 0.001 ? "Off" : (20 * Math.log10(v)).toFixed(1) + " dB")],
      make(lab) { const o = lab.isolator(), out = stereo(); let g = 1; return { own: [o], run([low, mid, high, level], { bright, n }) { const made = o.set({ low, mid, high }).run(bright); for (let i = 0; i < n; i++) { g += (level - g) * 0.002; out.left[i] = g * made.left[i]; out.right[i] = g * made.right[i]; } return out; } }; } }],
  effect: [
    { id: "wash", name: "Wash", says: "A reverb to play, from steps to a cloud", switch: { name: "Style", labels: ["Limit", "Distort", "Shimmer"], help: "What holds the tail back" }, button: { name: "Hold", help: "For as long as it is held, the tail is caught and builds" },
      dials: [dial("Size", 0.55, "One step of the echoes"), dial("Dense", 0.6, "At the bottom separate echoes, at the top a reverb"), dial("Tone", 0.5, "What is taken out every time round: left the highs, right the lows. In the middle nothing", x => 2 * x - 1, either),
        dial("Regen", 0.3, "How much comes round again. From the middle the tail never fades")],
      make(lab) { const o = lab.wash().set({ mix: 1 }); return { own: [o], gain: 1.3, run: ([size, dense, tone, regen], { sw, held, input }) => o.set({ size, dense, regen, tone, style: sw, hold: held }).run(input) }; } },
    { id: "spring", name: "Spring", late: 96, says: "A real spring tank", button: { name: "Crash", help: "Kicks the tank, as hard as Crash force. It needs nothing going in" },
      dials: [dial("Drive", 0, "How hard the springs are hit"), dial("Leak", 0.5, "How much dry top end gets straight across. In the middle it is as measured", x => 4 * x * x, v => v.toFixed(1) + " x"), dial("Crash force", 1, "How hard Crash kicks it, from a fingertip to a good shake"), dial("Feedback", 0, "How much goes round again. Near 80% it hangs on, past that it howls")],
      make(lab) { const o = lab.spring().set({ mix: 1 }); return { own: [o], run([drive, leak, force, feedback], { pressed, input }) { if (pressed) o.kick(force); return o.set({ drive, leak, feedback }).run(input); } }; } },
    { id: "whalesong", name: "Whalesong", late: 48, says: "A filter that sings", switch: { name: "Resonance is", labels: ["Calm", "Wild"], help: "Wild is the jumper on the board: the ringing goes further" },
      dials: [dial("Cutoff", where(20, 20000, 900), "Where it cuts, and the note it sings", times(20, 20000), hertz, 0.3),
        dial("Resonance", 0.25, "How much it rings. From about 90% it sings by itself"), dial("Drive", 0, "How hard it is fed"), dial("Shape", 0, "Which part of the sound is kept: low, band, high, then notch, and anywhere between", x => x, shapeOf)],
      make(lab) { const o = lab.whalesong(), fed = stereo(); let g = 1; return { own: [o], gain: -1,   /* the circuit turns the sound upside down: turned back, so it adds to the sound it came from */
        run([hz, resonance, drive, shape], { sw, input, n }) {
        const to = Math.pow(4, drive); for (let i = 0; i < n; i++) { g += (to - g) * 0.002; fed.left[i] = g * input.left[i]; fed.right[i] = g * input.right[i]; }
        const part = k => Math.max(0, 1 - Math.abs(3 * shape - k));
        return o.set({ input: 0.75, hz, resonance, wild: sw === 1, low: part(0), band: part(1), high: part(2), notch: part(3) }).run(fed); } }; } },
    { id: "grains", name: "Grains", says: "The last four seconds, in pieces", switch: { name: "Memory", labels: ["Live", "Frozen"], help: "Frozen stops recording and plays what is there" },
      dials: [dial("Size", 0.6, "How long each one is. Below a third they play backwards"), dial("Pitch", 0.5, "Higher or lower. It rests on a few intervals", x => x, v => { const s = restsOn(v); return (s > 0.05 ? "+" : "") + s.toFixed(Math.abs(s - Math.round(s)) < 0.05 ? 0 : 1).replace("-0", "0") + " st"; }),
        dial("Time", 0.25, "How far back they are taken from", x => x, v => (4 * v).toFixed(1) + " s"),
        dial("Density", 0.8, "How many grains. In the middle none, left steady, right by chance", x => x, v => v > 0.48 && v < 0.52 ? "None" : (v < 0.5 ? "Steady " : "Chance ") + Math.round(200 * Math.abs(v - 0.5)) + "%")],
      make(lab) { const o = lab.grains(); return { own: [o], gain: 1.2, run: ([size, pitch, time, density], { sw, input }) => o.set({ density, size, pitch, time, frozen: sw === 1 }).run(input) }; } },
    { id: "echo", name: "Echo", says: "A plain delay", switch: { name: "Time is", labels: ["Free", "In time"], help: "Free, Time is in seconds. In time, it is a note length at the rack's Tempo" }, ways: [null, { 0: ECHO_NOTES }],
      dials: [dial("Time", where(0.02, 2.5, 0.36), "How long before it comes back", times(0.02, 2.5), lasts, 0.144), dial("Tone", 0.8, "Turned down, every repeat is duller than the last"), dial("Flutter", 0, "The wobble of a worn tape"), dial("Feedback", 0.35, "How much of each repeat goes round again. At the top it hangs on")],
      make(lab) { const o = lab.echo().set({ pingPong: 0 }); return { own: [o], run([time, tone, flutter, feedback], { sw, pushes, input }) {
        if (sw) o.set({ every: NOTES[time][0], bend: pushes[0] * Math.log2(2.5 / 0.02) }); else o.set({ every: -1, bend: 0, seconds: time });
        return o.set({ bpm: 0, feedback: 1.05 * feedback, tone, flutter }).run(input); } }; } },
    { id: "heat", name: "Heat", late: 48, says: "Dirt, from warm to broken", switch: { name: "Type", labels: ["Tape", "Valve", "Crunch", "Fuzz"], help: "Which circuit" },
      dials: [dial("Low", 0.5, "The bass, 12 dB either way", x => 24 * x - 12, decibels), dial("High", 0.5, "The top, 12 dB either way", x => 24 * x - 12, decibels), dial("Break", 0, "Falls apart, as an early sampler does"), dial("Drive", 0.5, "How hard the circuit is pushed")],
      make(lab) { const o = lab.heat(), k = lab.crush(); return { own: [o, k], run([low, high, broken, drive], { sw, input }) { return k.set({ hz: 26000 * Math.pow(0.07, broken), bits: 10 - 6.8 * broken, tone: 1, mix: Math.min(1, broken * 25) }).run(o.set({ circuit: sw, drive, low, high }).run(input)); } }; } },
    { id: "empty", name: "Empty", says: "Nothing in this slot", dials: [], make() { const out = stereo(); return { run: () => out }; } }],
  mover: [
    { id: "lfo", name: "LFO", says: "A wave going round", colour: 0, switch: { name: "Wave", labels: ["Sine", "Triangle", "Square", "Random"], help: "Its shape" }, timed: "Rate", ways: [null, { 0: LFO_NOTES }],
      dials: [dial("Rate", where(0.01, 20, 0.3), "How often it goes round", times(0.01, 20), v => v < 1 ? (1 / v).toFixed(1) + " s" : hertz(v), 0.27), dial("Skew", 0.5, "Pushes the middle of the wave to one side", x => 2 * x - 1, either), OFFSET(), AMOUNT()],
      make(lab, rate) { let turns = 0; const wave = ([speed, skew], { sw, sync, beat, n }) => {
        if (sync) turns = beat / NOTES[speed][1]; else turns += speed * n / rate; const whole = Math.floor(turns), p = turns - whole, mid = 0.5 + 0.48 * skew, lean = p < mid ? 0.5 * p / mid : 0.5 + 0.5 * (p - mid) / (1 - mid);
        if (sw === 3) { let x = Math.imul(whole + 77, 0x9e3779b1); x = Math.imul(x ^ x >>> 16, 0x85ebca6b); x = Math.imul(x ^ x >>> 13, 0xc2b2ae35); return ((x ^ x >>> 16) >>> 0) / 2147483648 - 1; }
        return sw === 0 ? Math.sin(2 * Math.PI * lean) : sw === 1 ? 1 - 2 * Math.abs(2 * lean - 1) : lean < 0.5 ? 1 : -1; }; return { run: (v, x) => held(wave(v, x) * v[3] + v[2]) }; } },
    { id: "envelope", name: "Envelope", says: "Up, and back down", rests: true, switch: { name: "Set off by", labels: ["Cycle", "Input", "Other"], def: 0, help: "Cycle goes round by itself. Input is set off by what comes in. Other is set off by the other mover" }, button: { name: "Fire", help: "Sets it off now" },
      dials: [dial("Rise", where(0.001, 20, 0.6), "How long it takes to go up", times(0.001, 20), lasts), dial("Fall", where(0.001, 20, 2), "How long it takes to come down", times(0.001, 20), lasts), dial("Curve", 0.5, "Bends both slopes. In the middle they are straight", x => 2 * x - 1, either), AMOUNT()],
      make(lab, rate) { let at = 0, up = false, armed = true; return { run([rise, fall, curve, amount], { sw, pressed, hears, other, otherRests, n }) {
        const by = sw === 1 ? hears.input - 0.6 : other - (otherRests ? 0.3 : 0);
        if (pressed) up = true; if (sw === 0 && at <= 0) up = true;
        if (sw > 0) { if (by < 0) armed = true; else if (by > 0.05 && armed) { armed = false; up = true; } }
        at += up ? n / rate / rise : -n / rate / fall;
        if (at >= 1) { at = 1; up = false; } else if (at < 0) at = 0;
        const b = 5 * curve; return amount * (Math.abs(b) < 0.01 ? at : Math.expm1(b * at) / Math.expm1(b)); } }; } },
    { id: "drift", name: "Drift", says: "Slow chaos that never repeats", dials: [dial("Speed", 0.5, "How fast it wanders", times(0.03, 3), v => v.toFixed(2) + " x", 0.3), dial("Stir", 0, "Makes the chaos rougher"), dial("Shake", 0, "A quick flicker on top"), AMOUNT()],
      make(lab) { const o = lab.lorenz(), w = lab.wander(7); return { own: [w], run: ([speed, stir, shake, amount]) => held(amount * (o.run(speed, stir).q[0] + shake * w.run(0, 1))) }; } },
    { id: "follower", name: "Follower", says: "How loud something is", rests: true, switch: { name: "Listens to", labels: ["Input", "Source", "Output"], help: "Which sound it follows" },
      dials: [dial("Rise", where(0.001, 20, 0.01), "The quickest it can go up", times(0.001, 20), lasts), dial("Fall", where(0.001, 20, 0.3), "The quickest it can come down", times(0.001, 20), lasts), OFFSET(), AMOUNT()],
      make(lab, rate) { let at = 0; return { run([rise, fall, offset, amount], { sw, hears, n }) { const to = [hears.input, hears.source, hears.output][sw]; at = to > at ? Math.min(to, at + n / rate / rise) : Math.max(to, at - n / rate / fall); return held(at * amount + offset); } }; } },
    // Its notes go to the source by themselves. Its Out is up while a note is on, so it can move or set off anything else.
    { id: "melody", name: "Melody", says: "Plays the source: a riff in time", rests: true, plays: true, switch: { name: "Style", labels: ["Rolling", "Riffs"], help: "Rolling runs round a chord. Riffs are hooks with room between" }, button: { name: "Dice", help: "Another riff" },
      dials: [dial("Busy", 0.5, "How many notes. Turning it up only adds"), dial("Change", 0, "How often a note wanders from the riff and stays there. At the bottom the riff comes back"),
        dial("Bars off", 0, "How long it rests after every two bars", x => Math.round(7 * x), v => v ? v + (v > 1 ? " bars" : " bar") : "None"), dial("Scale", 0.125, "Which notes it may use", x => SCALES[Math.min(3, Math.floor(4 * x))], v => v[0])],
      make(lab) {
        const o = lab.melody().set({ part: 0, key: 0, octave: 0 }).play(true), box = { own: [o], notes: [], run([busy, change, rest, scale], { sw, seed }) {
          const { events } = o.set({ seed, style: sw === 0 ? 1 : 0, busy, change, rest, scale: scale[1], bpm: 0 }).run();
          box.notes = events.map(e => ({ isOn: e.isOn, up: e.midi - 48, force: e.force }));
          const was = on; let struck = false;
          for (const e of events) { on = e.isOn ? Math.max(0.5, e.force) : 0; struck ||= e.isOn; }
          return struck && was ? 0 : on;   // down for a moment between two notes, so each one can set something off
        } }; let on = 0;
        return box;
      } }]
};
const SLOTS = ["source", "effect", "effect", "effect", "mover", "mover"], DIALS = 4;
// Which of its ways a part is in: what its switch says, or for one with a Free / In time switch as well, what that says.
const wayOf = (part, sw, sync) => part.timed ? sync : part.switch ? sw % part.switch.labels.length : 0;
// What a dial is just now: one part has a dial that is something else on some settings of its switch.
const dialOf = (part, k, way) => part.ways?.[way]?.[k] ?? part.dials[k];
const partIn = (slot, k) => PARTS[SLOTS[slot]][Math.min(PARTS[SLOTS[slot]].length - 1, Math.max(0, Math.round(k)))];
