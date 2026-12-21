# Porta Warp

*A four-track preamp, tape and weather machine for guitar.* Audio Unit for Logic Pro, by Sebastian Blue.

![Porta Warp](docs/screenshot.png)

Porta Warp runs a guitar DI through a circuit-level model of a pushed 4-track cassette preamp. The rest of the chain is cassette tape, a bucket-brigade chorus, a lo-fi gated plate and a handful of deliberately strange processors. It was built chasing the plugged-straight-into-a-Portastudio guitar sound (Mk.gee), warm, warped bedroom-soul guitar (Junior Mesa), and the "Rube-Goldberg" spirit of Nudistort.

The centre artwork is generated live from the audio. It flows with your playing, warps harder with drive, shears with wow and flutter, and breaks into pixels as you turn the clock down.

**Download (prebuilt, no compiler needed):** https://sebastianblue.github.io/bluedistort/ · **Build study** (research, tests, pictures): https://sebastianblue.github.io/bluedistort/build-study.html

This repo builds three Audio Units:

- **Porta Warp**: the four-track machine described below, with the Weather layer and a Blue Room card built in.
- **Blue Room**: the grain partner on its own, for any track.
- **Buffering**: a perceptual codec running over a bad network, in a 1995 desktop window ([below](#buffering)).

## Install

Double-click **`install.command`**. It builds all three plugins if needed, installs them to `~/Library/Audio/Plug-Ins/Components`, refreshes the Audio Unit cache and runs `auval` on each. Then restart Logic and look under **Audio Units → Sebastian Blue → Porta Warp / Blue Room / Buffering**.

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

## The Weather

Seven controls that change the deck's physical condition, not its effects. **Battery**: the adapter is dying, so preamp rails sag with 120 Hz ripple and the motor drags on loud passages. **Snag**: the pinch roller slips, the tape stalls and lurches. **Palimpsest**: a half-erased take from about seven seconds back. **Side B**: the other side leaks through backwards. **Bounce**: zero to four extra tape generations, each through a line amp. **Send loop**: the effect send patched into its own input (225 ms, band-limited, soft-clipped). **Weather**: a Lorenz attractor slowly moving wow, oxide wear, battery, snags and clock together.

## Blue Room

A port of Sebastian Blue's Music 220A project [Blue Room, Live](https://ccrma.stanford.edu/~seb/220a/fp/live.html). An onset detector (spectral flux, mean + 1.15σ over 43 frames) cuts what you play into note-sized grains and sorts them into 12 pitch classes. An improvising "mind" then chooses to **hold** a note as a cloud, **shatter** attacks, **retrace** your playing, **echo** a phrase, **answer** with something old, or **lay out**. Grains wear with every reuse: duller, wobblier, hissier, with dropouts. They go through a noise-impulse room, an octave-up shimmer room and an occasional octave-down ghost. The damage row (stutter, backwards, drunk, dive, crush, ring) and its six presets (Clean, Church, Bad radio, Tape eater, Seasick, Gun) use the original's values. Inside Porta Warp it can listen to the deck or the strings. Open it with "the blue room ↗" above the print.

## Presets

Porta Jag · 12-Bit Childhood · Bakersfield Fuzz · Bossa Chorus · Ghost Organ · Velcro Starve · Stutter Tape · Warped Baritone · Dying Battery · Palimpsest · Snagged C90 · Fourth Generation · Storm Front · Feedback Hymn · Blue Room · Tape Eater · Seasick Splices · Clean DI. All are level-matched to within about 1 dB RMS.

## Buffering

![Buffering](docs/buffering.png)

A codec-artifact effect, built from how transform encoders actually work. The window is a 1995 desktop, so the meters show what the codec is doing:

- **The codec.** Sine-windowed MDCT with 50% overlap (perfect reconstruction checked to −135 dB), Bark-band energies, a spreading function and a masking threshold per band. A bit-rate loop raises one global step size until each frame fits its bit budget, like an MP3 encoder's inner loop. The quantizer has a dead zone, so quiet bins drop out and leave the swirling "birdie" holes. The encoder lowpass follows the bit rate (about 16 kHz at 128 kbps, 4 kHz at 8 kbps).
- **Loss** sets the bit rate, from 320 kbps down to 6 kbps. **Speed** sets the frame size, 2048 down to 128 samples: slow smears, fast garbles. **Weighting** decides whether the highs or the lows go first.
- **Mode.** Standard plays what the codec keeps. Inverse plays only what it threw away. Jitter rotates each coefficient into its neighbour by a slowly wandering angle, like a drifting clock.
- **Network.** A Gilbert–Elliott two-state channel decides every ~20 ms packet. **Burst** sets how long the bad patches last. A lost packet can **Drop** (silence), **Repeat** (the same frame again, which buzzes) or **Conceal** (the last frame fades out with scrambled signs). **Freeze** holds the spectrum as a drone.
- **Room** is a small FDN placed before the codec, so its tail breaks up too.
- Latency is two frames (5 to 85 ms at 48 kHz, depending on Speed) and is reported to Logic. At a 32-sample buffer, the worst single callback uses 19% of its deadline.

Presets: Clean Line · 128 kbps · 56k Modem · Voicemail · Video Call Freeze · Bad Wi-Fi · Inverse Ghost · Jitter Water · Slow Smear · Dark Stream · Ringtone 1999 · Room Upload · Half Here. To find them, use **Go** on the taskbar, **File**, the Presets icon, or **< Back / Next >**.

## Development

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPORTAWARP_TESTS=ON
cmake --build build
./build/RenderTest /tmp            # renders every preset to WAV, prints peak / RMS / NaN / CPU
./build/RenderTest /tmp shot 0     # snapshots the editor to PNG (add `weather` or `blue` to open a card)
./build/RenderTest /tmp blue 14    # 30 s at 128-sample blocks: prints every Blue Room decision, grains/s, CPU
./build/RenderTest /tmp demo       # every preset on one phrase, 6.5 s each
./build/BufferingTest /tmp null     # MDCT round trip and Loss-0 residue for every frame size
./build/BufferingTest /tmp presets  # renders every Buffering preset, prints level / NaN / CPU / kbps / packets
./build/BufferingTest /tmp rt       # worst callback vs deadline at 32/64/128-sample buffers
./build/BufferingTest /tmp shot 4   # snapshots the Buffering window
```

## References

- Tascam 424 MkI / MkII service manuals; 424 MkIII owner's manual (specs)
- J. Chowdhury, "Real-time Physical Modelling for Analog Tape Machines", DAFx-19, and the ChowTape source
- M. Holters & J. Parker, "A Combined Model for a Bucket Brigade Device and its Input and Output Filters", DAFx-18
- C. Raffel & J. O. Smith, "Practical Modeling of Bucket-Brigade Device Circuits", DAFx-10
- J. Dattorro, "Effect Design Part 1: Reverberator and Other Filters", J. AES 1997
- Bilbao, Esqueda, Parker & Välimäki, "Antiderivative Antialiasing for Memoryless Nonlinearities", IEEE SPL 2017
- ISO/IEC 11172-3 (MPEG-1 Layer III) psychoacoustic model and rate loop; Princen & Bradley, "Analysis/Synthesis Filter Bank Design Based on Time Domain Aliasing Cancellation", IEEE TASSP 1986; Zwicker & Terhardt Bark scale; Gilbert 1960 / Elliott 1963 burst-error channel
- ElectroSmash Boss CE-2 analysis; dbx 122/124 manual; Chase Bliss MOOD MkII manual; DigiTech Drop manual

Porta Warp is an independent project. It is not affiliated with or endorsed by TASCAM/TEAC, Boss/Roland, dbx, Nudist Audio, Goodhertz, Chase Bliss, Microsoft, or any artist named here. Product names are used only to describe what was studied.
