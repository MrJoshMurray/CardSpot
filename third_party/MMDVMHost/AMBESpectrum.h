/*
 *   Copyright (C) 2026 CardSpot contributors
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 */

#if !defined(AMBESpectrum_H)
#define	AMBESpectrum_H

// CardSpot: reads the spectral shape of AMBE+2 (3600x2450) voice frames, to
// estimate how loud a caller sounds rather than just their average gain.
//
// Each frame carries a pitch, voicing decisions, a gain and a coded spectral
// envelope (PRBA and HOC vectors). Decoding those parameters gives the
// log2 magnitude of every harmonic, which is what the receiving radio's
// decoder would synthesise. No audio is generated: this only works out the
// harmonic magnitudes and sums their power, weighted by how sensitive the ear
// is at each harmonic's frequency (A-weighting).
//
// The parameter decode follows mbelib's mbe_decodeAmbe2450Parms (ISC licence,
// see AMBE2450Tables.h). Like the real decoder it predicts each frame's
// magnitudes from the previous frame's, so every frame of a transmission must
// be fed in order.
class CAMBESpectrum {
public:
	CAMBESpectrum();

	// Call at the start of a transmission.
	void reset();

	// Decode one frame from its error-corrected data: the 12 data bits of A
	// (C0), the 12 data bits of B (C1, descrambled) and the 25 bits of C.
	// Returns false for erasure and tone frames, which leave the state alone.
	bool decode(unsigned int dataA, unsigned int dataB, unsigned int c);

	// Loudness of the last decoded frame, in dB (arbitrary reference):
	// A-weighted, and unweighted (flat), harmonic power.
	float getWeightedDB() const;
	float getFlatDB() const;

	// The last frame's harmonic log2 magnitudes (index 1..L), for testing.
	unsigned int getL() const;
	float getLog2Ml(unsigned int l) const;

private:
	float        m_gamma;
	unsigned int m_L;
	float        m_log2Ml[57];
	float        m_weightedDB;
	float        m_flatDB;
};

#endif
