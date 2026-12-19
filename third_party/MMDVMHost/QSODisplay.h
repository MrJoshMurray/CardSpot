/*
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 */

// CardSpot: stands in for upstream's DisplayDriver. Upstream MMDVMHost publishes its call events over MQTT
// and a separate DisplayDriver turns them into MMDVM_QSO_INFO (0x91) frames for a modem with its own screen.
// Here there is no broker, so this turns the same JSON events into those frames in process. A bridge with
// an OLED (the ESP32-S3 bridge) draws them; an MMDVM_HS hat accepts and ignores them.

#if !defined(QSODISPLAY_H)
#define	QSODISPLAY_H

#include <string>

typedef void (*QSOInfoWriter)(const unsigned char* data, unsigned int length);

// Called on the host's thread with each "json" event; writes a frame through writer when the event is
// the start of a call, a page, or the return to idle (the idle text below).
// The bottom line of the idle screen, such as "DMR 434.0000 MHz". Set before the host opens the modem.
void QSODisplaySetIdleText(const std::string& text);

void QSODisplayEvent(const std::string& text, QSOInfoWriter writer);

#endif
