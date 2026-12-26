# Architecture

    src/dsp/      Audio only. No parameters, no UI. Input is a plain EngineParams struct.
    src/state/    Parameter definitions, snapshots, presets.
    src/plugin/   AudioProcessor: host glue, bus layout, latency, undo, A/B.
    src/ui/       Editor. Talks to the processor through parameters and a small message-thread API.

## Signal flow

    input -> [6 modules in user order] -> global mix -> output gain -> bypass crossfade -> out
    input -> matching all-pass (only if a band split is active) -> latency delay -> dry path

Each module: optional 3-band Linkwitz-Riley split (selected bands go into the effect, the rest pass around it),
effect, module mix. Turning a module off ramps its mix to zero.

## Modulation
Each module owns one LFO reading a 2048-point table rendered from the drawn curve. Phase comes from the host
position (Sync), a free accumulator (Hz or stopped transport), or a one-shot restarted by audio or MIDI.

## Real-time rules
- All buffers are allocated in `prepare`. The tests count heap allocations inside `processBlock`.
- No locks on the audio thread. Parameters, curve tables, module order and meters are atomics.
  A curve edited mid-block may be half old and half new for that one block.
- Latency only depends on the oversampling setting. A change is reported to the host from the message thread.
- 32-bit float signal path with 64-bit filter state.

## Adding an effect
1. Add a processor to `dsp/Effects.h` and an id to `ModuleId`.
2. Add it to `Engine::processModule`, its parameters to `state/Params.cpp` and its knobs to `ModulePanel`.
3. The packed module order (3 bits per slot), the 6-column chain row and the colour list assume six modules.
   Rework those, and add a state migration, before going past eight.

## Planned next
A modulation matrix needs sources and destinations to be separate from modules. That refactor comes first in
Phase 2, before the eight-band engine, Granular, Spectral and the Morph chains.
