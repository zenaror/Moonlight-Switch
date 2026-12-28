// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Bitrate.hpp"
#include <vector>
namespace foundation {
struct Command {
    std::string id, label;
};
std::vector<Command> parseCommands(const std::string& json);
size_t matchCommand(const std::vector<Command>& current, const Command& confirmed);
std::string commandPath(const std::vector<Command>& list, size_t index);
bool commandAcknowledged(const std::string& xml);
bool submitCommand(const Endpoint& endpoint, const std::vector<Command>& list, size_t index);
}
