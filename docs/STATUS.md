# Status

## Implemented and covered by tests
- Six effects, serial reorder, per-module mix and on/off
- Drawable curves: add, move, delete (editor mouse handling is tested; bending is not)
- Sync, audio and MIDI triggering; sidechain detection
- Three-band targeting; flat recombination
- Oversampling Off/2x/4x/8x with latency reporting (Drive only)
- Global mix, bypass, state save/restore, undo/redo, A/B, user preset save/load
- Stress: 44.1-192 kHz, mono/stereo, blocks of 1-4096, random settings, NaN/Inf input

## Implemented, not covered by automated tests
Hz mode, phase, a looping or jumping transport, curve bending and shape toolbar buttons,
preset browser search/favourites/import/export, meters and analyser, resizing.

## Not done: Phase 1 caveats
- Never loaded in a real DAW. Only pluginval (Linux VST3) and the test runner.
- Never built on Windows or macOS. AU is configured but never built.
- Output is not limited. High drive, resonance or output gain can clip.
- A/B is not loudness matched. CPU figure is this instance's audio-thread load.
- No random-preset generator, preset audio preview or pattern library.

## Not implemented
- Phase 2: Granular, Spectral, Transient, Harmonic, Motion Generator, 8 bands, mod matrix, parallel routing, Morph
- Phase 3: sound detection, suggestions, text-to-preset, scenes, macros
- Later: the remaining effects (dynamics, gate, resonance, bit, space, flanger, phaser, chorus, pitch, reverb,
  noise, delay), envelope follower, step sequencer, random source, "Complex" trigger detection, LUFS,
  MIDI Learn, modulation recording, freeze, custom shortcuts, AAX (needs Avid's SDK and signing), installer
