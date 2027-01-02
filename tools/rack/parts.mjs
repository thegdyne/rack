// The page (sketch/rack.html) says what every part is: its dials, words, switches and where they start. This writes that down for the plugin, so there is
// one description and no copy to keep: PartTable.h for the sound, and ui/index.html, which is the page itself without its browser sound,
// for the plugin's window. What the window does instead is ui/window.js. Run it after changing the page's parts; check.mjs says if it is due.
//   node tools/rack/parts.mjs
import { readFileSync, writeFileSync } from "node:fs";
const at = path => new URL(`../../source/capsules/rack/${path}`, import.meta.url);

// The page as the plugin's window. Each change is one line here, and each has to find its place, so a page that has moved on is never half changed.
function windowOf(page) {
  const swap = (from, to) => { const at = page.indexOf(from); if (at < 0) throw new Error(`rack.html no longer has: ${from.slice(0, 80)}`); page = page.slice(0, at) + to + page.slice(at + from.length); };
  const all = (from, to) => { if (!page.includes(from)) throw new Error(`rack.html no longer has: ${from}`); page = page.replaceAll(from, to); };
  const cut = (from, until, to) => { const a = page.indexOf(from), b = page.indexOf(until, a); if (a < 0 || b < 0) throw new Error(`rack.html no longer has: ${from.slice(0, 80)}`); page = page.slice(0, a) + to + page.slice(b); };
  const lab = "../../../library/rumination-lab/";
  swap("<!DOCTYPE html>\n", "<!DOCTYPE html>\n<!-- Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit. -->\n<!-- pictures: vintage_screw -->\n");
  swap(/<meta name="claude:search"[^\n]*\n/.exec(page)[0], '<script type="module" src="./plugin/plugin.js"></script>\n');
  swap(`${lab}sketch/sketch.css`, "./walnut.css");
  cut(`<script src="${lab}sketch/sound.js">`, "<style>", "");
  swap("body { padding-top: 40px; box-sizing: border-box; }", "html, body { margin: 0; overflow: hidden; user-select: none; }\n  .rk-clock { width: 124px; text-align: center; font-weight: 500; opacity: 0.9; } .rk-clock b { display: block; font-size: 46px; line-height: 60px; font-weight: 600; font-variant-numeric: tabular-nums; }");
  swap("<style>", '<link rel="stylesheet" href="./light.css">\n<style>');
  // The knob and the matrix's bars at half the library's size, which is still sharper than they are seen: a quarter of the picture to send, open and draw from.
  swap("<script src=\"../../../library/rumination-lab/vintage/vintage.js\"></script>", `<script>for (const one of ["vintage_knob_pointer", "vintage_neon_bar"]) RUMINATION_STRIPS[one].file = new URL("./parts/" + one + "_128.png", document.baseURI).href;</script>
<script src="../../../library/rumination-lab/vintage/vintage.js"></script>`);
  // The number under a dial: put in at once, each one makes Linux measure the whole page (lab.js, write).
  swap("if (d) dials[k].value.textContent = d.words(d.at(c[id(slot, \"d\" + (k + 1))].getNormalisedValue()), beatsPerMinute());", "if (d) Lab.write(dials[k].value, d.words(d.at(c[id(slot, \"d\" + (k + 1))].getNormalisedValue()), beatsPerMinute()));");
  // Where a dial has been moved to is drawn in its box's turn, not all over the panel at once (lab.js, inTurn).
  swap("to(v) { moved = v; show(); }", "to(v) { moved = v; Lab.inTurn(over, show); }");
  swap("if (key === was) return; was = key;", "if (key === was) return false; was = key;");
  // It is always on, and the song's tempo is the host's.
  swap("starts: { col1_row1: 0.5 } }", "starts: { col1_row1: 0.5 }, cc: { web_reset: null } }");
  swap('kind: "toggle", cc: 99,', 'kind: "toggle",');
  swap("</script>\n\n<!-- ===== WIRING ===== -->", 'c.power.setNormalisedValue(1);\n</script>\n\n<!-- ===== WIRING ===== -->');
  swap("drums = Lab.midiClock();", "drums = null;");
  swap('at("topLeft").append(soundKey, newKey, initKey);', 'at("topLeft").append(newKey, initKey);');
  swap("let drumsBpm = 0;", "let songPlays = false, drumsBpm = 0;");
  cut("const pace = () => {", "c.tempo.valueChangedEvent.addListener(() => { pace();", `const pace = () => {
  Lab.write(clockBox.firstChild, drumsBpm ? String(Number(drumsBpm.toFixed(1))) : "-");
  const says = songPlays ? "In time with Bitwig" : "Bitwig is stopped";
  if (boss.lastChild.textContent === says) return;   // a word put in again, the same, still makes Linux measure the whole page
  boss.classList.toggle("rk-following", songPlays); boss.lastChild.textContent = says;
  boss.title = "The tempo and bar 1 are Bitwig's. Melody plays while it plays";
};
`);
  swap("two.append(tempo.el, volume.el);", "two.append(clockBox, volume.el);");
  swap("const tempo = pot(\"tempo\", false)", 'const clockBox = make("div", "rk-clock own-box"); clockBox.append(make("b"), make("span", "", "BPM"));\nconst tempo = pot("tempo", false)');
  swap("setInterval(follow, 250, undefined);\n", "");
  cut("navigator.requestMIDIAccess?.()", "\n", "");
  swap('!c.power.isOn() ? "Press Sound to hear it"', '!songPlays && (now(4).plays || now(5).plays) ? "Press play in Bitwig: Melody plays with the song"');
  // Another part or another switch: the plugin moves what goes with it (Changes.h), and says so.
  cut("  busy = true;\n  kept[slot + was.id]", "  refresh();\n  say(`${part.name} is in slot", '  const let_go = FOUR.some(row => targets[c[`row${row + 1}_target`].getScaledValue()].id.startsWith(`s${slot + 1}_d`));\n  c[id(slot, "part")].setScaledValue(n);\n');
  swap("settings.set(old, state.getNormalisedValue()); face(k); state.setNormalisedValue(settings.get(is) ?? is.def);", "face(k);");
  swap('c[id(slot, "seed")].setScaledValue(Math.floor(Math.random() * 1048576)); say("Another riff");', 'say("Another riff");');
  // The racks are kept in a file, and the panel as it is by the project.
  cut('const STORE = "rumination-rack-1"', "\n", "const store = window.rackStore;");
  cut("let keep = 0; for (const one of SAVED)", "\n", "");
  cut("if (racks.now) { try", "\n", "load(fresh);");
  swap("This browser won't keep it after the page is closed", "It couldn't be kept: the file can't be written");
  swap("  const rack = brought(kept);\n  busy = true;", "  const rack = brought(kept);\n  busy = true; window.rackLoads(true);");
  swap("  busy = false;\n  refresh();\n}\n// The built-in start", "  busy = false; window.rackLoads(false);\n  refresh();\n}\n// The built-in start");
  // The key is a control like any other here: the project keeps it.
  cut("  if (racks.song) for", "\n", ""); cut("  const keep = () => { racks.song", "  show(); at(\"topLeft\").append(two, rest);", "");
  swap('word.textContent = c[one].labels[c[one].getScaledValue()]; boxes', 'Lab.write(word, c[one].labels[c[one].getScaledValue()]); boxes');
  // The glass is drawn when something on it has changed, not all the time.
  all("if (!live) draw();", "redraw();"); swap("if (!busy && !live) draw();", "if (!busy) redraw();");
  swap("saidAt = performance.now(); redraw();", "saidAt = performance.now(); redraw(); setTimeout(redraw, 4600);");
  swap('const glass = at("flow")', 'const redraw = () => Lab.inTurn(at("flow"), draw), glass = at("flow")');
  swap('Lab.fit(at("panel"), 30, 60);', 'Lab.fit(at("panel"), 0, 0);');
  swap('<script id="parts">', '<script src="./store.js"></script>\n<script id="parts">');
  cut('<!-- ===== SOUND ===== -->', "</body>", '<script src="./window.js"></script>\n');
  return page;
}

export function made() {
  const page = readFileSync(at("sketch/rack.html"), "utf8"), block = page.match(/<script id="parts">([\s\S]*?)<\/script>/)[1];
  const { PARTS, dialOf } = new Function(`${block}; return { PARTS, dialOf };`)();
  const number = x => { const text = String(Number(x.toPrecision(12))); return /[.e]/.test(text) ? text : text + ".0"; };
  const lists = Object.entries(PARTS).map(([kind, parts]) => {
    const rows = parts.map(part => {
      const count = Math.max(1, part.ways?.length ?? 1), seen = [0, 1, 2, 3].map(() => []);
      const ways = Array.from({ length: count }, (_, way) => `{ { ${[0, 1, 2, 3].map(k => {
        const d = dialOf(part, k, way); if (!d) return "{ 0.0, 0.0, false, 0, false }";
        let which = seen[k].indexOf(d); if (which < 0) which = seen[k].push(d) - 1;
        return `{ ${number(d.def)}, ${number(d.reach)}, ${!!d.steps}, ${which}, ${!!d.root} }`;
      }).join(", ")} } }`);
      while (ways.length < 8) ways.push("{}");
      return `    { "${part.id}", ${part.switch?.labels.length ?? 1}, ${count}, ${part.dials.length}, ${part.late ?? 0}, ${!!part.rests}, ${!!part.plays}, ${!!part.pitched}, ${!!part.timed}, { {\n        ${ways.join(",\n        ")} } } }`;
    });
    return `inline constexpr std::array<PartSpec, ${parts.length}> ${kind}s { {\n${rows.join(",\n")} } };`;
  });
  return {
    "ui/index.html": windowOf(page),
    "PartTable.h": `#pragma once

#include <array>

// Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit.
namespace capsule::parts
{
// Where a dial starts and how far movement pushes it at full, both of its travel. steps: it rests on note lengths, and movement doesn't step it. A dial that is something else
// on another setting of the switch has another number there. root: a pitch, which picks only the octave when Rack is in key.
struct DialSpec
{
    double start, reach;
    bool steps;
    int which;
    bool root;
};
// switches: how many places its switch has. ways: how many sets of dials. late: in samples. rests: a mover that rests at 0, not in the middle. plays: it plays the
// source. pitched: a drone Melody can play. timed: it has Free and In time beside its switch, and its dials go by those.
struct PartSpec
{
    const char* id;
    int switches, ways, dials, late;
    bool rests, plays, pitched, timed;
    std::array<std::array<DialSpec, 4>, 8> dial;
};
${lists.join("\n")}
}
`,
  };
}
if (process.argv[1] && import.meta.url.endsWith(process.argv[1].split("/").pop())) for (const [name, text] of Object.entries(made())) { writeFileSync(at(name), text); console.log(`wrote ${name}`); }
