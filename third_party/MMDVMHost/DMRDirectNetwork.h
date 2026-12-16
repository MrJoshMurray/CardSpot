/*
 *   Copyright (C) 2015,2016,2017,2018,2020,2021,2026 by Jonathan Naylor G4KLX and others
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

// Direct (Homebrew protocol) connection to a DMR Master, reinstated from the
// 2023 history (DMRDirectNetwork, removed in commit 391e382). It is a CDMRNetwork
// that logs in to the master (RPTL / RPTK / RPTC / RPTO) and keeps the link up
// with RPTPING, instead of talking to DMRGateway.

#if !defined(DMRDirectNetwork_H)
#define	DMRDirectNetwork_H

#include "DMRNetwork.h"

#if defined(USE_DMR) && defined(USE_DMR_DIRECT)

#include <string>

class CDMRDirectNetwork : public CDMRNetwork
{
public:
	CDMRDirectNetwork(const std::string& address, unsigned short port, const std::string& localAddress, unsigned short localPort, unsigned int id, const std::string& password, bool duplex, const char* version, bool slot1, bool slot2, bool debug);
	virtual ~CDMRDirectNetwork();

	void setOptions(const std::string& options);

	void setConfig(const std::string& callsign, unsigned int rxFrequency, unsigned int txFrequency, unsigned int power, unsigned int colorCode, float latitude, float longitude, int height, const std::string& location, const std::string& description, const std::string& url);

	virtual bool open();

	virtual bool write(const CDMRData& data);

	virtual bool writeRadioPosition(unsigned int id, const unsigned char* data);

	virtual bool writeTalkerAlias(unsigned int id, unsigned char type, const unsigned char* data);

	virtual void clock(unsigned int ms);

	virtual bool isConnected() const;

	virtual void close();

protected:
	virtual bool writePing();

private:
	std::string      m_password;
	const char*      m_version;

	enum class STATUS {
		WAITING_CONNECT,
		WAITING_LOGIN,
		WAITING_AUTHORISATION,
		WAITING_CONFIG,
		WAITING_OPTIONS,
		RUNNING
	};

	STATUS         m_status;
	CTimer         m_retryTimer;
	CTimer         m_timeoutTimer;
	unsigned char* m_salt;
	std::string    m_options;
	std::string    m_callsign;
	unsigned int   m_rxFrequency;
	unsigned int   m_txFrequency;
	unsigned int   m_power;
	unsigned int   m_colorCode;
	float          m_latitude;
	float          m_longitude;
	int            m_height;
	std::string    m_location;
	std::string    m_description;
	std::string    m_url;

	bool writeLogin();
	bool writeAuthorisation();
	bool writeOptions();
	bool writeConfig();

	void reconnect();
};

#endif

#endif
