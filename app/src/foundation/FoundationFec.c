// SPDX-License-Identifier: GPL-3.0-or-later
// Foundation fecControlVersion 1, interoperable with qiin2333/moonlight-common-c.
// Negotiation precedes worker startup. Only the video thread updates lastBlock,
// and only the existing control ping thread generates summaries.
#include "FoundationFec.h"
#include <stdatomic.h>

static atomic_bool active;
static atomic_bool requestAutomatic;
static atomic_uint percentage;
static _Atomic uint64_t pending, window;
static uint64_t lastBlock, lastTime;
static uint64_t observed, missing;
static atomic_int sessionLoss = -1;
static uint32_t sequence;

void foundationFecRequest(bool automatic) { requestAutomatic = automatic; }

const char* foundationFecPreference(void) {
    // Foundation v1 and Moonlight V+ use -2 to respect the host setting
    // and -1 to request automatic protection independently of that setting.
    return requestAutomatic ? "-1" : "-2";
}

void foundationFecConfigure(bool supported) {
    lastBlock = UINT64_MAX;
    lastTime = UINT64_MAX;
    sequence = 0;
    observed = missing = 0;
    sessionLoss = -1;
    pending = window = 0;
    percentage = 0;
    active = supported;
}

bool foundationFecActive(void) { return atomic_load_explicit(&active, memory_order_relaxed); }
unsigned foundationFecPercentage(void) { return atomic_load_explicit(&percentage, memory_order_relaxed); }
uint64_t foundationFecWindow(void) { return atomic_load_explicit(&window, memory_order_relaxed); }
int foundationFecSessionLoss(void) { return atomic_load_explicit(&sessionLoss, memory_order_relaxed); }

void foundationFecBlock(uint32_t frame, unsigned block, unsigned data, unsigned received, unsigned pct) {
    uint64_t key = ((uint64_t)frame << 8) | block;
    if (key == lastBlock || !data || data > 1023 || received > data || block > 3) return;
    lastBlock = key;
    atomic_store_explicit(&percentage, pct, memory_order_relaxed);
    // One exchange must collect the numerator and denominator together.
    atomic_fetch_add_explicit(&pending, ((uint64_t)data << 32) | (data - received), memory_order_relaxed);
}

bool foundationFecSummary(uint64_t nowMs, uint32_t words[3]) {
    if (lastTime == UINT64_MAX || nowMs < lastTime) lastTime = nowMs;
    if (nowMs - lastTime < 1000) return false;
    lastTime = nowMs;
    uint64_t counts = atomic_exchange_explicit(&pending, 0, memory_order_relaxed);
    if ((counts >> 32) > 1000000 || (uint32_t)counts > (counts >> 32)) counts = 0;
    atomic_store_explicit(&window, counts, memory_order_relaxed);
    if (!counts) return false;
    words[0] = ++sequence;
    words[1] = counts >> 32;
    words[2] = (uint32_t)counts;
    // Accumulate once per report on the existing control thread. A quiet
    // desktop window must not count as much as a high-motion video window.
    observed += words[1];
    missing += words[2];
    atomic_store_explicit(&sessionLoss, (int)((missing * 10000 + observed / 2) / observed),
                          memory_order_relaxed);
    return true;
}
