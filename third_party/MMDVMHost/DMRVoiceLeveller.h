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

#if !defined(DMRVoiceLeveller_H)
#define	DMRVoiceLeveller_H

#include "AMBESpectrum.h"

#include <unordered_map>

// CardSpot: evens out the loudness of DMR network callers without decoding
// the audio.
//
// Each AMBE+2 voice frame carries a 5-bit differential gain index (b2). The
// decoder's overall level (gamma, in log2 amplitude units) follows
//     gamma[n] = AmbeDg[b2[n]] + 0.5 * gamma[n-1]
// and every spectral amplitude in the frame scales with 2^gamma, so adding
// D to gamma raises the decoded audio by 6.02 * D dB. The leveller tracks
// the caller's speech level (mean gamma of speech frames), works out an
// offset that pulls it towards a fixed target, and re-chooses b2 in each frame
// so the receiving radio's decoder follows the shifted gamma. Only the gain
// bits change: pitch, voicing and spectral shape are untouched, so there is no
// re-encoding loss. Frames are FEC-protected again after the change.
class CDMRVoiceLeveller {
public:
	CDMRVoiceLeveller();

	// Call at the start of every network voice transmission. The level heard
	// from this caller last time is used as the starting point, so a known
	// caller is right from the first syllable.
	void start(unsigned int srcId);

	// Call when the transmission ends, to remember the caller's level. Returns
	// false if no speech was heard (so there is nothing to report).
	bool end();

	// Adjust the three AMBE frames in a 33-byte DMR voice burst. Call it after
	// CAMBEFEC::regenerateDMR() so the FEC is already clean. With apply false
	// the level is still measured (for the log) but the audio is left alone.
	void process(unsigned char* burst, bool apply);

	// Current offset in dB, and the caller's measured level (for logging).
	float getOffsetDB() const;
	float getLevel() const;

	// Log-only loudness study: over this transmission's speech frames, the
	// mean gamma and the mean A-weighted and flat harmonic power (dB, from
	// the frames' spectral shape), and how many frames went into them.
	float getOverGamma() const;
	float getOverWeightedDB() const;
	float getOverFlatDB() const;
	unsigned int getOverFrames() const;

private:
	float        m_origGamma;   // decoder gamma of the stream as received
	float        m_newGamma;    // decoder gamma of the stream we send
	float        m_level;       // running estimate of the caller's speech level
	float        m_offset;      // gamma offset currently applied
	unsigned int m_speechFrames;
	unsigned int m_srcId;
	std::unordered_map<unsigned int, float> m_known;
	CAMBESpectrum m_spectrum;   // reads the received stream's spectral shape
	double       m_overGamma;
	double       m_overWeighted;
	double       m_overFlat;
	unsigned int m_overFrames;

	void processFrame(unsigned int& a, unsigned int& b, unsigned int& c, bool apply);
};

// The Normalise gain setting. The app sets it; the DMR slots read it for each
// burst, so it takes effect without restarting the host.
void DMRVoiceLevellerSetEnabled(bool enabled);
bool DMRVoiceLevellerEnabled();

#endif
