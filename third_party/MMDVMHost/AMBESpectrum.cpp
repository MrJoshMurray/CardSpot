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
 *
 *   The parameter decode in CAMBESpectrum::decode() follows mbelib's
 *   mbe_decodeAmbe2450Parms(), Copyright (C) 2010 mbelib Author, used under
 *   the ISC licence reproduced in AMBE2450Tables.h.
 */

#include "AMBESpectrum.h"
#include "AMBE2450Tables.h"

#include <cmath>

using namespace AMBE2450;

namespace {

const float PI = 3.14159265358979F;

// A-weighting as a power ratio (1.0 at 1 kHz).
float aWeight(float f)
{
	const float f2 = f * f;
	const float num = 12194.0F * 12194.0F * f2 * f2;
	const float den = (f2 + 20.6F * 20.6F) *
					  std::sqrt((f2 + 107.7F * 107.7F) * (f2 + 737.9F * 737.9F)) *
					  (f2 + 12194.0F * 12194.0F);
	const float ra = num / den;
	return ra * ra * 1.584893F;     // +2.0 dB, so 1 kHz is 0 dB
}

}

CAMBESpectrum::CAMBESpectrum() :
m_gamma(0.0F),
m_L(30U),
m_log2Ml(),
m_weightedDB(0.0F),
m_flatDB(0.0F)
{
	reset();
}

void CAMBESpectrum::reset()
{
	// As mbe_initMbeParms().
	m_gamma = 0.0F;
	m_L     = 30U;
	for (unsigned int l = 0U; l < 57U; l++)
		m_log2Ml[l] = 0.0F;
	m_weightedDB = 0.0F;
	m_flatDB     = 0.0F;
}

bool CAMBESpectrum::decode(unsigned int dataA, unsigned int dataB, unsigned int c)
{
	// The 49 parameter bits in mbelib's ambe_d[] order: A's 12 data bits,
	// B's 12 data bits, then C's 25 bits, each most significant bit first.
	unsigned char d[49U];
	for (unsigned int i = 0U; i < 12U; i++) {
		d[i]       = (dataA >> (11U - i)) & 1U;
		d[12U + i] = (dataB >> (11U - i)) & 1U;
	}
	for (unsigned int i = 0U; i < 25U; i++)
		d[24U + i] = (c >> (24U - i)) & 1U;

	const unsigned int b0 = (d[0] << 6) | (d[1] << 5) | (d[2] << 4) | (d[3] << 3) | (d[37] << 2) | (d[38] << 1) | d[39];
	if (b0 >= 120U && b0 <= 123U)       // erasure
		return false;
	if (b0 == 126U || b0 == 127U)       // tone
		return false;
	const bool silence = (b0 == 124U || b0 == 125U);

	float f0;
	unsigned int L;
	if (silence) {
		f0 = 1.0F / 32.0F;
		L  = 14U;
	} else {
		f0 = AmbeW0table[b0];
		L  = (unsigned int)AmbeLtable[b0];
	}
	const float w0   = f0 * 2.0F * PI;
	const float unvc = 0.2046F / std::sqrt(w0);

	// Voicing.
	const unsigned int b1 = (d[4] << 4) | (d[5] << 3) | (d[6] << 2) | (d[7] << 1) | d[35];
	int Vl[57U];
	for (unsigned int l = 1U; l <= L; l++) {
		const int jl = int(float(l) * 16.0F * f0);
		Vl[l] = silence ? 0 : AmbeVuv[b1][jl];
	}

	// Gain.
	const unsigned int b2 = (d[8] << 4) | (d[9] << 3) | (d[10] << 2) | (d[11] << 1) | d[36];
	const float gamma = AmbeDg[b2] + 0.5F * m_gamma;

	// PRBA vectors.
	float Gm[9U];
	Gm[1] = 0.0F;
	const unsigned int b3 = (d[12] << 8) | (d[13] << 7) | (d[14] << 6) | (d[15] << 5) | (d[16] << 4) |
							(d[17] << 3) | (d[18] << 2) | (d[19] << 1) | d[40];
	Gm[2] = AmbePRBA24[b3][0];
	Gm[3] = AmbePRBA24[b3][1];
	Gm[4] = AmbePRBA24[b3][2];
	const unsigned int b4 = (d[20] << 6) | (d[21] << 5) | (d[22] << 4) | (d[23] << 3) | (d[41] << 2) | (d[42] << 1) | d[43];
	Gm[5] = AmbePRBA58[b4][0];
	Gm[6] = AmbePRBA58[b4][1];
	Gm[7] = AmbePRBA58[b4][2];
	Gm[8] = AmbePRBA58[b4][3];

	float Ri[9U];
	for (unsigned int i = 1U; i <= 8U; i++) {
		float sum = 0.0F;
		for (unsigned int m = 1U; m <= 8U; m++) {
			const float am = (m == 1U) ? 1.0F : 2.0F;
			sum += am * Gm[m] * std::cos((PI * float(m - 1U) * (float(i) - 0.5F)) / 8.0F);
		}
		Ri[i] = sum;
	}

	float Cik[5U][18U];
	const float rconst = 1.0F / (2.0F * std::sqrt(2.0F));
	for (unsigned int i = 1U; i <= 4U; i++) {
		Cik[i][1] = 0.5F * (Ri[2U * i - 1U] + Ri[2U * i]);
		Cik[i][2] = rconst * (Ri[2U * i - 1U] - Ri[2U * i]);
	}

	// HOC vectors.
	const unsigned int b5 = (d[24] << 4) | (d[25] << 3) | (d[26] << 2) | (d[27] << 1) | d[44];
	const unsigned int b6 = (d[28] << 3) | (d[29] << 2) | (d[30] << 1) | d[45];
	const unsigned int b7 = (d[31] << 3) | (d[32] << 2) | (d[33] << 1) | d[46];
	const unsigned int b8 = (d[34] << 2) | (d[47] << 1) | d[48];

	unsigned int Ji[5U];
	for (unsigned int i = 1U; i <= 4U; i++)
		Ji[i] = (unsigned int)AmbeLmprbl[L][i - 1U];

	const float* hoc[5U] = { nullptr, AmbeHOCb5[b5], AmbeHOCb6[b6], AmbeHOCb7[b7], AmbeHOCb8[b8] };
	for (unsigned int i = 1U; i <= 4U; i++) {
		for (unsigned int k = 3U; k <= Ji[i]; k++)
			Cik[i][k] = (k > 6U) ? 0.0F : hoc[i][k - 3U];
	}

	// Inverse DCT of each block gives the prediction residuals Tl.
	float Tl[57U];
	unsigned int l = 1U;
	for (unsigned int i = 1U; i <= 4U; i++) {
		const unsigned int ji = Ji[i];
		for (unsigned int j = 1U; j <= ji; j++) {
			float sum = 0.0F;
			for (unsigned int k = 1U; k <= ji; k++) {
				const float ak = (k == 1U) ? 1.0F : 2.0F;
				sum += ak * Cik[i][k] * std::cos((PI * float(k - 1U) * (float(j) - 0.5F)) / float(ji));
			}
			Tl[l++] = sum;
		}
	}

	// Predict from the previous frame's magnitudes.
	float* prev = m_log2Ml;
	if (L > m_L) {
		for (unsigned int n = m_L + 1U; n <= L; n++)
			prev[n] = prev[m_L];
	}
	prev[0] = prev[1];

	float flokl[57U], deltal[57U];
	unsigned int intkl[57U];
	float sum43 = 0.0F;
	for (unsigned int n = 1U; n <= L; n++) {
		flokl[n]  = (float(m_L) / float(L)) * float(n);
		intkl[n]  = (unsigned int)flokl[n];
		deltal[n] = flokl[n] - float(intkl[n]);
		sum43 += (1.0F - deltal[n]) * prev[intkl[n]] + deltal[n] * prev[intkl[n] + 1U];
	}
	sum43 = (0.65F / float(L)) * sum43;

	float sum42 = 0.0F;
	for (unsigned int n = 1U; n <= L; n++)
		sum42 += Tl[n];
	sum42 /= float(L);
	const float bigGamma = gamma - 0.5F * std::log2(float(L)) - sum42;

	float cur[57U];
	for (unsigned int n = 1U; n <= L; n++) {
		const float c1 = 0.65F * (1.0F - deltal[n]) * prev[intkl[n]];
		const float c2 = 0.65F * deltal[n] * prev[intkl[n] + 1U];
		cur[n] = Tl[n] + c1 + c2 - sum43 + bigGamma;
	}

	// Harmonic power, flat and A-weighted. Unvoiced bands are scaled as the
	// decoder scales them.
	float flat = 0.0F, weighted = 0.0F;
	for (unsigned int n = 1U; n <= L; n++) {
		float ml = std::exp2(cur[n]);
		if (Vl[n] == 0)
			ml *= unvc;
		const float p = ml * ml;
		flat     += p;
		weighted += p * aWeight(float(n) * f0 * 8000.0F);
	}
	m_flatDB     = 10.0F * std::log10(flat + 1.0E-20F);
	m_weightedDB = 10.0F * std::log10(weighted + 1.0E-20F);

	// This frame becomes the previous one.
	for (unsigned int n = 1U; n <= L; n++)
		m_log2Ml[n] = cur[n];
	m_gamma = gamma;
	m_L     = L;

	return true;
}

float CAMBESpectrum::getWeightedDB() const
{
	return m_weightedDB;
}

float CAMBESpectrum::getFlatDB() const
{
	return m_flatDB;
}

unsigned int CAMBESpectrum::getL() const
{
	return m_L;
}

float CAMBESpectrum::getLog2Ml(unsigned int l) const
{
	return (l < 57U) ? m_log2Ml[l] : 0.0F;
}
