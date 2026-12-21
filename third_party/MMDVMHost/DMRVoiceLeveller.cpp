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

#include "DMRVoiceLeveller.h"
#include "Golay24128.h"

#include <atomic>
#include <cassert>
#include <cmath>

namespace {

// Bit positions of the A (C0), B (C1) and C (C2+C3) words of the first AMBE
// frame in a DMR voice burst, as used by CAMBEFEC.
const unsigned int A_TABLE[] = { 0U,  4U,  8U, 12U, 16U, 20U, 24U, 28U, 32U, 36U, 40U, 44U,
								48U, 52U, 56U, 60U, 64U, 68U,  1U,  5U,  9U, 13U, 17U, 21U};
const unsigned int B_TABLE[] = {25U, 29U, 33U, 37U, 41U, 45U, 49U, 53U, 57U, 61U, 65U, 69U,
								 2U,  6U, 10U, 14U, 18U, 22U, 26U, 30U, 34U, 38U, 42U};
const unsigned int C_TABLE[] = {46U, 50U, 54U, 58U, 62U, 66U, 70U,  3U,  7U, 11U, 15U, 19U,
								23U, 27U, 31U, 35U, 39U, 43U, 47U, 51U, 55U, 59U, 63U, 67U, 71U};

// AMBE+2 (3600x2450) differential gain table.
const float DG[32] = {-2.0F, -0.67F, 0.297941F, 0.663728F, 1.036829F, 1.438136F, 1.890077F, 2.227970F,
					  2.478289F, 2.667544F, 2.793619F, 2.893261F, 3.020630F, 3.138586F, 3.237579F, 3.322570F,
					  3.432367F, 3.571863F, 3.696650F, 3.814917F, 3.920932F, 4.022503F, 4.123569F, 4.228291F,
					  4.370569F, 4.543700F, 4.707695F, 4.848879F, 5.056757F, 5.326468F, 5.777581F, 6.874496F};

// Tuning, all in gamma units (1.0 = 6.02 dB). The speech level is the mean
// gamma of frames above SPEECH_FLOOR, which tracks how loud a caller sounds to
// within about 1.5 dB across different voices.
const float TARGET_LEVEL  = 5.5F;    // speech level to aim for: the quieter end of real
                                     // BrandMeister callers (most sit at 5.2 to 6.5), so it
                                     // mostly turns loud callers down rather than quiet ones up
const float STRENGTH      = 1.2F;    // the encoder's gamma rises a little slower than the
                                     // audio does (about 7.2 dB per unit), so correct a bit more
const float BOOST_STRENGTH = 1.6F;   // quiet callers measure louder than they sound (their
                                     // softer frames fall under SPEECH_FLOOR and are left out),
                                     // so lift them harder than STRENGTH alone would
const float MAX_BOOST     = 2.0F;    // +12 dB at most for quiet callers
const float MAX_CUT       = 6.0F;    // -36 dB at most for loud callers (shouters reach level 11)
const float PEAK_CEILING  = 10.0F;   // a boost never takes a frame above this (about where clean,
                                     // loud speech peaks), so boosted callers don't clip in the radio
const float SPEECH_FLOOR  = 4.0F;    // below this a frame is background, not speech
const unsigned int SETTLE_FRAMES = 25U;  // half a second of speech
const float LEVEL_FRAMES  = 100.0F;  // averaging time once settled (2 s of speech)
const float SLEW_FAST     = 0.20F;   // offset change per 20 ms frame while settling
const float SLEW_SLOW     = 0.02F;   // and afterwards
const size_t MAX_KNOWN    = 2000U;   // callers remembered

inline float wantedOffset(float level)
{
	float diff = TARGET_LEVEL - level;
	float want = (diff > 0.0F ? BOOST_STRENGTH : STRENGTH) * diff;
	if (want > MAX_BOOST)
		want = MAX_BOOST;
	if (want < -MAX_CUT)
		want = -MAX_CUT;
	return want;
}

inline bool readBit(const unsigned char* p, unsigned int i)
{
	return (p[i >> 3] & (0x80U >> (i & 7U))) != 0U;
}

inline void writeBit(unsigned char* p, unsigned int i, bool b)
{
	if (b)
		p[i >> 3] |= (0x80U >> (i & 7U));
	else
		p[i >> 3] &= ~(0x80U >> (i & 7U));
}

inline unsigned int framePos(unsigned int frame, unsigned int pos)
{
	if (frame == 0U)
		return pos;
	if (frame == 2U)
		return pos + 192U;
	pos += 72U;
	return (pos >= 108U) ? pos + 48U : pos;     // skip the sync/EMB in the middle
}

std::atomic<bool> g_enabled{false};

// The C1 scrambling sequence, seeded from the 12 data bits of C0.
unsigned int prng(unsigned int seed)
{
	unsigned int pr = 16U * seed;
	unsigned int mask = 0U;
	for (unsigned int k = 1U; k <= 23U; k++) {
		pr = (173U * pr + 13849U) & 0xFFFFU;
		if (pr & 0x8000U)
			mask |= 1U << (23U - k);
	}
	return mask;
}

}

void DMRVoiceLevellerSetEnabled(bool enabled)
{
	g_enabled = enabled;
}

bool DMRVoiceLevellerEnabled()
{
	return g_enabled;
}

CDMRVoiceLeveller::CDMRVoiceLeveller() :
m_origGamma(0.0F),
m_newGamma(0.0F),
m_level(TARGET_LEVEL),
m_offset(0.0F),
m_speechFrames(0U),
m_srcId(0U),
m_known(),
m_spectrum(),
m_overGamma(0.0),
m_overWeighted(0.0),
m_overFlat(0.0),
m_overFrames(0U)
{
}

void CDMRVoiceLeveller::start(unsigned int srcId)
{
	m_origGamma    = 0.0F;
	m_newGamma     = 0.0F;
	m_level        = TARGET_LEVEL;
	m_offset       = 0.0F;
	m_speechFrames = 0U;
	m_srcId        = srcId;
	m_spectrum.reset();
	m_overGamma    = 0.0;
	m_overWeighted = 0.0;
	m_overFlat     = 0.0;
	m_overFrames   = 0U;

	auto it = m_known.find(srcId);
	if (it != m_known.end()) {
		m_level        = it->second;
		m_speechFrames = SETTLE_FRAMES;
		m_offset       = wantedOffset(m_level);
	}
}

bool CDMRVoiceLeveller::end()
{
	if (m_speechFrames == 0U)
		return false;

	if (m_srcId == 0U || m_speechFrames < SETTLE_FRAMES)
		return true;

	if (m_known.size() >= MAX_KNOWN && m_known.find(m_srcId) == m_known.end())
		m_known.clear();

	m_known[m_srcId] = m_level;
	return true;
}

float CDMRVoiceLeveller::getLevel() const
{
	return m_level;
}

float CDMRVoiceLeveller::getOffsetDB() const
{
	return m_offset * 6.0206F;
}

float CDMRVoiceLeveller::getOverGamma() const
{
	return m_overFrames > 0U ? float(m_overGamma / m_overFrames) : 0.0F;
}

float CDMRVoiceLeveller::getOverWeightedDB() const
{
	return m_overFrames > 0U ? float(m_overWeighted / m_overFrames) : 0.0F;
}

float CDMRVoiceLeveller::getOverFlatDB() const
{
	return m_overFrames > 0U ? float(m_overFlat / m_overFrames) : 0.0F;
}

unsigned int CDMRVoiceLeveller::getOverFrames() const
{
	return m_overFrames;
}

void CDMRVoiceLeveller::process(unsigned char* burst, bool apply)
{
	assert(burst != nullptr);

	for (unsigned int f = 0U; f < 3U; f++) {
		unsigned int a = 0U, b = 0U, c = 0U;
		for (unsigned int i = 0U; i < 24U; i++)
			a = (a << 1) | (readBit(burst, framePos(f, A_TABLE[i])) ? 1U : 0U);
		for (unsigned int i = 0U; i < 23U; i++)
			b = (b << 1) | (readBit(burst, framePos(f, B_TABLE[i])) ? 1U : 0U);
		for (unsigned int i = 0U; i < 25U; i++)
			c = (c << 1) | (readBit(burst, framePos(f, C_TABLE[i])) ? 1U : 0U);

		processFrame(a, b, c, apply);

		for (unsigned int i = 0U; i < 24U; i++)
			writeBit(burst, framePos(f, A_TABLE[i]), (a >> (23U - i)) & 1U);
		for (unsigned int i = 0U; i < 23U; i++)
			writeBit(burst, framePos(f, B_TABLE[i]), (b >> (22U - i)) & 1U);
		for (unsigned int i = 0U; i < 25U; i++)
			writeBit(burst, framePos(f, C_TABLE[i]), (c >> (24U - i)) & 1U);
	}
}

void CDMRVoiceLeveller::processFrame(unsigned int& a, unsigned int& b, unsigned int& c, bool apply)
{
	unsigned int dataA;
	if (!CGolay24128::decode24128(a, dataA))
		return;

	// Pitch index: 120-123 erasure, 124-125 silence, 126-127 tone.
	unsigned int b0 = ((dataA >> 8) << 3) | ((c >> 9) & 0x07U);
	if (b0 >= 120U && b0 != 124U && b0 != 125U)
		return;

	// Read the frame's spectral shape from the stream as received (log only).
	unsigned int dataB = CGolay24128::decode23127(b ^ prng(dataA));
	bool spectral = m_spectrum.decode(dataA, dataB, c);

	unsigned int b2 = ((dataA & 0x0FU) << 1) | ((c >> 12) & 0x01U);
	m_origGamma = DG[b2] + 0.5F * m_origGamma;

	if (b0 >= 120U) {
		// Silence: leave it alone, but follow what the decoder will do.
		m_newGamma = DG[b2] + 0.5F * m_newGamma;
		return;
	}

	// Track the caller's speech level: a plain average to begin with, then a
	// slow running average.
	if (m_origGamma > SPEECH_FLOOR) {
		if (spectral) {
			m_overGamma    += m_origGamma;
			m_overWeighted += m_spectrum.getWeightedDB();
			m_overFlat     += m_spectrum.getFlatDB();
			m_overFrames++;
		}

		m_speechFrames++;
		if (m_speechFrames == 1U)
			m_level = m_origGamma;
		else if (m_speechFrames <= SETTLE_FRAMES)
			m_level += (m_origGamma - m_level) / float(m_speechFrames);
		else
			m_level += (m_origGamma - m_level) / LEVEL_FRAMES;
	}

	if (m_speechFrames == 0U || !apply) {
		// Nothing heard yet, or switched off: pass the frame through.
		m_offset   = 0.0F;
		m_newGamma = DG[b2] + 0.5F * m_newGamma;
		return;
	}

	// Move the offset towards what the level asks for, without sudden jumps.
	float want = wantedOffset(m_level);
	float slew = (m_speechFrames < SETTLE_FRAMES) ? SLEW_FAST : SLEW_SLOW;
	if (want > m_offset + slew)
		m_offset += slew;
	else if (want < m_offset - slew)
		m_offset -= slew;
	else
		m_offset = want;

	// Pick the gain index that brings the receiver's gamma closest to the target.
	float target = m_origGamma + m_offset;
	if (m_offset > 0.0F && target > PEAK_CEILING)
		target = (m_origGamma > PEAK_CEILING) ? m_origGamma : PEAK_CEILING;
	float base   = 0.5F * m_newGamma;
	unsigned int best = 0U;
	float bestErr = std::fabs(DG[0U] + base - target);
	for (unsigned int i = 1U; i < 32U; i++) {
		float err = std::fabs(DG[i] + base - target);
		if (err < bestErr) {
			bestErr = err;
			best = i;
		}
	}
	m_newGamma = DG[best] + base;

	if (best == b2)
		return;

	unsigned int newA = (dataA & 0xFF0U) | (best >> 1);
	a = CGolay24128::encode24128(newA);
	b = (CGolay24128::encode23127(dataB) >> 1) ^ prng(newA);
	c = (c & ~(1U << 12)) | ((best & 0x01U) << 12);
}
