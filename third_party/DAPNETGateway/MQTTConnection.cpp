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

// CardSpot: the gateway's in-process stand-in for its MQTT client (see MQTTConnection.h).

#include "MQTTConnection.h"

// In the app (hotspot_engine.cpp). "gateway" says which gateway wrote it; topic is "log", "json" or "response".
void CardSpotGatewayEvent(const char* gateway, const char* topic, const char* text);

CMQTTConnection::CMQTTConnection(const std::string&, unsigned short, const std::string&, const bool, const std::string&, const std::string&, const std::vector<std::pair<std::string, void (*)(const unsigned char*, unsigned int)>>&, unsigned int, MQTT_QOS) :
m_open(false)
{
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

bool CMQTTConnection::publish(const char* topic, const char* text, bool)
{
	if (!m_open || topic == nullptr || text == nullptr)
		return false;

	CardSpotGatewayEvent("DAPNET", topic, text);
	return true;
}

bool CMQTTConnection::publish(const char* topic, const std::string& text, bool retain)
{
	return publish(topic, text.c_str(), retain);
}

bool CMQTTConnection::publish(const char*, const unsigned char*, unsigned int, bool)
{
	return m_open;
}

void CMQTTConnection::close()
{
	m_open = false;
}
