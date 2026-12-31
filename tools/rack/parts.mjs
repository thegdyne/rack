// The page (sketch/rack.html) says what every part is: its dials, words, switches and where they start. This writes that down for the plugin, so there is
// one description and no copy to keep: ui/parts.js for the panel and PartTable.h for the sound. Run it after changing the page's parts; check.mjs says if it is due.
//   node tools/rack/parts.mjs
import { readFileSync, writeFileSync } from "node:fs";
const at = path => new URL(`../../source/capsules/rack/${path}`, import.meta.url);

export function made() {
  const block = readFileSync(at("sketch/rack.html"), "utf8").match(/<script id="parts">([\s\S]*?)<\/script>/)[1];
  const { PARTS, dialOf } = new Function(`${block}; return { PARTS, dialOf };`)();
  const number = x => { const text = String(Number(x.toPrecision(12))); return /[.e]/.test(text) ? text : text + ".0"; };
  const lists = Object.entries(PARTS).map(([kind, parts]) => {
    const rows = parts.map(part => {
      const count = Math.max(1, part.ways?.length ?? 1), seen = [0, 1, 2, 3].map(() => []);
      const ways = Array.from({ length: count }, (_, way) => `{ { ${[0, 1, 2, 3].map(k => {
        const d = dialOf(part, k, way); if (!d) return "{ 0.0, 0.0, false, 0 }";
        let which = seen[k].indexOf(d); if (which < 0) which = seen[k].push(d) - 1;
        return `{ ${number(d.def)}, ${number(d.reach)}, ${!!d.steps}, ${which} }`;
      }).join(", ")} } }`);
      while (ways.length < 8) ways.push("{}");
      return `    { "${part.id}", ${part.switch?.labels.length ?? 1}, ${count}, ${part.dials.length}, ${part.late ?? 0}, ${!!part.rests}, ${!!part.plays}, ${!!part.pitched}, ${!!part.timed}, { {\n        ${ways.join(",\n        ")} } } }`;
    });
    return `inline constexpr std::array<PartSpec, ${parts.length}> ${kind}s { {\n${rows.join(",\n")} } };`;
  });
  return {
    "ui/parts.js": `// Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit.\n${block.trim()}\n`,
    "PartTable.h": `#pragma once

#include <array>

// Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit.
namespace capsule::parts
{
// Where a dial starts and how far movement pushes it at full, both of its travel. steps: it rests on note lengths, and movement doesn't step it. A dial that is something else
// on another setting of the switch has another number there.
struct DialSpec
{
    double start, reach;
    bool steps;
    int which;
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
