/*
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 */

// CardSpot: see QSODisplay.h. The frame layouts are the ones CModem::write*Info sends (mode byte first,
// without the 0xE0, length and 0x91 that CModem::writeQSOInfo adds).

#include "QSODisplay.h"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>

#include <cstdio>
#include <cstring>

namespace {

const unsigned char MODE_DMR    = 2U;
const unsigned char MODE_P25    = 4U;
const unsigned char MODE_POCSAG = 6U;
const unsigned char MODE_IP     = 250U;

// The source of a call: the callsign from the ID list when there is one, else the ID.
std::string source(const nlohmann::json& event)
{
	std::string info = event.value("src_info", "");
	if (info.empty())
		info = std::to_string(event.value("src_id", 0));
	return info;
}

// Right aligned in width characters, as MMDVMHost's "%20.20s" does; the bridge trims the spaces.
void field(unsigned char* out, unsigned int width, const std::string& text)
{
	char buffer[32U];
	::snprintf(buffer, sizeof(buffer), "%*.*s", int(width), int(width), text.c_str());
	::memcpy(out, buffer, width);
}

char how(const nlohmann::json& event)
{
	return event.value("source", "") == "network" ? 'N' : 'R';
}

bool starts(const nlohmann::json& event)
{
	const std::string action = event.value("action", "");
	return action == "start" || action == "late_entry";
}

void writeDMR(const nlohmann::json& event, QSOInfoWriter writer)
{
	if (!starts(event))
		return;

	unsigned char data[44U];
	data[0U] = MODE_DMR;
	data[1U] = (unsigned char)event.value("slot", 0);
	field(data + 2U, 20U, source(event));
	data[22U] = event.value("group", "yes") == "yes" ? 'G' : 'I';
	field(data + 23U, 20U, std::to_string(event.value("dst_id", 0)));
	data[43U] = how(event);
	writer(data, sizeof(data));
}

void writeP25(const nlohmann::json& event, QSOInfoWriter writer)
{
	if (!starts(event))
		return;

	unsigned char data[28U];
	data[0U] = MODE_P25;
	field(data + 1U, 20U, source(event));
	data[21U] = event.value("group", "yes") == "yes" ? 'G' : 'I';
	char dest[8U];
	::snprintf(dest, sizeof(dest), "%05u", unsigned(event.value("dst_id", 0)) % 100000U);
	::memcpy(data + 22U, dest, 5U);
	data[27U] = how(event);
	writer(data, sizeof(data));
}

// DAPNET's own traffic (time sync, Skyper rubrics and news), as hidden from CardSpot's page list.
bool systemPage(unsigned int ric, const std::string& text)
{
	switch (ric) {
	case 8U: case 200U: case 208U: case 216U: case 224U: case 2504U: case 4512U: case 4520U:
		return true;
	default:
		break;
	}
	return text.rfind("YYYYMMDDHHMMSS", 0U) == 0U || text.rfind("XTIME=", 0U) == 0U;
}

void writePOCSAG(const nlohmann::json& event, QSOInfoWriter writer)
{
	if (event.value("functional", "") == "end")
		return;

	const unsigned int ric = event.value("ric", 0U);
	const std::string message = event.value("message", "");
	if (systemPage(ric, message))
		return;

	unsigned char data[250U];
	data[0U] = MODE_POCSAG;
	char number[16U];
	::snprintf(number, sizeof(number), "%07u", ric % 10000000U);
	::memcpy(data + 1U, number, 7U);
	const size_t length = message.size() < sizeof(data) - 8U ? message.size() : sizeof(data) - 8U;
	::memcpy(data + 8U, message.data(), length);
	writer(data, (unsigned int)(length + 8U));
}

// The first IPv4 address on an interface that is up, other than loopback.
std::string address()
{
	struct ifaddrs* list = nullptr;
	if (::getifaddrs(&list) != 0)
		return std::string();

	std::string found;
	for (struct ifaddrs* entry = list; entry != nullptr && found.empty(); entry = entry->ifa_next) {
		if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET)
			continue;
		if ((entry->ifa_flags & IFF_UP) == 0U || (entry->ifa_flags & IFF_LOOPBACK) != 0U)
			continue;
		char text[INET_ADDRSTRLEN];
		const struct sockaddr_in* in = reinterpret_cast<const struct sockaddr_in*>(entry->ifa_addr);
		if (::inet_ntop(AF_INET, &in->sin_addr, text, sizeof(text)) != nullptr)
			found = text;
	}

	::freeifaddrs(list);
	return found;
}

void writeIdle(QSOInfoWriter writer)
{
	const std::string ip = address();
	if (ip.empty())
		return;

	unsigned char data[32U];
	data[0U] = MODE_IP;
	const size_t length = ip.size() < sizeof(data) - 1U ? ip.size() : sizeof(data) - 1U;
	::memcpy(data + 1U, ip.data(), length);
	writer(data, (unsigned int)(length + 1U));
}

}

void QSODisplayEvent(const std::string& text, QSOInfoWriter writer)
{
	if (writer == nullptr)
		return;

	const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
	if (json.is_discarded() || !json.is_object())
		return;

	if (json.contains("DMR") && json["DMR"].is_object())
		writeDMR(json["DMR"], writer);
	else if (json.contains("P25") && json["P25"].is_object())
		writeP25(json["P25"], writer);
	else if (json.contains("POCSAG") && json["POCSAG"].is_object())
		writePOCSAG(json["POCSAG"], writer);
	else if (json.contains("MMDVM") && json["MMDVM"].is_object() && json["MMDVM"].value("mode", "") == "idle")
		writeIdle(writer);
}
