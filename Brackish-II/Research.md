# Brackish II  /  Research and listening notes

I used three listening targets. A single plucked note should grow a second voice. An open chord should keep its attack even as the space behind it gets ugly. A muted chord should be able to cut the whole room short.

The recordings, public manuals and circuit notes answer different questions. The presets are original designs. I did not measure an individual 424, gain-match against a licensed Nudistort session, isolate master stems or verify either artist’s exact settings.

## Direct guitar and the 424

**Hot Input** strips out the time effects. Hear what the gain stages do first. Set Trim around 10 dB and raise Channel. Then do the reverse, matching volume at Output. Earlier clipping changes which overtones enter the EQ. The same output level can give a very different pick attack.

The original [Tascam 424 manual](https://tetrakansupermonobloc.home.blog/wp-content/uploads/2019/04/tascam-424-mark-one-user-manual.pdf) gives nominal input levels of −50 and −10 dBV at the ends of the trim range. It lists two ±10 dB shelves at 100 Hz and 10 kHz. The control range here follows that 40 dB span. Your interface determines how voltage maps to dBFS. A passive pickup plugged into the recorder’s 50 kΩ input will behave differently from the same pickup recorded through a modern high-impedance input.

[JHS](https://jhspedals.info/collections/preamp/products/424-gain-stage) separates trim, channel and master. [Aion FX](https://aionfx.com/app/files/docs/424_preamp_documentation.pdf) documents a dry-path adaptation with a 470 kΩ / 100 pF feedback branch. Its nominal RC corner is near 3.39 kHz. In this implementation a low-pass shapes the extra first-stage gain, followed by asymmetric soft saturation, AC coupling, two first-order shelves and a separate saturating channel stage. There is level compensation as Trim rises. The pole, stage order and EQ targets have hardware references. The clipping curves, biases, control tapers and compensation are design choices. No tape transport runs in Hot Input.

[MusicRadar’s reporting on the direct preamp](https://www.musicradar.com/guitars/guitar-pedals/hes-not-using-a-guitar-amp-hes-using-a-tascam-424-jhs-pedals-puts-a-portastudio-in-a-pedal-to-help-you-recreate-mk-gees-elastic-lo-fi-tones) helped separate this sound from generic tape wobble. Drift is independent and defaults to zero here.

## Bowed harmonics and hand-controlled space

**Bow Wire** layers a separate harmonic sound over a clear attack. [Roland’s VG-8EX manual](https://cdn.roland.com/assets/media/pdf/VG-8EX_OM.pdf) describes the BOWED instrument’s touch response and VIO Guitar’s separate harmonic gain, attack and bypass controls. [Andrew Aged’s interview in Guitar World](https://www.guitarworld.com/artists/guitarists/andrew-aged-mkgee-interview) describes blending signals on his own instrument while playing with Mk.gee. That interview describes Aged’s guitar. It supplies no proof of a specific Mk.gee patch.

A regular DI combines all the strings. Brackish splits that signal into five broad frequency regions, applies envelope-scaled odd and even shaping per band, and swells the result behind the attack. Those bands cannot recover six independent strings. Shadow is a separate monophonic follower. Its sine fades back when periodicity drops. Ambiguous chords and octave jumps can still fool it. Set Shadow to zero for a stable chord sound.

**Cut Room** takes its cue from [Rainger’s Mk.gee artist listing](https://www.raingerfx.com/artists/mkgee) and [Reverb-X description](https://www.raingerfx.com/shop/p/reverb-x). The important ordering is room, then distortion on the return, then an input-triggered gate on that return. Try a chord, mute it and raise Gate. Burn leaves the direct signal intact. The eight-line network uses a normalized Hadamard matrix, unequal delays and high-frequency damping. Each feedback gain is 10 to the power of −3 times the line duration divided by the requested decay. This is a nominal low-frequency decay target. See [Julius O. Smith on feedback delay networks](https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html).

## Two Junior Mesa textures

**Blue Light** uses a shallow stereo double, high shelf and very short slap. [The FADER](https://www.thefader.com/2026/11/25/bedroom-pop-new-generation-mkgee-dijon-ciaran-junior-mesa-zsela/) describes the ringing lead on “the cops are coming.” [A review of eye/spy/skinwalker](https://www.shatterthestandards.com/p/album-review-eyespyskinwalker-by) hears clean chorus there and a striking clean-to-fuzz entrance on “ur over reactin.”

**Split Lip** puts that second arrangement idea under the picking hand. The input envelope brings in a clipped parallel path. The detector starts responding around 0.06 full scale and reaches full action near 0.17. Those are internal envelope levels, so the technique matters as much as the input meter. The songs motivated the behavior. The artist’s pedal chain remains unverified.

## Pitch, broken clocks and telephone audio

[Nudist Audio](https://www.nudistaudio.com/nudistort) describes conditional time-varying processing. [WaveInformer](https://waveinformer.com/2025/04/13/nudist-audio-nudistort/) and [Gearnews France](https://www.gearnews.fr/teste-fermenter-et-nudistort-de-nudist-audio/) describe pitch-related oscillator injection, note-dependent resampling and altered delays. The following are independent ways to explore those ideas.

- **Bullfrog** injects a lower sine into a folding circuit. The envelope changes the fold depth. A filtered memory term changes the trajectory, and a soft dead zone breaks up quiet endings.
- **Key Melt** samples at 16 times the chosen MIDI note frequency. Setting A2 gives 1,760 samples per second. The deliberate foldback moves as the guitar crosses harmonics of that clock. Root changes the sampling rate, not the pitch of all the notes.
- **Payphone** sends the audio through an 8 kHz line with anti-alias filtering, 8-bit µ-law coding, decoding, interpolation and reconstruction filtering. Turn Codec left for A-law. The integer codebooks match the tested PCM16 conversion convention. Exact digital silence is muted in the audio path to avoid a residual A-law idle value. The musical filters and blend are custom. See [ITU-T G.711](https://www.itu.int/rec/T-REC-G.711/en) and [NXP’s implementation note](https://www.nxp.com/docs/en/application-note/AN2488.pdf).
- **Glass Rain** and **Downstairs** feed two crossfading delay heads back through a band-limited stereo loop. Each pass transposes the last one. Shift is in semitones. A 64 ms moving window adds delay and periodic coloration. See [Miller Puckette on delay-line pitch shifting](https://msp.ucsd.edu/~msp/techniques/v0.11/book-html/node115.html).
- **Dead Air** deliberately couples the clock, codec, slow doubling, moving echoes and a chopped room. Reduce Alias first if the top end feels too busy.

## Measurements and boundaries

See Tests.txt for the run log. Rebuild with Source/build.command, then run Source/check.command and Source/verify.command. The checks call the Audio Unit factory and dispatch functions directly. Logic’s own discovery, UI automation and Apple validation remain independent tests.

- The main strip runs at 4×. The interpolation and decimation filters contribute 32 host samples combined, or 0.67 ms at 48 kHz. Mix and bypass have the same delay, which the AU reports. An impulse test locates the peak at sample 32. The echo, double and pitch analysis have their own timing. Parameter targets update once per block with smoothing.
- A 5,171 Hz sine driven at amplitude 4 into the same soft clipper at 48 kHz gave residuals of −17.96 dB at 1× and −39.71 dB at 4× after projecting out the fundamental and third harmonic. This is a single controlled test of the saturation stage. The tuned Alias path deliberately produces images, and extreme folds can still alias. See [Kahles, Esqueda and Välimäki on oversampling filters](https://aes.org/publications/elibrary-page/?id=20485).
- The pitch detector uses a rolling difference, cumulative normalization, a trough test and parabolic refinement following [de Cheveigné and Kawahara’s YIN paper](https://www.ee.columbia.edu/~dpwe/e6820/papers/deChevK02-yin.pdf). It analyzes a downsampled mono sum. The 225 steady synthetic tests cover B1 through G5 at five rates, evaluated after 210 ms. The largest error was 1.42 cents. This does not measure pick onset, chord or vibrato accuracy.
- The shelf midpoints measured +5 dB at both named frequencies with each shelf set to +10 dB. These tests isolate the EQ from the nonlinear stages. Each codec was compared with Python audioop on all 65,536 signed 16-bit inputs and all 256 decode values.
- Factory trims were checked with a synthesized phrase and a local clean electric guitar test loop. On that loop the spread across 12 renders fell from roughly 10 dB to 3 dB RMS. Different guitars will vary. The distributed demos use only the original synthesized phrase. The player and MP3 add level matching and a short end fade.
