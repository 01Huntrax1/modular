# Third-party credits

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

## Valley Plateau (ThirdParty/valley)
Quelle: https://github.com/ValleyAudio/ValleyRackFree (Commit 86f02e43), GPL-3.0-or-later, (c) Dale Johnson.
Unveraendert uebernommen (nur DSP, keine Grafik).

## Befaco
Even VCO, Rampage, A x B + C, Mixer, Slew Limiter und Dual Attenuverter sind nach https://github.com/VCVRack/Befaco
(GPL-3.0-or-later) in Source/Engine/DeviceVcvOpen.cpp neu geschrieben. Keine Grafik uebernommen.

## Surge XT
Quelle: https://github.com/surge-synthesizer/surge (Submodul ThirdParty/surge), GPL-3.0-or-later, (c) Surge Synth Team.
Original-Engine fuer die Module der Kategorie "Surge XT" samt einigen Wavetables; die Frontplatten sind eigene.
Die Module entsprechen denen aus https://github.com/surge-synthesizer/surge-rack.
cmake/Surge.cmake aendert beim Konfigurieren wenige Zeilen im Submodul (zweiter juce_dsp-Alias, CLAP,
Konsolenmeldung, Tabellengrenze im BBD-Modell). Surge bringt weitere Bibliotheken unter eigenen Lizenzen mit
(siehe deren Verzeichnisse).
