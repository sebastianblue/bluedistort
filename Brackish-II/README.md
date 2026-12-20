# Brackish II

A guitar Audio Unit for Logic Pro by Sebastian Blue. Turn a clean DI into a bowed string, push a pair of preamp stages into breakup, or play a chord and cut off a distorted room by muting the strings.

**[Download Brackish II for Mac](https://github.com/sebastianblue/bluedistort/raw/refs/heads/main/Brackish-II/downloads/Brackish-II-AU.zip)** · [Hear all 12 presets](https://github.com/sebastianblue/bluedistort/raw/refs/heads/main/Brackish-II/downloads/Brackish-II-Demo.mp3) · [Checksums](downloads/SHA256SUMS)

![Brackish II showing the Hot Input preset, preamp, harmonics, delay and room controls](Panel.png)

## Install in Logic

Requires macOS 12 or later. The prebuilt AUv2 bundle includes Apple silicon and Intel binaries. It is ad hoc signed and has no Apple notarization.

1. Download the **Brackish II for Mac** ZIP above, unzip it, and quit Logic.
2. Run `Install.command` to copy the component into your user plug-in folder and run Apple's validator. For a manual install, copy `Brackish-II.component` into `~/Library/Audio/Plug-Ins/Components/`.
3. Reopen Logic and select **Audio FX → Audio Units → Sebastian Blue → Brackish II**. Try Mono to Stereo with one guitar cable.

Open `Listen.html` in the release ZIP to switch between both versions on the same synthesized guitar phrase. The MP3 starts dry, then changes preset every 6.5 seconds.

## Try it

| Preset | What to play |
| --- | --- |
| Bow Wire | Sustain a single note and turn up Shadow for a second voice an octave down. |
| Split Lip | Strum gently, then hit the same chord harder to bring in the fuzz. |
| Cut Room | Let a chord ring and mute it to hear Gate close on the distorted reverb. |
| Key Melt | Set Root to the tonic and raise Alias to hear the sampling clock interact with the riff. |
| Glass Rain | Leave a beat between notes to hear the repeats climb in fifths. |

[Playing guide](Guide.txt) · [DSP design and sources](Research.md) · [Test results](Tests.txt)

## Build from source

From the `Brackish-II` directory on macOS with Apple's Command Line Tools installed, run

```sh
./Source/build.command
./Source/check.command
./Source/verify.command
```

The build produces `Brackish-II.component` in the `Brackish-II` directory. The direct test host checks the exported AU factory, state recall, bypass, and rendering across five sample rates and three channel layouts. The DSP checks include pitch, shelf response, oversampling, and an optional codebook comparison using Python's audioop.

To install your local build, run `./Install.command`. It leaves an existing Brackish II installation untouched. Validate an installed copy with `auval -v aufx Brk2 SeBu`. The included test report covers direct host tests. Logic discovery and playback still need verification on a host Mac.
