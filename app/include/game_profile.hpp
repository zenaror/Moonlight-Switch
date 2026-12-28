// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app_cell.hpp"
#include "switch/GameProfiles.hpp"

namespace game {
using Start = std::function<void(const Launch&)>;
void addActions(AppCell& cell, const std::shared_ptr<const Host>& host, int app, int currentApp,
                const Start& start);
}
