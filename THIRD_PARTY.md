# Third-party credits

The module algorithms in `Source/Engine/CardinalModules.cpp` (SEQ3, Random, Quantizer, Octave,
Switch 4:1 / 1:4, Pulses, Logic, Compare, Mutes, 8vert, VCA 2, Crossfade, Host Time/CC/Gate)
are ported from, or modelled after:

- **VCV Fundamental** (https://github.com/VCVRack/Fundamental), GPL-3.0-or-later, © 2016-2023 VCV
- **Cardinal** (https://github.com/DISTRHO/Cardinal), GPL-3.0-or-later

Only algorithms were ported. No Rack/Cardinal artwork (SVG panels, component library) is
included; all graphics are drawn in code.

Because of these ports this project is licensed GPL-3.0-or-later (see `LICENSE`).
JUCE is used under AGPLv3 (or a commercial licence).

## Mutable DSP (Macro/Digital Oscillator, Resonator, Texture Synth, Modal Synth, Meta Modulator)

`Source/Engine/MutableModules.cpp` wraps DSP code from Emilie Gillet's Eurorack firmware
(https://github.com/pichenettes/eurorack and `stmlib`, as forked at https://github.com/VCVRack/pichenettes-eurorack),
vendored unchanged under `ThirdParty/mutable/` (MIT licence, "Copyright 2012-2020 Emilie Gillet", see the file headers,
`ThirdParty/mutable/LICENSE-stmlib` and `ThirdParty/mutable/README-eurorack.md`). Only the hardware-specific files
(drivers, UI, settings, bootloaders, Python table generators) were left out.

The parameter wiring follows the "Audible Instruments" Rack plugin by VCV
(https://github.com/VCVRack/AudibleInstruments, GPL-3.0-or-later, (c) 2016-2020 Andrew Belt and contributors),
re-written for this engine. Panel graphics of that plugin are not used; all panels are drawn in code.

Local change: `plaits/dsp/engine/chord_engine.cc` (`ChordEngine::Reset`) no longer reads past the end of the chord
table (undefined behaviour in the original that crashes with `-O2`); the extra voice still plays the root.

"Mutable Instruments" is a registered trademark of its owner. As requested by the author's guidelines for derivative
works, the modules carry generic names here.
