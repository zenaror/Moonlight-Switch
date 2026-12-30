// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <thread>

namespace headset {
enum State { Off, Muted, Live };
State state();
void select(State state);
void stop();
bool failed();
unsigned sentPackets();
unsigned inputPeak();
unsigned outputPeak();
int gainDb();
void setGainDb(int value);
}
