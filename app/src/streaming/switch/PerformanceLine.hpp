// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "StreamTools.hpp"
#include <fmt/format.h>
#include <iterator>
#include <optional>
#include <string>

namespace vplus {
struct PerformanceLine {
    std::optional<double> shown, received, low, target, video, host, rtt, decode;

    std::string format(unsigned fields, const std::string& targetLabel,
                       const std::string& videoLabel) const {
        std::string line;
        auto out = std::back_inserter(line);
        auto number = [&](const std::optional<double>& x, int digits) {
            if (x) fmt::format_to(out, "{:.{}f}", *x, digits);
            else line += "–";
        };
        number(shown, 0);
        line += " FPS";
        if (fields & Received) { line += "   RX "; number(received, 0); }
        if (fields & Low) { line += "   1% low "; number(low, 1); }
        if (fields & Rates) {
            line += "   " + targetLabel + " ";
            number(target, 1);
            line += "   " + videoLabel + " ";
            number(video, 1);
            line += " Mbps";
        }
        if (fields & Host) { line += "   PC "; number(host, 1); line += " ms"; }
        if (fields & Network) { line += "   RTT "; number(rtt, 0); line += " ms"; }
        if (fields & Decode) { line += "   Dec "; number(decode, 1); line += " ms"; }
        return line;
    }
};
}
