// Where the racks and his init are kept in the plugin: a file the plugin reads as the window opens, and writes when one is saved.
// { slots, init }, as the page keeps them in a browser. And whether a rack is being loaded: every setting comes with it, so the plugin moves nothing else meanwhile.
window.rackStore = {
  get() { try { return JSON.parse(window.__JUCE__?.initialisationData.kept?.[0] || "{}") ?? {}; } catch { return {}; } },
  set({ slots, init }) { if (!window.plugin) return false; window.plugin.keep(JSON.stringify({ slots, init })); return true; }
};
window.rackLoads = on => window.plugin?.tell("loading", on ? 1 : 0);
