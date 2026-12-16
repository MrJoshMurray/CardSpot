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

#include "DMRDirectNetwork.h"

#if defined(USE_DMR) && defined(USE_DMR_DIRECT)

#include "Utils.h"
#include "Log.h"

#include "mbedtls/sha256.h"

#include <cstdio>
#include <cassert>
#include <cstring>

// Same size as the receive buffer CDMRNetwork allocates.
static const unsigned int BUFFER_SIZE = 500U;

CDMRDirectNetwork::CDMRDirectNetwork(const std::string& address, unsigned short port, const std::string& localAddress, unsigned short localPort, unsigned int id, const std::string& password, bool duplex, const char* version, bool slot1, bool slot2, bool debug) :
CDMRNetwork(address, port, localAddress, localPort, id, duplex, slot1, slot2, debug),
m_password(password),
m_version(version),
m_status(STATUS::WAITING_CONNECT),
m_retryTimer(1000U, 10U),
m_timeoutTimer(1000U, 60U),
m_salt(nullptr),
m_options(),
m_callsign(),
m_rxFrequency(0U),
m_txFrequency(0U),
m_power(0U),
m_colorCode(0U),
m_latitude(0.0F),
m_longitude(0.0F),
m_height(0),
m_location(),
m_description(),
m_url()
{
	assert(!password.empty());

	m_salt = new unsigned char[sizeof(uint32_t)];
}

CDMRDirectNetwork::~CDMRDirectNetwork()
{
	delete[] m_salt;
}

void CDMRDirectNetwork::setOptions(const std::string& options)
{
	m_options = options;
}

void CDMRDirectNetwork::setConfig(const std::string& callsign, unsigned int rxFrequency, unsigned int txFrequency, unsigned int power, unsigned int colorCode, float latitude, float longitude, int height, const std::string& location, const std::string& description, const std::string& url)
{
	m_callsign    = callsign;
	m_rxFrequency = rxFrequency;
	m_txFrequency = txFrequency;
	m_power       = power;
	m_colorCode   = colorCode;
	m_latitude    = latitude;
	m_longitude   = longitude;
	m_height      = height;
	m_location    = location;
	m_description = description;
	m_url         = url;
}

bool CDMRDirectNetwork::open()
{
	if (m_addrLen == 0U) {
		LogError("DMR, Unable to resolve the address of the DMR Master");
		return false;
	}

	LogMessage("DMR, Opening DMR Network (direct to the master)");

	m_status = STATUS::WAITING_CONNECT;
	m_timeoutTimer.stop();

	// DMR Hotspot: log in straight away rather than after the first 10 s retry interval.
	if (m_socket.open(m_addr) && writeLogin())
		m_status = STATUS::WAITING_LOGIN;

	m_retryTimer.start();

	return true;
}

bool CDMRDirectNetwork::write(const CDMRData& data)
{
	if (m_status != STATUS::RUNNING)
		return false;

	return CDMRNetwork::write(data);
}

bool CDMRDirectNetwork::writeRadioPosition(unsigned int id, const unsigned char* data)
{
	if (m_status != STATUS::RUNNING)
		return false;

	return CDMRNetwork::writeRadioPosition(id, data);
}

bool CDMRDirectNetwork::writeTalkerAlias(unsigned int id, unsigned char type, const unsigned char* data)
{
	if (m_status != STATUS::RUNNING)
		return false;

	return CDMRNetwork::writeTalkerAlias(id, type, data);
}

bool CDMRDirectNetwork::isConnected() const
{
	return m_status == STATUS::RUNNING;
}

void CDMRDirectNetwork::close()
{
	LogMessage("DMR, Closing DMR Network");

	if (m_status == STATUS::RUNNING) {
		unsigned char buffer[9U];
		::memcpy(buffer + 0U, "RPTCL", 5U);
		::memcpy(buffer + 5U, m_id, 4U);
		CDMRNetwork::write(buffer, 9U);
	}

	m_socket.close();

	m_retryTimer.stop();
	m_timeoutTimer.stop();
	m_status = STATUS::WAITING_CONNECT;
}

void CDMRDirectNetwork::reconnect()
{
	m_socket.close();

	m_rxData.clear();
	m_status = STATUS::WAITING_CONNECT;
	m_timeoutTimer.stop();
	m_retryTimer.start();
}

void CDMRDirectNetwork::clock(unsigned int ms)
{
	m_retryTimer.clock(ms);
	if (m_retryTimer.isRunning() && m_retryTimer.hasExpired()) {
		switch (m_status) {
		case STATUS::WAITING_CONNECT:
			if (m_socket.open(m_addr)) {
				if (writeLogin())
					m_status = STATUS::WAITING_LOGIN;
			}
			break;
		case STATUS::WAITING_LOGIN:
			writeLogin();
			break;
		case STATUS::WAITING_AUTHORISATION:
			writeAuthorisation();
			break;
		case STATUS::WAITING_OPTIONS:
			writeOptions();
			break;
		case STATUS::WAITING_CONFIG:
			writeConfig();
			break;
		case STATUS::RUNNING:
			writePing();
			break;
		default:
			break;
		}

		m_retryTimer.start();
	}

	// The socket is only open once the first login has been sent.
	if (m_status != STATUS::WAITING_CONNECT) {
		sockaddr_storage address;
		unsigned int addrlen;
		int length = m_socket.read(m_buffer, BUFFER_SIZE, address, addrlen);
		if (length < 0) {
			LogError("DMR, Socket has failed, retrying connection to the master");
			reconnect();
			return;
		}

		if (length > 0) {
			if (!CUDPSocket::match(m_addr, address)) {
				LogMessage("DMR, packet received from an invalid source");
				return;
			}

			if (m_debug)
				CUtils::dump(1U, "DMR, Network Received", m_buffer, length);

			if (::memcmp(m_buffer, "DMRD", 4U) == 0) {
				if (m_enabled) {
					unsigned char len = length;
					m_rxData.addData(&len, 1U);
					m_rxData.addData(m_buffer, len);
				}
			} else if (::memcmp(m_buffer, "MSTNAK", 6U) == 0) {
				if (m_status == STATUS::RUNNING) {
					LogWarning("DMR, Login to the master has failed, retrying login ...");
					m_status = STATUS::WAITING_LOGIN;
					m_timeoutTimer.start();
					m_retryTimer.start();
				} else {
					LogError("DMR, Login to the master has failed, retrying network ...");
					reconnect();
					return;
				}
			} else if (::memcmp(m_buffer, "RPTACK", 6U) == 0) {
				switch (m_status) {
				case STATUS::WAITING_LOGIN:
					LogDebug("DMR, Sending authorisation");
					::memcpy(m_salt, m_buffer + 6U, sizeof(uint32_t));
					writeAuthorisation();
					m_status = STATUS::WAITING_AUTHORISATION;
					m_timeoutTimer.start();
					m_retryTimer.start();
					break;
				case STATUS::WAITING_AUTHORISATION:
					LogDebug("DMR, Sending configuration");
					writeConfig();
					m_status = STATUS::WAITING_CONFIG;
					m_timeoutTimer.start();
					m_retryTimer.start();
					break;
				case STATUS::WAITING_CONFIG:
					if (m_options.empty()) {
						LogMessage("DMR, Logged into the master successfully");
						m_status = STATUS::RUNNING;
					} else {
						LogDebug("DMR, Sending options");
						writeOptions();
						m_status = STATUS::WAITING_OPTIONS;
					}
					m_timeoutTimer.start();
					m_retryTimer.start();
					break;
				case STATUS::WAITING_OPTIONS:
					LogMessage("DMR, Logged into the master successfully");
					m_status = STATUS::RUNNING;
					m_timeoutTimer.start();
					m_retryTimer.start();
					break;
				default:
					break;
				}
			} else if (::memcmp(m_buffer, "MSTCL", 5U) == 0) {
				LogError("DMR, Master is closing down");
				reconnect();
				return;
			} else if (::memcmp(m_buffer, "MSTPONG", 7U) == 0) {
				m_timeoutTimer.start();
			} else if (::memcmp(m_buffer, "RPTSBKN", 7U) == 0) {
				m_beacon = true;
			} else {
				CUtils::dump("DMR, Unknown packet from the master", m_buffer, length);
			}
		}
	}

	m_timeoutTimer.clock(ms);
	if (m_timeoutTimer.isRunning() && m_timeoutTimer.hasExpired()) {
		LogError("DMR, Connection to the master has timed out, retrying connection");
		reconnect();
	}
}

bool CDMRDirectNetwork::writeLogin()
{
	unsigned char buffer[8U];

	::memcpy(buffer + 0U, "RPTL", 4U);
	::memcpy(buffer + 4U, m_id, 4U);

	return CDMRNetwork::write(buffer, 8U);
}

bool CDMRDirectNetwork::writeAuthorisation()
{
	size_t size = m_password.size();

	unsigned char* in = new unsigned char[size + sizeof(uint32_t)];
	::memcpy(in, m_salt, sizeof(uint32_t));
	for (size_t i = 0U; i < size; i++)
		in[i + sizeof(uint32_t)] = m_password.at(i);

	unsigned char out[40U];
	::memcpy(out + 0U, "RPTK", 4U);
	::memcpy(out + 4U, m_id, 4U);

	::mbedtls_sha256(in, size + sizeof(uint32_t), out + 8U, 0);

	delete[] in;

	return CDMRNetwork::write(out, 40U);
}

bool CDMRDirectNetwork::writeOptions()
{
	char buffer[300U];

	::memcpy(buffer + 0U, "RPTO", 4U);
	::memcpy(buffer + 4U, m_id, 4U);
	::snprintf(buffer + 8U, sizeof(buffer) - 8U, "%s", m_options.c_str());

	return CDMRNetwork::write((unsigned char*)buffer, (unsigned int)::strlen(buffer + 8U) + 8U);
}

bool CDMRDirectNetwork::writeConfig()
{
	// The slots to offer: '4' means simplex (DMO) hotspot.
	char slots = '4';
	if (m_duplex) {
		if (m_slot1 && m_slot2)
			slots = '3';
		else if (m_slot1 && !m_slot2)
			slots = '1';
		else if (!m_slot1 && m_slot2)
			slots = '2';
		else
			slots = '0';
	}

	const char* software = m_duplex ? "MMDVM_ESP32" : "MMDVM_ESP32_DMO";

	char buffer[400U];

	::memcpy(buffer + 0U, "RPTC", 4U);
	::memcpy(buffer + 4U, m_id, 4U);

	char latitude[20U];
	::snprintf(latitude, sizeof(latitude), "%08f", m_latitude);

	char longitude[20U];
	::snprintf(longitude, sizeof(longitude), "%09f", m_longitude);

	unsigned int power = m_power;
	if (power > 99U)
		power = 99U;

	int height = m_height;
	if (height > 999)
		height = 999;

	::snprintf(buffer + 8U, sizeof(buffer) - 8U, "%-8.8s%09u%09u%02u%02u%8.8s%9.9s%03d%-20.20s%-19.19s%c%-124.124s%-40.40s%-40.40s", m_callsign.c_str(),
		m_rxFrequency, m_txFrequency, power, m_colorCode, latitude, longitude, height, m_location.c_str(),
		m_description.c_str(), slots, m_url.c_str(), m_version, software);

	return CDMRNetwork::write((unsigned char*)buffer, 302U);
}

bool CDMRDirectNetwork::writePing()
{
	unsigned char buffer[11U];

	::memcpy(buffer + 0U, "RPTPING", 7U);
	::memcpy(buffer + 7U, m_id, 4U);

	return CDMRNetwork::write(buffer, 11U);
}

#endif
