# Porta Warp

*A four-track preamp, tape and weather machine for guitar.* Audio Unit for Logic Pro, by Sebastian Blue.

![Porta Warp](docs/screenshot.png)

Porta Warp runs a guitar DI through a circuit-level model of a pushed 4-track cassette preamp. The rest of the chain is cassette tape, a bucket-brigade chorus, a lo-fi gated plate and a handful of deliberately strange processors. It was built chasing the plugged-straight-into-a-Portastudio guitar sound (Mk.gee), warm, warped bedroom-soul guitar (Junior Mesa), and the "Rube-Goldberg" spirit of Nudistort.

The centre artwork is generated live from the audio. It flows with your playing, warps harder with drive, shears with wow and flutter, and breaks into pixels as you turn the clock down.

## Install

Double-click **`install.command`**. It builds the plugin if needed, installs it to `~/Library/Audio/Plug-Ins/Components`, refreshes the Audio Unit cache and runs `auval`. Then restart Logic and look under **Audio Units → Sebastian Blue → Porta Warp**.

Building needs the Xcode Command Line Tools and CMake (`brew install cmake ninja`). JUCE 8.0.13 is downloaded automatically on first build.

## Signal chain

| Stage | What it models |
|---|---|
| **Input** | Pickup loading: Hi-Z DI, 424 MkI (50k ‖ 1.5 nF pulls the pickup resonance to ~2.2 kHz), or MkII (5.6k padded input, dark). **Drop** is a rotating-head pitch shifter whose window grows with the shift, band-limited to 11 kHz like a drop-tune pedal. **Ghost** tracks your pitch and adds a sine at an interval *before* the preamp, so it intermodulates in the clippers. |
| **Preamp** | Tascam 424 MkI channel from the service-manual schematic. Single 10 V rail, so about ±3.6 V of swing. Non-inverting µPC4570 stage with 0–40 dB trim, ~4 Hz coupling cap, Baxandall EQ (100 Hz / 10 kHz, ±10 dB, inverting), A-taper fader, then the inverting ×2.34 second stage and the +8.1 dB master stage. There are no diodes: all three clip points are op-amp rail clipping, done with 1st-order ADAA hard clippers at 4× oversampling. Asymmetric swing plus the AC coupling makes the operating point drift with playing, which gives the "elastic" feel. An auto-gain keeps clean settings at unity. |
| **Strange** | **Octa**: full-wave rectifier octave fuzz before stage 2. **Starve**: bias-starve dead zone, rail sag and blocking distortion (a coupling cap charging on peaks). **Clock**: sample-and-hold with no anti-aliasing, 48 kHz → 1 kHz; **Lock** snaps the clock to the nearest note. **µ-crush**: a G.711 µ-law compander with 12 → 3-bit quantisation between compress and expand. |
| **Tape** | dbx II encode → record EQ → record-path LPF → Jiles-Atherton hysteresis (RK4, normalised ChowTape parameterisation) → transport → head losses → hiss → playback EQ → dbx II decode. Three speeds (15/16, 1⅞, 3¾ ips) set the record EQ, HF limit, head bump and hiss. Wow and flutter use capstan, pinch-roller and reel frequencies derived from tape speed, plus integrated Ornstein-Uhlenbeck drift; at 0 they sit at the deck's ~0.06 % WRMS spec. **Age** adds under-bias, dropouts modelled as spacing loss, modulation noise and print-through echoes. dbx doubles every tape error, so the deck breathes. |
| **Mod** | Bucket-brigade chorus. **CE-2**: 1024 stages, ~9.5 ms centre, triangle LFO, +15 dB pre-emphasis around a 3rd-order anti-alias filter. **CE-1 chorus**: 512 stages, dry ± wet stereo. **CE-1 vibrato**: sine LFO 3–11 Hz, fully wet. BBD nonlinearity after Raffel & Smith, plus a noise floor. |
| **Stutter** | Always-recording micro-looper. Play hard and it grabs and repeats the current slice; ease off and the live signal returns. |
| **Room** | Dattorro plate scaled from its 29.76 kHz design rate, with the tank truncated to 16 bits for early-digital grain. **Gate** gives the Townhouse-style gated room: compress the reverb hard, then gate it from the dry signal with a hold and a fast chop. |

## Presets

Porta Jag · 12-Bit Childhood · Bakersfield Fuzz · Bossa Chorus · Ghost Organ · Velcro Starve · Stutter Tape · Warped Baritone · Clean DI

## Development

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPORTAWARP_TESTS=ON
cmake --build build
./build/RenderTest /tmp            # renders every preset to WAV, prints peak / RMS / NaN / CPU
./build/RenderTest /tmp shot 0     # snapshots the editor to PNG
```

## References

- Tascam 424 MkI / MkII service manuals; 424 MkIII owner's manual (specs)
- J. Chowdhury, "Real-time Physical Modelling for Analog Tape Machines", DAFx-19, and the ChowTape source
- M. Holters & J. Parker, "A Combined Model for a Bucket Brigade Device and its Input and Output Filters", DAFx-18
- C. Raffel & J. O. Smith, "Practical Modeling of Bucket-Brigade Device Circuits", DAFx-10
- J. Dattorro, "Effect Design Part 1: Reverberator and Other Filters", J. AES 1997
- Bilbao, Esqueda, Parker & Välimäki, "Antiderivative Antialiasing for Memoryless Nonlinearities", IEEE SPL 2017
- ElectroSmash Boss CE-2 analysis; dbx 122/124 manual; Chase Bliss MOOD MkII manual; DigiTech Drop manual

Porta Warp is an independent project. It is not affiliated with or endorsed by TASCAM/TEAC, Boss/Roland, dbx, Nudist Audio, or any artist named here. Product names are used only to describe what was studied.
