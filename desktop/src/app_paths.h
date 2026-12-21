/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QString>

namespace desktop {

// Where CardSpot keeps its files: settings.conf, the generated ini files, DMRIds.dat, P25Hosts.json and
// hotspot.log. On Linux this is ~/.config/cardspot, the same as on the Cardputer, so a settings.conf can be copied
// straight across. On macOS it is ~/Library/Application Support/CardSpot.
QString config_dir();

// A file or folder installed with the app (relative to the data folder, e.g. "data/DMRIds.dat"), looked for beside
// the executable, in the install prefix and, for a build that has not been installed, in the source tree. Empty if
// it is not found.
QString asset_path(const QString& relative);

} // namespace desktop
