# Levelling DMR network audio on MMDVM hotspots without decoding

Josh Murray (M0JMO) and Claude · 20-Dec-2026, updated 21-Dec-2026 · [PDF version](dmr-levelling-paper.pdf)

## Executive summary

A DMR hotspot can even out the loudness of network callers without decoding a single sample of audio. It does this by rewriting one 5-bit field, the differential gain index, in each AMBE+2 voice frame before the frame is sent over RF.

On a bench test of six voices recorded 24 dB apart, the levels coming out of the decoder were 29.5 dB apart before levelling and 6.6 dB apart after. On air with real BrandMeister traffic on 20-Dec-2026, the swings in volume between overs disappeared. Loud callers were turned down by 15 to 20 dB and quiet callers were brought up by at most 6 dB.

The method has four properties:

- **Lossless apart from gain.** Pitch, voicing and spectral shape are untouched, so there is no decode/re-encode loss and no vocoder is needed.
- **Cheap.** It costs a few microseconds per 60 ms burst. CardSpot, running on a Raspberry Pi CM0, showed no measurable rise in CPU use.
- **Self-contained.** No change is needed to radios, masters or modem firmware. A hotspot or repeater host can do it on its own.
- **Per-caller.** Each DMR ID’s level is remembered, so a returning caller is at the right volume from the first syllable.

We implemented it in CardSpot, an MMDVM hotspot app for the M5Stack Cardputer Zero, as an experimental **Normalise gain** setting. It is about 250 lines of C++ in MMDVMHost’s DMR slot path.

## Background

**DMR and AMBE+2.** DMR (ETSI TS 102 361) carries voice as AMBE+2 frames from DVSI, coded at 3600 bit/s: 2450 bit/s of speech parameters plus 1150 bit/s of forward error correction. Each 20 ms frame is 72 bits on air. Three frames, plus a 48-bit sync or embedded-signalling field in the middle, make up one 60 ms, 264-bit voice burst.

AMBE+2 is a parametric (model-based) vocoder. It sends no waveform. Instead, each frame describes the speech with about nine quantised parameters: fundamental frequency (pitch), voicing decisions per band, overall gain, and the shape of the spectral envelope. The radio rebuilds the audio from those parameters.

**MMDVM hotspots.** A hotspot is a small radio modem (an MMDVM board, here a duplex MMDVM\_HS hat) driven by host software, normally G4KLX’s MMDVMHost. The host logs into a network master such as BrandMeister or TGIF over UDP, receives voice bursts addressed to the talkgroups it follows, and passes them to the modem, which transmits them on a local frequency to the user’s radio. The host already corrects bit errors in every voice frame on the way through: `CAMBEFEC::regenerateDMR()` Golay-decodes and re-encodes each frame.

**Where the audio level comes from.** The level of a DMR voice is set at the transmitting radio, by its microphone, microphone gain setting, AGC (if any) and how the operator holds it. Bridged sources (AllStar, EchoLink, other networks) add their own levels. Nothing in the network normalises it. The network moves frames, not audio.

## Problem statement

On a busy DMR talkgroup, consecutive overs can differ in loudness by 20 dB or more. In the on-air logs below, measured levels ranged from 4.6 to 10.7 gamma units, a span of about 37 dB. A listener sets the radio volume for the loudest caller and then struggles to hear the quietest, or rides the volume knob all evening.

We want the hotspot to bring every network caller to a similar loudness, within the following constraints:

1. **No audio decoding.** The hotspot must not decode AMBE+2 to PCM. A software decoder is patent-encumbered, a hardware vocoder (AMBE-3000 chip or ThumbDV) adds cost, and either way a decode/re-encode cycle loses quality.
2. **Bit-exact compatibility.** The output must be standard AMBE+2 that any DMR radio decodes normally, with valid FEC.
3. **Low cost.** It must run in real time on a Raspberry Pi Zero-class CPU alongside everything else.
4. **Causal and smooth.** The hotspot sees each over once, as it arrives. Corrections must not cause audible jumps.
5. **Optional.** It must be possible to switch it off, and with it off the output must be bit-identical to the input.

## Why the obvious approaches fall short

| Approach | What it needs | Why we rejected it |
| --- | --- | --- |
| Decode, apply AGC, re-encode | An AMBE+2 decoder and encoder (DVSI chip, or software) | Patent and licensing issues for software; extra hardware cost; a second generation of vocoder loss on every frame |
| Ask callers to fix their mic gain | Nothing technical | Doesn’t scale; bridged sources and older radios can’t be fixed |
| AGC in the listener’s radio | Radio firmware support | Few DMR radios have receive AGC, and it acts after the radio’s decoder |
| Normalise at the network master | Changes at BrandMeister, TGIF and others | Outside our control; masters forward frames and never touch voice |
| **Rewrite the gain field in the bitstream (this paper)** | FEC decode/encode, which MMDVMHost already does | None of the above: no decoder, no extra hardware, no change elsewhere |

The last row works because of how AMBE+2 encodes level, described next.

## The AMBE+2 gain parameter is a clean volume control

AMBE+2 sends a frame’s overall level as a 5-bit **differential gain index**, b2. The decoder turns it into the frame’s log-amplitude, gamma (γ), with a one-tap leaky predictor:

```math
\gamma_n = \Delta\Gamma[b_{2,n}] + 0.5\,\gamma_{n-1}
```

ΔΓ is a fixed 32-entry table, running from −2.0 to 6.87 (`AmbeDg` in the open-source mbelib decoder, and the same values in OP25’s encoder). Gamma is in log₂ amplitude units, so a change of 1.0 is a change of 6.02 dB. The steady state can reach 6.87 / (1 − 0.5) ≈ 13.75.

The decoder then builds the log-magnitude of each harmonic l, log₂M\_l, from the frame’s spectral-shape residuals T\_l, a 0.65-weighted prediction from the previous frame’s magnitudes, and a term Γ:

```math
\log_2 M_l = T_l + 0.65\,\widetilde{\log_2 M}_{l}^{\,prev} - \frac{0.65}{L}\sum_k \widetilde{\log_2 M}_{k}^{\,prev} + \Gamma,\qquad \Gamma = \gamma - \tfrac{1}{2}\log_2 L - \overline{T}
```

The second and third terms cancel on average: the prediction carries the spectral shape from frame to frame, but its mean is subtracted. So the absolute level of every harmonic in the frame is set by γ alone. **Adding a constant D to γ multiplies every spectral amplitude by 2^D, which is a pure gain of 6.02·D dB.** Pitch, voicing and spectral shape are unaffected.

Three practical consequences follow:

- **The change lives in five bits.** Four of b2’s bits are the low four data bits of the frame’s first FEC word, C0, and the fifth is one bit of the unprotected word C3 (bit 36 of the 49 parameter bits).
- **b2 can’t simply be bumped.** ΔΓ is non-uniform, and b2 is differential: a frame’s γ depends on the previous frame’s. Requantisation has to follow the decoder’s own state (see Design).
- **The measurement is free.** γ is a ready-made loudness reading. Tracking it gives a running measure of the caller’s level without decoding anything.

We checked the 6 dB-per-unit claim empirically. We applied constant γ shifts to encoded speech and decoded it with mbelib, and the result moved by 6.0 ± 0.3 dB per unit across three voices.

## Design

The leveller sits on the network-to-RF path, straight after MMDVMHost’s existing FEC regeneration, and handles each of the three frames in a burst in five steps. RF from the local radio to the network is never touched.

### 1. Unpack the frame

Each 72-bit frame is spread across the burst by a fixed interleave, and the middle frame is split around the 48-bit sync field (its bit positions 108–155 are skipped). MMDVMHost’s tables `DMR_A_TABLE`, `DMR_B_TABLE` and `DMR_C_TABLE` give the positions of three words:

| Word | Bits | Protection | Holds |
| --- | --- | --- | --- |
| A (C0) | 24 | Golay(24,12) | Parameter bits 0–11: the top four pitch bits, the voicing index and four of the five gain bits |
| B (C1) | 23 | Golay(23,12), XOR-scrambled with a PRNG seeded from A’s 12 data bits | Parameter bits 12–23 |
| C (C2 + C3) | 25 | None | Parameter bits 24–48, including three pitch bits and the fifth gain bit |

We checked the mapping between MMDVMHost’s A/B/C words and the 49-bit parameter vector independently, against DSD’s de-interleave tables. A frame packed one way and decoded the other gives audio bit-identical to decoding the raw parameters.

### 2. Classify and read the gain

The 7-bit pitch index b0 = (A\_data ≫ 8) ≪ 3 | (C ≫ 9) & 7 marks special frames. Values 120–123 are erasures and 126–127 are tones, and both are passed through untouched. Values 124–125 are silence: also passed through, but they still update the decoder model. Otherwise:

```math
b_2 = ((A_{data} \,\&\, \mathtt{0xF}) \ll 1) \;|\; ((C \gg 12) \,\&\, 1)
```

### 3. Estimate the caller’s level

We keep a copy of the γ that the receiving radio will compute for the original stream, γ\_orig. Frames with γ\_orig above a floor of 4.0 count as speech, and the caller’s level is their mean. For the first 25 speech frames (0.5 s) that is a plain cumulative mean. After that it is an exponential average with a 100-frame (2 s) time constant.

We compared the mean of gated γ with the median, 75th and 90th percentiles and a power mean, against decoded loudness for 18 recordings. The mean tracked loudness best, with a residual of 1.4 dB s.d. after a linear fit.

### 4. Work out the offset

The wanted offset is:

```math
D_{want} = \mathrm{clamp}\big(S\,(L_{target} - L_{caller}),\; -D_{cut},\; +D_{boost}\big)
```

S = 1.2 compensates for the encoder’s γ rising slightly slower than the decoded audio does (about 7.2 dB per unit of mean γ across levels). Below target, S is 1.6 instead. A quiet caller’s softer frames fall under the speech floor and are left out of the average, so quiet callers measure louder than they sound and need a harder lift. The applied offset D moves towards D\_want by at most 0.2 units (1.2 dB) per frame while the level settles, then 0.02 units (0.12 dB) per frame, so there are no audible steps.

### 5. Requantise b2 and rebuild the FEC

We keep a second model, γ\_new, of the decoder running on the *modified* stream. For each frame the new index is chosen as:

```math
b_2' = \arg\min_{i\in 0..31} \big|\,\Delta\Gamma[i] + 0.5\,\gamma^{new}_{n-1} - (\gamma^{orig}_n + D)\,\big|
```

Then γ\_new is updated from the chosen index. Because the search uses the decoder’s actual state, quantisation error in one frame is corrected in the next instead of building up. When boosting, the target is also capped at a peak ceiling, so boosted syllables never exceed the level where loud, clean speech normally peaks.

If b2' differs from b2, the frame is rebuilt in four steps:

1. Descramble B with the PRNG seeded from the *old* A data, and Golay-decode it.
2. Put b2' into A’s low four bits and Golay(24,12)-encode A.
3. Golay(23,12)-encode B and re-scramble it with the PRNG seeded from the *new* A data.
4. Set bit 12 of C to b2’s least significant bit, and write all 72 bits back to their interleaved positions.

Step 3 matters. Changing A changes the C1 scrambling sequence, so leaving B alone would corrupt it.

### Per-caller memory

When an over ends, the settled level is stored against the caller’s DMR source ID, for up to 2,000 IDs. The next over from that ID starts with that level and offset already applied. Unknown callers start with no correction, which is why their first half-second comes through at the raw level.

## Implementation in CardSpot

The code is in [MrJoshMurray/CardSpot PR 18](https://github.com/MrJoshMurray/CardSpot/pull/18), GPL-2.0-or-later like the MMDVMHost it extends. It touches the following files:

| File | Role |
| --- | --- |
| `third_party/MMDVMHost/DMRVoiceLeveller.h/.cpp` | New class `CDMRVoiceLeveller`, about 250 lines, depends only on `CGolay24128` |
| `third_party/MMDVMHost/DMRSlot.h/.cpp` | One leveller per slot: `start(srcId)` when network audio begins, `process()` after each `regenerateDMR()`, `end()` plus a log line in `writeEndNet()` |
| `src/platform/hotspot/*`, `src/model/settings_form.*` | The **Normalise gain** setting (default off), saved as `normalise_gain=1` and applied live through an atomic flag, so no hotspot restart is needed |

### Hook in the DMR slot

```cpp
if (fid == FID_ETSI || fid == FID_DMRA) {
    m_netErrs += m_fec.regenerateDMR(data + 2U);
    m_leveller.process(data + 2U, ::DMRVoiceLevellerEnabled());  // CardSpot: Normalise gain
}
```

With the setting off, `process()` still measures the level for the log, but writes nothing back, so bursts are bit-identical.

### Tuning constants (as shipped, 21-Dec-2026)

```cpp
const float TARGET_LEVEL  = 5.5F;    // aim at the quieter end of real callers
const float STRENGTH      = 1.2F;    // encoder gamma rises ~7.2 dB/unit, not 6
const float BOOST_STRENGTH = 1.6F;   // quiet callers measure louder than they sound
const float MAX_BOOST     = 2.0F;    // +12 dB at most (+6 dB until 21-Dec)
const float MAX_CUT       = 6.0F;    // -36 dB at most (-24 dB until 21-Dec)
const float PEAK_CEILING  = 10.0F;   // a boost never takes a frame above this
const float SPEECH_FLOOR  = 4.0F;    // below this a frame is background
const unsigned int SETTLE_FRAMES = 25U;  // 0.5 s
const float LEVEL_FRAMES  = 100.0F;  // 2 s running average once settled
const float SLEW_FAST     = 0.20F;   // 1.2 dB per 20 ms while settling
const float SLEW_SLOW     = 0.02F;   // 0.12 dB per 20 ms afterwards
```

### The C1 scrambler

MMDVMHost holds the scrambling sequence as a 4,096-entry table. The leveller computes it directly instead, and we checked it against all 4,096 table entries:

```cpp
unsigned int prng(unsigned int seed)            // seed = C0's 12 data bits
{
    unsigned int pr = 16U * seed, mask = 0U;
    for (unsigned int k = 1U; k <= 23U; k++) {
        pr = (173U * pr + 13849U) & 0xFFFFU;
        if (pr & 0x8000U)
            mask |= 1U << (23U - k);
    }
    return mask;
}
```

### Per-frame processing

```cpp
void CDMRVoiceLeveller::processFrame(unsigned int& a, unsigned int& b, unsigned int& c, bool apply)
{
    unsigned int dataA;
    if (!CGolay24128::decode24128(a, dataA))
        return;

    // Pitch index: 120-123 erasure, 124-125 silence, 126-127 tone.
    unsigned int b0 = ((dataA >> 8) << 3) | ((c >> 9) & 0x07U);
    if (b0 >= 120U && b0 != 124U && b0 != 125U)
        return;

    unsigned int b2 = ((dataA & 0x0FU) << 1) | ((c >> 12) & 0x01U);
    m_origGamma = DG[b2] + 0.5F * m_origGamma;

    if (b0 >= 120U) {                       // silence: follow the decoder
        m_newGamma = DG[b2] + 0.5F * m_newGamma;
        return;
    }

    if (m_origGamma > SPEECH_FLOOR) {      // caller's level
        m_speechFrames++;
        if (m_speechFrames == 1U)
            m_level = m_origGamma;
        else if (m_speechFrames <= SETTLE_FRAMES)
            m_level += (m_origGamma - m_level) / float(m_speechFrames);
        else
            m_level += (m_origGamma - m_level) / LEVEL_FRAMES;
    }

    if (m_speechFrames == 0U || !apply) {   // pass through
        m_offset   = 0.0F;
        m_newGamma = DG[b2] + 0.5F * m_newGamma;
        return;
    }

    float diff = TARGET_LEVEL - m_level;
    float want = (diff > 0.0F ? BOOST_STRENGTH : STRENGTH) * diff;
    if (want > MAX_BOOST)  want = MAX_BOOST;
    if (want < -MAX_CUT)   want = -MAX_CUT;
    float slew = (m_speechFrames < SETTLE_FRAMES) ? SLEW_FAST : SLEW_SLOW;
    if (want > m_offset + slew)      m_offset += slew;
    else if (want < m_offset - slew) m_offset -= slew;
    else                             m_offset = want;

    float target = m_origGamma + m_offset;
    if (m_offset > 0.0F && target > PEAK_CEILING)
        target = (m_origGamma > PEAK_CEILING) ? m_origGamma : PEAK_CEILING;

    float base = 0.5F * m_newGamma;         // closed-loop requantisation
    unsigned int best = 0U;
    float bestErr = std::fabs(DG[0U] + base - target);
    for (unsigned int i = 1U; i < 32U; i++) {
        float err = std::fabs(DG[i] + base - target);
        if (err < bestErr) { bestErr = err; best = i; }
    }
    m_newGamma = DG[best] + base;

    if (best == b2)
        return;

    unsigned int dataB = CGolay24128::decode23127(b ^ prng(dataA));
    unsigned int newA  = (dataA & 0xFF0U) | (best >> 1);
    a = CGolay24128::encode24128(newA);
    b = (CGolay24128::encode23127(dataB) >> 1) ^ prng(newA);
    c = (c & ~(1U << 12)) | ((best & 0x01U) << 12);
}
```

### Logging for tuning

At the end of every network over, the slot logs a line such as `DMR Slot 2, network voice level 7.51, gain -14.7 dB`. CardSpot now also appends the whole log to `~/.config/cardspot/hotspot.log`, which is where the on-air results below come from.

## Evaluation

Across 18 bench recordings, the spread of decoded levels fell from 29.5 dB to 6.6 dB. On air, a 37 dB spread of caller levels was brought to within a few dB, apart from very short overs and callers at the cut limit.

### Bench test

We built a test harness from open-source parts that never ships with CardSpot:

- **Encoder:** OP25’s software AMBE+2 encoder.
- **Packing:** MMDVMHost’s own Golay, PRNG and bit tables.
- **Leveller:** the code above, unchanged.
- **Decoder:** mbelib, fed through DSD’s de-interleave tables.

The speech was five espeak-ng voices and a public-domain JFK recording, each at −24, −12 and 0 dB.

| Check | Result |
| --- | --- |
| Bit mapping (pack with MMDVMHost tables, unpack with DSD tables) | Decoded audio bit-identical to decoding the raw 49-bit frames |
| FEC after levelling | 0 bit errors from `regenerateDMR()` on every levelled burst |
| Setting off | Output bursts bit-identical to input |
| Constant γ shift of ±1 | Decoded level moved 6.0 ± 0.3 dB |
| Spread across 18 recordings, whole clip | 29.5 dB before, 6.6 dB after |
| Spread, ignoring the first second | 28.6 dB before, 5.2 dB after |
| Spread, second over from a known caller | 5.8 dB after |
| CPU | 22 minutes of audio levelled in 0.05 s on an x86 laptop |

The 5–7 dB left over is mostly the difference between voices: at the same mean γ, some voices sound a few dB louder than others.

### On air

We ran the hotspot on BrandMeister for an afternoon on 20-Dec-2026, with three tunings in turn, then deepened the cut limit the next morning. Josh’s listening notes and the logs agreed on each:

| Tuning | Target | Boost / cut limits | What we heard | What the log showed |
| --- | --- | --- | --- | --- |
| First guess | 8.0 | +12 / −18 dB | No more swings between overs, but some clipping | Most callers at level 5.2–6.5, so nearly everyone got the full +12 dB |
| Mid-traffic | 6.5 | +9 / −18 dB, peak ceiling 11 | Better, but the radio still had to stay low | Most corrections were boosts |
| Small boosts, bigger cuts | 5.5 | +6 / −24 dB, peak ceiling 10 | Even, comfortable; a loud caller quietened naturally within a second | 92 overs from about 40 callers: most cut by 2–8 dB, loud regulars by 15–20 dB |
| Deeper cuts (21-Dec) | 5.5 | +6 / −36 dB, peak ceiling 10 | One very loud caller (M9KKB) still stood out under the −24 dB limit | M9KKB’s level climbed to 11.0 and every over from 10:15 sat at −24.1 dB; SQ2SLY (8.5–9.2) also at the limit |
| Bigger lift (21-Dec) | 5.5 | +12 / −36 dB, 1.6× below target, peak ceiling 10 | One quiet caller (VU2EHB) still a bit quiet at +6 dB | VU2EHB measured 4.4–5.0 and sat at the +6 dB cap on 29 of 34 overs |

![Loud callers were pulled down to within a few dB of the rest ](onair-levelling.png)

*hotspot.log on the Cardputer, 20-Dec-2026 · one over per caller, the longest settled one · loudness estimated as 7.2 dB per unit of level*

In the 31 minutes from 13:49 to 14:20, under the 20-Dec tuning, only one caller hit the +6 dB boost cap (HP8DPD, two sub-second overs), and only one hit the −24 dB floor (KC2ZKF, two short overs). There were no FEC, network or modem errors. CardSpot used 3–4% of one CM0 core in total, with no visible difference between talk and silence.

On the morning of 21-Dec-2026, Josh heard M9KKB still sounding loud. The log showed why. His measured level climbed from 7.0 to 11.0 over the morning against a target of 5.5. The level is taken from the incoming stream, so this was the caller getting louder, not the leveller drifting. A level of 11.0 needs about 33 dB of cut, so every over from 10:15 sat at the −24 dB limit and he stayed about 9 dB hotter than everyone else. SQ2SLY, at 8.5 to 9.2, was pinned there too. We raised the limit to −36 dB, which covers a level of 11 with room to spare and leaves callers below about level 9 untouched. A caller that loud is probably distorting at source as well, and turning them down doesn’t fix that.

An hour later the opposite happened. Another station on the talkgroup, listening without any levelling, complained that VU2EHB was far too quiet, and on CardSpot he was audible but still a bit quiet. His level was a steady 4.4 to 5.0 against the target of 5.5, and he sat at the +6 dB cap on 29 of his 34 overs. By the formula he needed only about +7 dB, which pointed at the measurement rather than the cap. With a fixed speech floor of 4.0, a quiet caller’s softer syllables fall below the floor and drop out of the average, so his level reads high. We now correct callers below target with a strength of 1.6 instead of 1.2 and allow up to +12 dB, which gives VU2EHB about +9 to +10 dB. The peak ceiling still keeps boosted frames out of clipping, and cuts are unchanged. A floor set relative to each caller’s own level would fix the bias at its source, and is future work.

## Limitations and future work

**Limitations**

- **The first syllable of an unknown caller comes through at its raw level.** It takes about 0.5 s of speech to measure them. Returning callers are covered by the per-ID memory, but that memory is lost when the app restarts. A possible fix is to start unknown callers a few dB down, or to save the memory to disk.
- **Short overs are only partly corrected.** Kerchunks and replies under a second end before the offset has finished slewing (for example KO4JGL at level 7.52 got −6 dB instead of about −17 dB).
- **γ is a proxy for loudness, not a measure of it.** At the same mean γ, voices differ by about ±1.5 dB in how loud they sound. A per-harmonic energy estimate would be closer, but it means unpacking the whole spectral model, which is closer to decoding than we wanted to go.
- **The on-air chart is an estimate.** It converts logged levels to dB with the bench slope (7.2 dB per unit), so the after-levelling points sit near zero partly by construction. It shows what the leveller did, not a measurement at the radio’s speaker. A calibrated measurement through a real radio is still to do.
- **Headroom is the radio’s.** A boost can push a decoder towards clipping. We limit boosts to +12 dB and cap boosted frames at a peak ceiling, but how much headroom a decoder has varies between radios.
- **Source distortion can’t be fixed.** A caller whose own microphone or encoder clips is turned down, but the distortion stays.
- **Network audio only, DMR only.** Local RF traffic to the network isn’t touched, and P25 (IMBE) isn’t covered yet.

**Future work**

- **P25 Phase 1.** IMBE also has a gain index (b2) for the mean log-amplitude. However, its quantiser, its prediction and its FEC (Golay and Hamming codes over a different interleave) all differ from AMBE+2, so it needs its own study.
- **Persistent per-ID levels**, and perhaps shared levels between hotspots.
- **A target set by the user** in dB, and a gentler start for unknown callers.
- **Calibration against real radios**, using recorded audio from several makes.
- **Offering it upstream** to MMDVMHost as an optional `[DMR] NormaliseGain` key, if G4KLX and the community want it.

## Conclusion

AMBE+2 carries each frame’s loudness in a single differential gain index, and the decoder applies it to every harmonic equally. That makes it possible to level DMR audio in the bitstream: read the gain, track the caller’s level, re-pick the index against a model of the receiving decoder, and rebuild the FEC. Nothing is decoded, nothing else in the frame changes, and the cost is negligible.

In CardSpot it turned a busy talkgroup’s 20–30 dB swings between overs into a steady listen, on a Raspberry Pi Zero-class device. We think any MMDVM host or DMR repeater controller could adopt the same technique with a few hundred lines of code.

## References

- ETSI TS 102 361-1, *Digital Mobile Radio (DMR) Systems; Part 1: DMR Air Interface (AI) protocol*.
- [G4KLX MMDVMHost](https://github.com/g4klx/MMDVMHost): `AMBEFEC.cpp` (DMR FEC regeneration and bit tables), `DMRSlot.cpp`.
- [mbelib](https://github.com/szechyjs/mbelib): `ambe3600x2450.c` and `ambe3600x2450_const.h` (parameter decoding, the `AmbeDg` table, the C1 PRNG).
- [DSD](https://github.com/szechyjs/dsd): `dmr_const.h` (DMR AMBE de-interleave tables), used to check the bit mapping independently.
- [OP25 (boatbod fork)](https://github.com/boatbod/op25): `ambe_encoder.cc` (software AMBE+2 encoder, used for the bench test; its `gain_adjust` applies the same idea at the encoder).
- [CardSpot PR 18](https://github.com/MrJoshMurray/CardSpot/pull/18): the implementation described here.

AMBE and AMBE+2 are trademarks of Digital Voice Systems, Inc. This work only reads and rewrites the bits of a frame’s gain parameter. It doesn’t implement an AMBE+2 encoder or decoder in CardSpot.
