// CardSpot desktop: pairing the Bluetooth bridge on Linux, from inside CardSpot.
//
// The bridge only talks to a paired computer, and pairs with a passkey (123456 unless changed). On Linux nothing
// asks for it reliably when an app connects, so CardSpot pairs through BlueZ itself: it registers its own pairing
// agent on the system D-Bus, which answers the passkey, then asks BlueZ to pair and trust the bridge. No bluetoothctl
// and no desktop wizard needed.
#pragma once

#include <QString>

#include <functional>

class QWidget;

namespace bluez {

// True where this works: Linux with BlueZ running on the system bus.
bool available();

// Whether BlueZ has the device at `address` paired (false if it doesn't know it).
bool paired(const QString& address);

// Pairs the device at `address` (which BlueZ must have seen, as a scan does) and trusts it. The remembered passkey is
// tried first; if the bridge refuses it, the user is asked for the passkey in a dialog over `parent`. Calls done() on
// the GUI thread with "" once paired, or with why not. Call from the GUI thread.
void pair(const QString& address, const QString& name, QWidget* parent, std::function<void(const QString& error)> done);

} // namespace bluez
