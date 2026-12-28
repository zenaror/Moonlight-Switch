// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Bitrate.hpp"
#include <vector>
namespace foundation {
struct Display {
    std::string label, query;
    bool primary = false;
};
std::vector<Display> parseDisplays(const std::string& body);
std::vector<Display> listDisplays(const Endpoint& host);
}
