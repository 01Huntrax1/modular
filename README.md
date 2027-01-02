# Modular Synth Plugin

Ein virtueller modularer Synthesizer als Plugin (VST3, AU auf macOS, Standalone), gebaut mit [JUCE](https://juce.com) 8 und C++17.
Module werden im Editor per Drag-and-Drop mit Kabeln verbunden.

## Module

| Kategorie | Module |
|---|---|
| Sources | MIDI to CV, Audio In, Macros (Host-Automation) |
| Output | Stereo-Ausgang mit Soft-Clip |

Alle weiteren Module stehen in den Abschnitten unten. Die einfachen Grundmodule (VCO, LFO, VCF, ADSR, VCA,
Mixer, Delay, Reverb usw.) werden nicht mehr angeboten; alte Patches, die sie enthalten, laden weiterhin.

## Bedienung

* **Kabel:** von einer Buchse (rot = Ausgang, blau = Eingang) zur Gegenseite ziehen. Ein Kabel an einem Eingang aufnehmen und woanders absetzen steckt es um.
* **Kabel loeschen:** anklicken und Entf druecken, oder Rechtsklick auf das Kabel.
* **Module:** `+ Modul` oder Rechtsklick auf die Flaeche. Rechtsklick auf ein Modul: loeschen oder Parameter zuruecksetzen. Verschieben an der Kopfzeile.
* **Regler:** mit links ziehen, Doppelklick = Standardwert, Alt+Klick = Wert eingeben.
* **Ansicht:** Mausrad scrollt (Shift: seitlich, Strg: Zoom), Mausrad gedrückt ziehen verschiebt. Umstellbar unter "Optionen" (unten rechts).
* **Sampler:** Audiodateien (WAV, AIFF, FLAC, OGG) aufs Modul ziehen oder Rechtsklick → "Sample laden...".
* **Patches:** Presets im Dropdown, `Speichern...` / `Laden...` als `.modpatch` (JSON). Der Patch wird auch im DAW-Projekt gespeichert.
* **Host-Automation:** 8 Makro-Parameter, im Patch ueber das Modul "Macros (Host)" als CV nutzbar.

## Signalkonventionen

* Audio/CV sind Float-Signale mit Audiorate. Audio liegt ca. bei -1..+1.
* Pitch: 1 V/Oktave, 0 V = C4.
* Gate/Trigger: 0 oder 1.
* Mehrere Kabel auf einem Eingang werden summiert. Unverbundene Eingaenge liefern ihren Default (VCA-CV: 1).
* Rueckkopplungen sind erlaubt und haben 1 Block (64 Samples) Latenz.
* Der Patch ist monophon (letzte Taste hat Vorrang).

## Bauen

Voraussetzungen: CMake >= 3.22, C++17-Compiler. Unter Linux zusaetzlich:

```
sudo apt install libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev \
                 libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev
```

```
# Es entstehen zwei Plugins: "Modular Synth" (Instrument) und "Modular FX" (Effekt mit Audioeingang).
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
# Tipp: mit installiertem ccache oder sccache sind wiederholte Builds viel schneller
ctest --test-dir build        # Engine-Tests
```

JUCE wird automatisch per FetchContent geladen (Tag `MODULAR_JUCE_TAG`, Standard 8.0.15). Mit `-DMODULAR_JUCE_DIR=/pfad/zu/JUCE` kann ein lokaler Checkout verwendet werden.
Die Binaries liegen unter `build/ModularSynth_artefacts/Release/`.

## Aufbau

```
Source/Engine   Modul-System, Patch-Graph, DSP-Module, Presets (ohne GUI, getestet)
Source/Plugin   AudioProcessor (MIDI, Host-Transport, State)
Source/UI       Editor, Patch-Flaeche mit Kabeln, Modul-Komponenten
Tests           Headless-Tests der Engine
```

Ein neues Modul besteht aus einer Klasse, die von `mod::Module` erbt (Ports und Parameter im Konstruktor, DSP in `process`), und einem Eintrag in der jeweiligen `register...Modules`-Funktion.

## Lizenz

JUCE steht unter AGPLv3 oder einer kommerziellen Lizenz; das gilt auch fuer gebaute Plugins.

**West Coast** (inspired by the Buchla 200 series, own implementations): Complex Osc (principal + modulation
oscillator, FM/AM, timbre wavefolder), Lowpass Gate (vactrol model, Combo/Lowpass/VCA, Ping input),
Function Gen (4 channels, rise/fall/curve, loop, EOC; unpatched trigger inputs follow the previous channel's EOC),
Uncertainty (noise, stepped, smooth, fluctuating random) and Seq Voltage (8 stages with Skip/Stop, Start input).
The wavefolder is not oversampled, so high timbre settings alias.

**System 100 / 55 / 2500** (classic multi-module systems, own implementations; modules carry the original module
numbers and the HP widths, knobs, switches and jacks listed in the original manuals; manufacturer names are not used.
Panels are drawn in code from the control lists, not traced from photos; LEDs are not drawn, sliders appear as knobs):
- *System 100*: 112 Dual VCO (16 HP), 121 Dual Filter, 130 Dual VCA, 140 Dual Envelope / LFO, 150 Ring Mod / Noise /
  S&H / LFO, 172 Phase Shifter / Delay (all 16 HP), 182 Sequencer (2 x 8 steps, parallel / series), 297 Dual Portamento
  with CV mixer, 174 Parametric EQ (16 HP), 305 EQ / Mixer / Output (24 HP), 110 VCO/VCF/VCA, 131 Output Mixer, 132 Mixer / Voltage Processor,
  165 Dual Portamento, 173 Quad Gate / Multiple (16 HP each).
- *System 55*: 921 Oscillator (14 HP), 904A Low Pass, 904B High Pass, 902 VCA, 911 Envelope, 911A Trigger Delay,
  992 Control Voltages (8 HP each), 903A Noise (4 HP), 914 Fixed Filter Bank (28 HP, 12 bands), CP3A-M Mixer (14 HP), 921A Driver, 921B Oscillator,
  923 Filters / Noise, 962 Sequential Switch, 995 Attenuators, CP3A-O Controller (8 HP each), 961 Interface and CP35
  (21 HP), 960 Sequential Controller (56 HP).
- *System 2500*: 1004 VCO, 1003 Envelope, 1005 Modulator Amplifier, 1006 Filter / Amplifier (16 HP each),
  1027 Sequencer (32 HP), 1033 Delayed Envelope, 1036 Sample & Hold / Random, 1047 Filter / Resonator (16 HP each),
  1050 Mix-Sequencer (24 HP). The matrix switchboard is not included (use patch cables). Preset: "System 55 Bass".
  Notes: the S-Trig inputs accept normal gates; the 1005 is a simplified interpretation.

*Additional modules* (own names and graphics): Polivox VCO / VCO II / VCF / VCF II, MIDI-CV A / B / C, Kick Voice,
Kick Groove, Kick Performer, Distortion Matrix, Stereo Multi FX, DSP Space, Dual Function Generator, FM Donut,
FM Donut III, Piston Table, Tidal Modulator, Dual Multimode Filter, Complex Waveform 259, Complex Waveform 261,
Suitcase Synth, Dual Filter Mono, Studio 15, Azure Duo (the last four are 79-80 HP wide).

*Further studio modules*: Mini Oscillator / VCA / Mixer / Filter, Starve Filter, EG-20 dual envelope, Keyboard Interface,
Frequency Shifter, Signal Processor 20, VCF-20 dual filter, VCO-20 dual oscillator, 12 Stage Phaser, Dual Oscillator 1023,
Triple Peak Filter and a Sampler (record, load/save/export audio files; the sample is stored inside the patch,
max. 2^20 frames, about 21 s at 48 kHz, 16 bit).

**Semi-Modular** (60 HP / 3U panels of 900 x 380 px with the same control sizes as the rest of the rack; own code and
panels, names deliberately altered because the originals are trademarks): *Mama-32* (mono synth with 16-step
sequencer, patch bay), *DFM Drummer* (percussion synth, 8-step pitch/velocity sequencer, VCO FM and sync),
*Subharmonix* (two VCOs with two subharmonics each, two 4-step sequencers, four rhythm dividers), *Spectravoice*
(10-band vocoder / filter bank) and *Labyrinx* (VCO and mod VCO, ring mod, noise, wave folder, filter and two generative 8-bit shift-register sequencers).
Presets: "Mama-32 Sequence", "DFM Drummer Groove", "Subharmonix Polyrhythm", "Labyrinx Generative",
"Spectravoice Filter Bank". Sliders of the originals are drawn as knobs; the semi-modular patch bays are reduced to
the most useful jacks.

Not ported: polyphonic modules, wavetable VCO/LFO.

## License

GPL-3.0-or-later (see `LICENSE`, `THIRD_PARTY.md`), because the Mutable-style parameter wiring follows the
Audible Instruments plugin. JUCE is used under AGPLv3 or a commercial licence. No Rack artwork is included.

## Rack and module browser

**Gehäuse bauen:** Knopf "Rack..." oder Rechtsklick auf das Rack: Reihen mit 1U, 3U oder 5U anbauen, einfuegen,
in der Hoehe aendern oder entfernen und die Breite festlegen (automatisch, 84 bis 208 HP). Ein Modul passt nur in
eine Reihe seiner Hoehe; fehlt eine, wird sie angebaut. System 55 ist 5U hoch, die "1U Tiles" (Multiple,
Attenuverter, Noise/S&H, Mixer) sind 1U, alle anderen 3U. Das Gehaeuse wird im Patch mitgespeichert.

The editor follows Cardinal's Rack workflow (own implementation, no Rack artwork): double-click an empty rack
spot or use "+ Modul" to open the module browser (search, category filter, favourites, live panel previews;
Enter adds the first hit, Esc closes). Ctrl/Cmd + mouse wheel or the +/- buttons zoom the rack, the middle mouse
button pans, right-click on a module offers Duplicate / Reset / Delete. Favourites are stored in
`<user app data>/ModularSynth/favourites.txt`.

## Semi-Modular Synth (Neutron-style)

`Semi-Modular Synth` (Sources) is a self-contained semi-modular desktop synth with its own panel design:
2 VCOs (tri/saw/pulse morph, PWM, hard sync, glide), mixer with noise and external input, multimode
12 dB filter (LP-BP-HP morph, drive, env/LFO/keytracking), two ADSR envelopes, LFO (5 shapes), analog-style delay,
and a patch bay (9 inputs, 11 outputs). Unpatched inputs use the internal routing (MIDI to pitch/gate,
Env 2 to VCA); a cable overrides it. "Neutron" is a trademark of its owner and is only used descriptively;
the panel is an original design. Modules can now describe a free panel layout (`Module::customPanel()`).

## Studio modules

**Twin Out** (second output module, stereo or dual level), **Twin VCA** (offset, x4 gain, log/linear, mix),
**Dual Oscillator 258** (two oscillators, sine to square / saw) and **NW1 Wavetable** (32 generated tables of
64 waves, travel modes, one recordable user table stored in the patch). Panels and DSP are own implementations.

## Cream, black and silver modules
Control layout and colour scheme follow picture references; names, graphics and DSP are our own.
**Omikro Dual VCO**, **Alfa Envelopes** (two ADSRs plus MIDI: gate, mod wheel, two CVs with glide),
**Lambda Filter** (L2, H4, L8, H8, BP, notch, with VCA), **Theta LFO** (two LFOs, noise, sample & hold, clock),
**Delta Echo** (two delay lines), **Gamma Voice** (harmonic oscillator, filter, VCA), **Ypsilon LFO** (morphing LFO with VCA),
**Grand Station** (two filters, two envelopes, eight effects) and **Step Acid** (16 steps, 8 patterns, accent, slide).

Behaviour was aligned with published manuals and specifications where they could be read
(full manuals for the step sequencer and the dual filter terminal; specifications and reviews for the others).

- **Omikro**: OUT, GATE and SYNC belong to the audio interface (clean/sub mix, gate and pulse from the input).
  The VCOs are used through their own outputs.
- **Grand Station**: eight filter types per side (Mode 1/2; the four LEDs are bright for I-IV, dim for V-VIII),
  eight effects (Type), Fever 2 is the second effect parameter, routing Parallel / Stereo / Serial.
  A patched rise/fall CV turns the curve knob into the CV attenuverter.
- **Step Acid**: press Run. Keys write notes (hold while running to fill steps). Tempo, Swing, Pattern and Song
  are chosen with their button and changed with the big knob. 40 patterns, song of up to 16 slots
  (Song button, step arrows choose the slot, Length sets the number of slots). Save keeps edits, Clear discards
  unsaved edits, or erases a saved pattern (press again to restore). Copy, pick another pattern, Copy again.
  With an external clock the big knob under Tempo sets the PPQN.

## Mutable-style modules

**Poly MIDI Interface:** vier CV/Gate-Paare mit den Belegungen 1M (mono), 2P, 4P, 4M (Kanal 1-4) und 4T (Trigger, Noten 36-39). REC nimmt Noten als Schritte auf (START/STOP = Bindung, TAP = Pause), START/STOP spielt sie ab; ohne Schritte werden gehaltene Toene arpeggiert. TAP setzt das Tempo, solange der Host nicht laeuft.

`Macro Oscillator` (16 engines), `Digital Oscillator` (49 models), `Resonator`, `Modal Synth` (Sources),
`Texture Synth` (Effects) and `Meta Modulator` (Modulation) run the original Mutable DSP code (MIT, vendored in
`ThirdParty/mutable`) behind a sample-rate adapter (cores run at 32/48/96 kHz internally). All modules are monophonic
here, panels are original drawings and the modules carry generic names (see `THIRD_PARTY.md`).

## Bedienung
- Strg+Z / Strg+Y (oder die Knöpfe "Zurück"/"Vor"): rückgängig und wiederholen
- Doppelklick auf einen Regler: Standardwert; Rechtsklick: Wert eintippen
- Rechtsklick auf ein Modul: löschen, duplizieren, Regler zurücksetzen
- Kleine LEDs an den Ausgängen zeigen das Signal (grün positiv, rot negativ)

## Entwicklung
`ModularRender <ordner>` zeichnet jede Frontplatte als PNG; `ModularAudit [Modul-ID ...]` prüft alle Module auf wirkungslose Regler, ungültige Werte, hohe Pegel und Rechenzeit.
Treffer sind Hinweise, keine sicheren Fehler (z. B. wenn ein Regler nur mit bestimmter Verkabelung wirkt).

## Njohrr-Effekte (500er)

Kategorie "500er Njohrr": 39 Kassetten mit den Effekten aus dem eigenen Synth
[Njohrr](https://github.com/01Huntrax1/njhorr) (je 6 Regler, Mix, Betriebsart, CV fuer die ersten zwei Regler,
bei Delay und Modulationseffekten Takt-Sync, bei tonalen Typen Gate und V/Oct). Die Rechenkerne erzeugt
`tools/njo/transpile.py <njhorr> Source/Engine/Njo`. Nicht enthalten: Parametric EQ, Phase EQ, Table EQ
(brauchen die Band-/Tabellen-Editoren), eigene Impulsantworten und die vier FX-EX-Zusatzregler.

## Njohrr-Klangerzeuger (Eurorack)

Kategorie "Njohrr Oszillatoren": Wavetable, Granular, Spectral (diese drei laden WAV-Dateien), Wave Terrain, AJ Poly, JP Wave, Additive,
Swarm, Bagpipe und Kick, jeweils mit V/Oct, Gate, Stereo-Ausgang und CV fuer die ersten beiden Regler
(`tools/njo/transpile.py <njhorr> Source/Engine/Njo src`).

## Njohrr-Modulation (Eurorack)

Kategorie "Njohrr Modulation", dem Verhalten in Njohrr nachempfunden und in C++ neu geschrieben:

- **NJ LFO**: sechs Wellen, Free/Trig/Env, Tempo-Sync, Key Follow, Delay, Rise, Smooth, Skew, Steps, Jitter.
- **NJ Envelope**: DAHDSR mit Kurven je Abschnitt, Loop, Velocity und Key-Time-Scaling.
- **NJ Step Sequencer**: 16 Schritte mit eigener Form, Sync oder Song-Position, vier Richtungen, Glide, Clock-Eingang.
- **NJ Arpeggiator**: Up, Down, Up/Down, Random, As Played; 1 bis 4 Oktaven, Latch; Noten per MIDI oder V/Oct und Gate.

Nicht uebernommen: gezeichnete und Wavetable-LFO-Formen.

## Njohrr-Sequencer (Eurorack)

Kategorie "Njohrr Sequencer": NJ 303, Euclid, Melodic, Generative, Galton, Bounce, Cellular, Plinko, Hanenbow und Luminaria.
Der Rechenkern ist aus dem Original uebertragen (`tools/njo/transpile.py <njhorr> Source/Engine/Njo seq`). Jedes Modul hat
vier Stimmen (V/Oct, Gate, Velocity), Clock, Reset, V/Oct und Gate. Bei "Auto" spielt es ohne Tasten auf dem Root-Regler.

Einschraenkungen: 303 und Melodic zeigen 16 Schritte; Morse-Text, der Inspirator und die Zeichen-Editoren fuer Plinko und
Hanenbow fehlen (Plinko hat dafuer fuenf feste Bretter).


## Sweep-Kassetten (500er)

Die Teile des Sweep-Pults einzeln, Kategorie "500er":

- **500 Sweep-Preamp**: Mic/Line Gain, Trim, Ausgang, drei Saettigungen, Quality, Rauschen, Alterung.
- **500 Sweep-EQ**: HI MID und LO MID parametrisch, Kuhschwaenze 12 kHz und 80 Hz, Gain x2, Freq x2, Low Cut.
- **500 Sweep-Summe**: drei Stereo-Eingaenge mit Fadern, Summen-Fader, Saettigung, Dry/Mix.

## Studio-Outboard und MG-12

Kategorie "Studio Outboard" (volle Rackbreite):

- **PASS-Q 1650**: passiver Mastering-EQ, je Kanal LF/MF/HF getrennt absenken und anheben mit je 12 Frequenzen, HF-Q, Output +-10 dB.
- **HG-Q**: Stereo-Roehren-EQ mit drei Baendern, Boost, Cut, Saettigung im Boost, Parallel, getrennten Frequenzen, M/S, 2X, HPF.
- **HG-2**: Saettigung mit Pentode, Triode, paralleler Saettigung (Low/Flat/High, Alt Tube) und Air.

Kategorie "500er MG-Pult": Mono-Kanal, Stereo-Kanal, Effekt (24 Programme) und Summe. Die Busausgaenge der Kanaele
(Stereo, Gruppe, AUX, FX) werden auf die Eingaenge von Summe und Effekt gepatcht; mehrere Kabel werden addiert.

Kategorie "500er Pult 32x8": das Mischpult als Kassetten (Preamp, EQ, Aux-Sends, Fader und Routing, Subgruppen-Paar,
Aux-Master, Returns, Master). Kanal: Preamp > EQ > Fader; Busse werden durch mehrere Kabel in dieselbe Buchse addiert.

Weitere Kompaktpulte als Kassetten (Kategorien "500er BX-800", "500er 1642-VLZ", "500er CMS 600"): BX-800 mit zwei
Kanaelen je Kassette und Summe; 1642-VLZ mit Mono-, Stereo-Kanal, Gruppen/Aux und Summe; CMS 600 mit Mic-, Stereo-Kanal,
Dual FX (je 24 Programme) und Summe mit 9-Band-EQ. Beim BX-800 sind die Eckfrequenzen und Regelbereiche angenommen.

Eckwerte stammen aus Handbuechern und Produktangaben, der Klang ist eine Naeherung. Die HPF-Stufen und Q-Werte des HG-Q
sind angenommen, da keine Werte vorlagen.
