/*
 *   Copyright (C) 2022,2023,2025 by Jonathan Naylor G4KLX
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

// CardSpot: an in-process stand-in for upstream's MQTT client (see MQTTConnection.h).

#include "MQTTConnection.h"
#include "QSODisplay.h"

#include <atomic>
#include <cassert>
#include <cstring>

namespace {
std::atomic<MMDVMHostEventSink> s_sink{nullptr};
std::atomic<void*>              s_context{nullptr};
}

void MMDVMHostSetEventSink(MMDVMHostEventSink sink, void* context)
{
	s_context = context;
	s_sink    = sink;
}

CMQTTConnection::CMQTTConnection(const std::string&, unsigned short, const std::string&, const bool, const std::string&, const std::string&, const std::vector<std::pair<std::string, void (*)(const unsigned char*, unsigned int)>>& subs, unsigned int, MQTT_QOS) :
m_open(false),
m_qsoInfo(nullptr)
{
	// The host's "qso-info" handler queues a QSO frame for the modem: QSODisplay feeds it the calls.
	for (const auto& sub : subs) {
		if (sub.first == "qso-info")
			m_qsoInfo = sub.second;
	}
}

CMQTTConnection::~CMQTTConnection()
{
	close();
}

bool CMQTTConnection::open()
{
	m_open = true;
	return true;
}

bool CMQTTConnection::publish(const char* topic, const char* text)
{
	assert(topic != nullptr);
	assert(text != nullptr);

	if (!m_open)
		return false;

	MMDVMHostEventSink sink = s_sink;
	if (sink != nullptr)
		sink(topic, text, s_context);

	if (m_qsoInfo != nullptr && ::strcmp(topic, "json") == 0)
		QSODisplayEvent(text, m_qsoInfo);

	return true;
}

bool CMQTTConnection::publish(const char* topic, const std::string& text)
{
	return publish(topic, text.c_str());
}

bool CMQTTConnection::publish(const char*, const unsigned char*, unsigned int)
{
	// Binary topics (an external display's frames) have no use here.
	return m_open;
}

void CMQTTConnection::close()
{
	m_open = false;
}
