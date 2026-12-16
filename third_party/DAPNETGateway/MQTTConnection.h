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

// CardSpot: replaces the gateway's MQTT client. Same interface (renamed by cardspot_dapnet_rename.h), but every publish()
// goes to the app through CardSpotGatewayEvent() (in the app, not renamed). No broker, no libmosquitto.

#if !defined(MQTTPUBLISHER_H)
#define	MQTTPUBLISHER_H

#include <vector>
#include <string>

enum class MQTT_QOS : int {
	AT_MODE_ONCE  = 0,
	AT_LEAST_ONCE = 1,
	EXACTLY_ONCE  = 2
};

class CMQTTConnection {
public:
	CMQTTConnection(const std::string& host, unsigned short port, const std::string& name, const bool authEnabled, const std::string& username, const std::string& password, const std::vector<std::pair<std::string, void (*)(const unsigned char*, unsigned int)>>& subs, unsigned int keepalive, MQTT_QOS qos = MQTT_QOS::EXACTLY_ONCE);
	~CMQTTConnection();

	bool open();

	bool publish(const char* topic, const char* text, bool retain = false);
	bool publish(const char* topic, const std::string& text, bool retain = false);
	bool publish(const char* topic, const unsigned char* data, unsigned int len, bool retain = false);

	void close();

private:
	bool m_open;
};

#endif
