// The page in the plugin's window: its controls kept level with the plugin's, and its lamps lit by the plugin's sound. The rest is the page (index.html).
{
  // Values from the plugin (a project, a controller, the host, a swap) go in together, once a frame, in the order the page's own load() has: what is in a box, then
  // what its dials are, then where each stands in its mover's round, then who moves them before how far. Out of that order the small knobs take a value for a turn of the hand, and let go of it.
  const order = [/_part$/, /_(sw|sync)$/, /_(source|target)$/, /_at$/, /_by$/, /_amt$/, /^col\d_row\d$/, /./], rank = id => order.findIndex(kind => kind.test(id));
  const arrived = new Map(), alone = new Map();   // alone: how far a dial is moved, with nobody yet to move it
  let due = false;
  function settle() {
    due = false;
    for (const id of [...arrived.keys()]) if (id.endsWith("_by") && !arrived.has(id.slice(0, -3) + "_amt") && alone.has(id.slice(0, -3) + "_amt")) arrived.set(id.slice(0, -3) + "_amt", alone.get(id.slice(0, -3) + "_amt"));
    const words = [said, saidAt];   // a small knob says what it does when it is turned, and nobody has turned these
    const list = [...arrived].sort(([a], [b]) => rank(a) - rank(b)); arrived.clear();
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
    if (list.some(([id]) => rank(id) < 4)) refresh(); else { small.light(); redraw(); }
  }
  const lampOf = el => { const lamp = el.firstChild; let was = "", to = ""; return v => { to = Math.pow(unit(v), 0.7).toFixed(1); if (to !== was) Lab.inTurn(lamp, () => { if (to === was) return false; was = to; lamp.style.setProperty("--rk-lit", to); }); }; };
  const ins = boxes.map(b => b.into && lampOf(b.into)), outs = boxes.map(b => lampOf(b.out)), outLamp = lampOf(outJack), driftLamp = lampOf(driftJack);

  // lamps: how loud the four sounds and the output are, where the three movers are, and what goes into boxes 2 to 4. places: where every dial has been moved to.
  // sends: where each of the matrix's knobs is, with what a mover has done to it. felt: what each thing with a mover is
  // given by it, at its own place in the round: the dials, the matrix's knobs, its columns. song: whether the host plays, and its tempo (Capsule.h, live).
  function heard({ lamps, places, sends: sending, felt, song }, changed) {
    if (changed.includes("song") && song) {
      const played = songPlays, was = drumsBpm; [songPlays, drumsBpm] = [song[0] > 0.5, song[1]];
      pace(); if (was !== drumsBpm) lengths(); if (played !== songPlays) redraw();
    }
    if (!lamps || !places || !felt || !changed.some(name => name !== "song")) return;
    const levels = lamps.slice(0, 5), movers = lamps.slice(5, 8);
    live = { levels, movers, sends: sending, places: [1, 1, 1, 1, ...places], turned: FOUR.map(k => { const a = c[`col${k + 1}_source`].getScaledValue(); return a < 4 ? levels[a] : felt[40 + k]; }) };
    boxes.forEach((b, k) => { outs[k](k < 4 ? levels[k] : now(k).rests ? movers[k - 4] : 0.5 + 0.5 * movers[k - 4]); ins[k]?.(lamps[7 + k]); });
    outLamp(levels[4]);
    const loud = levels[4] > 0 ? Math.pow(10, (levels[4] - 1) * 42 / 20) : 0; meter.hit([loud, loud]);
    // The matrix's bars ease to where they are going, a step each time they are shown, and the plugin says nothing more once nothing changes: so a few more.
    if (!easing) setTimeout(ease, 34); easing = 9;
    grid.show({ turned: live.turned, places: live.places, silent: false }); if (changed.includes("felt")) glow(felt); driftLamp(0.5 + 0.5 * movers[2]);
    if (sending && changed.includes("sends")) sends.forEach((one, k) => { if (small.moves(one)) slotsOf[one].to(sending[k]); });
    if (changed.includes("lamps") || changed.includes("sends")) redraw();
  }
  let easing = 0;
  function ease() { if (--easing <= 0) return void (easing = 0); grid.show({ turned: live.turned, places: live.places, silent: false }); setTimeout(ease, 34); }
  addEventListener("DOMContentLoaded", () => {
    if (!window.plugin) return;
    for (const id of window.plugin.parameters) window.plugin.link(id, { getNormalisedValue: c[id].getNormalisedValue, valueChangedEvent: c[id].valueChangedEvent,
      setNormalisedValue(value) { arrived.set(id, value); if (!due) { due = true; requestAnimationFrame(settle); } } });
    window.plugin.onLive(heard);
  });

  // On Linux: each box's picture and the shadows of the dials on it, drawn once at the size they are seen at, and again only for another part or another size.
  if (document.documentElement.classList.contains("lab-light")) {
    const panes = [...document.querySelectorAll(".pane")].map(el => {
      const style = getComputedStyle(el), file = style.backgroundImage.match(/^url\("([^"]+)"\)$/)?.[1], wide = parseFloat(style.backgroundSize) || 1400, places = style.backgroundPosition.split(" "), colour = style.backgroundColor, under = document.createElement("canvas"), img = file && new Image();
      under.className = "laid-under";
      return { el, file, wide, places, colour, under, img };
    });
    // A canvas is 300 by 150 until something is drawn on it.
    const seenOnce = picture => picture.width !== 300 || picture.height !== 150;
    const lay = ({ el, wide, places, colour, under, img }, shadows = true) => {
      const seen = el.getBoundingClientRect(), dots = window.devicePixelRatio || 1;
      if (!seen.width) return;
      under.width = Math.round(seen.width * dots); under.height = Math.round(seen.height * dots);
      const g = under.getContext("2d"), by = under.width / el.offsetWidth;
      g.imageSmoothingQuality = "high";
      if (img) {
        const high = wide * img.naturalHeight / img.naturalWidth, [left, top] = places.map((at, n) => at.endsWith("%") ? parseFloat(at) / 100 * (n ? el.offsetHeight - high : el.offsetWidth - wide) : parseFloat(at));
        g.fillStyle = colour; g.fillRect(0, 0, under.width, under.height);
        for (let y = top > 0 ? top - high : top; y < el.offsetHeight; y += high) for (let x = left > 0 ? left - wide : left; x < el.offsetWidth; x += wide) g.drawImage(img, x * by, y * by, wide * by, high * by);
      }
      if (shadows) for (const part of el.querySelectorAll(".v-face")) {
        const picture = part.querySelector(":scope > .strip > canvas");
        if (!picture?.width || !part.offsetParent || part.closest(".rk-spare")) continue;
        const at = picture.getBoundingClientRect();
        for (const [x, y, blur, dark] of [[1, 2, 2, 0.55], [4, 7, 12, 0.4]]) {
          Object.assign(g, { shadowOffsetX: x * by, shadowOffsetY: y * by, shadowBlur: blur * by, shadowColor: `rgba(0,0,0,${dark})` });
          g.drawImage(picture, (at.left - seen.left) * dots, (at.top - seen.top) * dots, at.width * dots, at.height * dots);
        }
      }
    };
    // One box a frame, so nothing waits for all of them.
    const todo = new Set(); let laying = false;
    const next = () => { const [pane] = todo; if (!pane) return void (laying = false); todo.delete(pane); lay(pane); setTimeout(() => requestAnimationFrame(next), 20); };
    const again = some => { some.forEach(pane => todo.add(pane)); if (!laying) { laying = true; requestAnimationFrame(next); } };
    Promise.all(panes.map(({ img, file }) => img && new Promise(done => { img.onload = img.onerror = done; img.src = file; }))).then(() => {
      for (const pane of panes) { if (pane.img && !pane.img.naturalWidth) continue; pane.el.style.zIndex = 0; pane.el.prepend(pane.under); if (pane.img) pane.el.classList.add("laid"); lay(pane, false); }
      // The shadows are drawn once the dials' own pictures are in, a frame after the last.
      let tries = 0; const waits = () => { if ([...document.querySelectorAll(".pane .v-face > .strip > canvas")].every(picture => seenOnce(picture)) || ++tries > 40) again(panes); else setTimeout(waits, 100); };
      setTimeout(waits, 100);
    });
    let sized = 0; addEventListener("resize", () => { clearTimeout(sized); sized = setTimeout(() => again(panes), 200); });
    ALL.forEach(slot => c[id(slot, "part")].valueChangedEvent.addListener(() => setTimeout(() => again(panes.filter(({ el }) => el === boxes[slot].el)), 60)));
  }
}
