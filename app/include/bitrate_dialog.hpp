// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../src/foundation/Abr.hpp"
#include <functional>

void showBitrateDialog(const foundation::AbrState& state, int saved,
                       const std::function<void(int)>& apply);
