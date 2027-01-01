# Rack

A small instrument to build and play. Sounds, effects and movement sit in six boxes and are wired together through a 4 x 4 matrix, in time with your DAW. By Rumination Lab.

**Not released yet.** The plugin has every part of the page and the same panel: four sound boxes (Complex, Tones, Voice, Input, and the effects Wash, Spring, Whalesong, Grains, Echo, Heat), two boxes for movement (LFO, Envelope, Drift, Follower, Melody), a Drift that is always there beside the matrix, the matrix with every target, a small knob beside every dial and every knob of the matrix, each thing one mover moves at its own place in its cycle, a Reset for each box and one for what moves it, and four racks to save. The song and tempo are your DAW's.

- The page it is made from, with every part: [source/capsules/rack/sketch/rack.html](source/capsules/rack/sketch/rack.html). Download the repo and open it in Chrome.
- The sound: [source/capsules/rack/Rack.h](source/capsules/rack/Rack.h). `tools/rack/check.mjs` plays the page and the plugin and compares them. The panel and the list of parts are written from the page by `tools/rack/parts.mjs`.
- What it takes of a processor: `tools/rack/load.sh` builds a small program that measures the sound on any machine, and `scripts/weight.sh` weighs the panel.
- Building it on a Mac: `scripts/build-local.sh`. On Linux: [docs/LINUX.md](docs/LINUX.md).

Made with [open-starter](https://github.com/thegdyne/open-starter), whose library has the sound parts. The voice's engine is Emilie Gillet's, under the MIT licence ([README](source/library/rumination-lab/sound/synth-voice/README.md)).
