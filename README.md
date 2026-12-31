# Rack

A small instrument to build and play. Sounds, effects and movement sit in six boxes and are wired together through a 4 x 4 matrix, in time with your DAW. By Rumination Lab.

**Not released yet.** So far the plugin is one patch: a plucked voice played by a riff, into a reverb (Wash), a filter that sings (Whalesong) and an echo, with an envelope to move things. The rest of the parts, and swapping them, come next.

- The page it is made from, with every part: [source/capsules/rack/sketch/rack.html](source/capsules/rack/sketch/rack.html). Download the repo and open it in Chrome.
- The sound: [source/capsules/rack/Rack.h](source/capsules/rack/Rack.h). `tools/rack/check.mjs` plays the page and the plugin and compares them.
- Building it on a Mac: `scripts/build-local.sh`. On Linux: [docs/LINUX.md](docs/LINUX.md).

Made with [open-starter](https://github.com/thegdyne/open-starter), whose library has the sound parts. The voice's engine is Emilie Gillet's, under the MIT licence ([README](source/library/rumination-lab/sound/synth-voice/README.md)).
