// The page in the plugin's window: its controls kept level with the plugin's, and its lamps lit by the plugin's sound. The rest is the page (index.html).
{
  // Values from the plugin (a project, a controller, the host, a swap) go in together, once a frame, in the order the page's own load() has: what is in a box, then
  // what its dials are, then who moves them before how far. Out of that order the small knobs take a value for a turn of the hand, and let go of it.
  const order = [/_part$/, /_(sw|sync)$/, /_(source|target)$/, /_by$/, /_amt$/, /^col\d_row\d$/, /./], placeOf = id => order.findIndex(kind => kind.test(id));
  const arrived = new Map(), alone = new Map();   // alone: how far a dial is moved, with nobody yet to move it
  let due = false;
  function settle() {
    due = false;
    for (const id of [...arrived.keys()]) if (id.endsWith("_by") && !arrived.has(id.slice(0, -3) + "_amt") && alone.has(id.slice(0, -3) + "_amt")) arrived.set(id.slice(0, -3) + "_amt", alone.get(id.slice(0, -3) + "_amt"));
    const words = [said, saidAt];   // a small knob says what it does when it is turned, and nobody has turned these
    const list = [...arrived].sort(([a], [b]) => placeOf(a) - placeOf(b)); arrived.clear();
    if (list.some(([id]) => id.endsWith("_amt"))) small.stop();
    busy = true;
    for (const [id, value] of list) {
      if (id.endsWith("_amt")) {
        alone.delete(id);
        if (Math.abs(value - 0.5) > 1e-6 && !c[id.slice(0, -4) + "_by"].getScaledValue()) { alone.set(id, value); continue; }
      }
      c[id].setNormalisedValue(value);
    }
    busy = false; [said, saidAt] = words;
    if (list.some(([id]) => placeOf(id) < 3)) refresh(); else { small.light(); redraw(); }
  }
  const lampOf = el => { const lamp = el.firstChild; let was = ""; return v => { const to = Math.pow(unit(v), 0.7).toFixed(1); if (to !== was) { was = to; lamp.style.setProperty("--rk-lit", to); } }; };
  const ins = boxes.map(b => b.into && lampOf(b.into)), outs = boxes.map(b => lampOf(b.out)), outLamp = lampOf(outJack);

  // lamps: how loud the four sounds and the output are, where the two movers are, and what goes into boxes 2 to 4. places: where every dial has been moved to.
  // song: whether the host plays, and its tempo (Capsule.h, live).
  function heard({ lamps, places, song }, changed) {
    if (changed.includes("song") && song) {
      const played = songPlays, was = drumsBpm; [songPlays, drumsBpm] = [song[0] > 0.5, song[1]];
      pace(); if (was !== drumsBpm) lengths(); if (played !== songPlays) redraw();
    }
    if (!lamps || !places || !changed.some(name => name !== "song")) return;
    const levels = lamps.slice(0, 5), movers = lamps.slice(5, 7);
    live = { levels, movers, places: [1, 1, 1, 1, ...places], turned: FOUR.map(k => { const a = c[`col${k + 1}_source`].getScaledValue(); return a < 4 ? levels[a] : movers[a - 4]; }) };
    boxes.forEach((b, k) => { outs[k](k < 4 ? levels[k] : now(k).rests ? movers[k - 4] : 0.5 + 0.5 * movers[k - 4]); ins[k]?.(lamps[6 + k]); });
    outLamp(levels[4]);
    const loud = levels[4] > 0 ? Math.pow(10, (levels[4] - 1) * 42 / 20) : 0; meter.hit([loud, loud]);
    // The matrix's bars ease to where they are going, a step each time they are shown, and the plugin says nothing more once nothing changes: so a few more.
    if (!easing) setTimeout(ease, 34); easing = 9;
    grid.show({ turned: live.turned, places: live.places, silent: false }); small.show(movers);
    if (changed.includes("lamps")) redraw();
  }
  let easing = 0;
  function ease() { if (--easing <= 0) return void (easing = 0); grid.show({ turned: live.turned, places: live.places, silent: false }); setTimeout(ease, 34); }
  addEventListener("DOMContentLoaded", () => {
    if (!window.plugin) return;
    for (const id of window.plugin.parameters) window.plugin.link(id, { getNormalisedValue: c[id].getNormalisedValue, valueChangedEvent: c[id].valueChangedEvent,
      setNormalisedValue(value) { arrived.set(id, value); if (!due) { due = true; requestAnimationFrame(settle); } } });
    window.plugin.onLive(heard);
  });
}
