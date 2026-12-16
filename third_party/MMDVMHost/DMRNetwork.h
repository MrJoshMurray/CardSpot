/*
 *   Copyright (C) 2015,2016,2017,2018,2020,2021,2023,2026 by Jonathan Naylor G4KLX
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
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#if !defined(DMRNetwork_H)
#define	DMRNetwork_H

#include "UDPSocket.h"
#include "Timer.h"
#include "RingBuffer.h"
#include "DMRData.h"
#include "Defines.h"

#if defined(USE_DMR)

#include <string>
#include <cstdint>
#include <random>

class CDMRNetwork
{
public:
	CDMRNetwork(const std::string& gatewayAddress, unsigned short gatewayPort, const std::string& localAddress, unsigned short localPort, unsigned int id, bool duplex, bool slot1, bool slot2, bool debug);
	virtual ~CDMRNetwork();

	virtual bool open();

	virtual void enable(bool enabled);

	virtual bool read(CDMRData& data, TrunkingCommandParameters& command);

	virtual bool write(const CDMRData& data);

	virtual bool writeRadioPosition(unsigned int id, const unsigned char* data);

	virtual bool writeTalkerAlias(unsigned int id, unsigned char type, const unsigned char* data);

	virtual bool wantsBeacon();

	virtual void clock(unsigned int ms);

	virtual bool isConnected() const;

	virtual void close();

// Protected (not private) so that CDMRDirectNetwork can build on it.
protected: 
	std::string      m_addressStr;
	sockaddr_storage m_addr;
	unsigned int     m_addrLen;
	unsigned short   m_port;
	uint8_t*         m_id;
	bool             m_duplex;
	bool             m_debug;
	CUDPSocket       m_socket;
	bool             m_enabled;
	bool             m_slot1;
	bool             m_slot2;
	unsigned char*   m_buffer;
	uint32_t*        m_streamId;
	CRingBuffer<unsigned char> m_rxData;
	bool             m_beacon;
	std::mt19937     m_random;
	CTimer           m_pingTimer;

	virtual bool writePing();

	bool write(const unsigned char* data, unsigned int length);
};

#endif

#endif
