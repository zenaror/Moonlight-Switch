// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include <borealis.hpp>

void placeSwitchStatus(brls::AppletFrame* frame);
#endif
