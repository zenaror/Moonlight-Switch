// SPDX-License-Identifier: GPL-3.0-or-later
// Foundation fecControlVersion 1, interoperable with qiin2333/moonlight-common-c.
// Negotiation precedes worker startup. Only the video thread updates lastBlock,
// and only the existing control ping thread generates summaries.
#include "FoundationFec.h"
#include <stdatomic.h>

static atomic_bool active;
static atomic_bool requestAutomatic;
static atomic_uint percentage;
static atomic_uint frameGaps;
// The high word holds at most 1,000,000 data packets per report. Keep the
// gap marker in the same snapshot so it cannot migrate to another window.
#define UNKNOWN_LOSS (UINT64_C(1) << 63)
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
    frameGaps = 0;
    percentage = 0;
    active = supported;
}

bool foundationFecActive(void) { return atomic_load_explicit(&active, memory_order_relaxed); }
unsigned foundationFecPercentage(void) { return atomic_load_explicit(&percentage, memory_order_relaxed); }
uint64_t foundationFecReadWindow(bool* hasGap) {
    uint64_t snapshot = atomic_load_explicit(&window, memory_order_relaxed);
    if (hasGap) *hasGap = (snapshot & UNKNOWN_LOSS) != 0;
    return snapshot & ~UNKNOWN_LOSS;
}
uint64_t foundationFecWindow(void) { return foundationFecReadWindow(0); }
uint32_t foundationFecFrameGaps(void) { return atomic_load_explicit(&frameGaps, memory_order_relaxed); }
int foundationFecSessionLoss(void) { return atomic_load_explicit(&sessionLoss, memory_order_relaxed); }

// A zero sample records the frame index of a skipped block without adding
// packets to either counter or reusing the previous block's percentage.
static void observe(uint32_t frame, unsigned block, uint64_t sample, unsigned pct) {
    uint64_t key = ((uint64_t)frame << 8) | block;
    if (key == lastBlock || block > 3) return;
    uint32_t advance = lastBlock == UINT64_MAX ? 1 : frame - (uint32_t)(lastBlock >> 8);
    // The RTP queue delivers blocks in order. Ignore stale blocks, including
    // around the 32-bit frame counter rollover.
    if (advance > INT32_MAX || (!advance && key < lastBlock)) return;
    lastBlock = key;
    if (sample) atomic_store_explicit(&percentage, pct, memory_order_relaxed);
    if (advance <= 1 && sample) {
        atomic_fetch_add_explicit(&pending, sample, memory_order_relaxed);
        return;
    }
    if (advance > 1) atomic_fetch_add_explicit(&frameGaps, advance - 1, memory_order_relaxed);
    uint64_t old = atomic_load_explicit(&pending, memory_order_relaxed);
    while (!atomic_compare_exchange_weak_explicit(&pending, &old, (old + sample) | UNKNOWN_LOSS,
                                                   memory_order_relaxed, memory_order_relaxed)) {}
}

void foundationFecBlock(uint32_t frame, unsigned block, unsigned data, unsigned received, unsigned pct) {
    if (!data || data > 1023 || received > data) return;
    // One exchange must collect the numerator and denominator together.
    observe(frame, block, ((uint64_t)data << 32) | (data - received), pct);
}

void foundationFecBlockGap(uint32_t frame, unsigned block) {
    observe(frame, block, 0, 0);
}

bool foundationFecSummary(uint64_t nowMs, uint32_t words[3]) {
    if (lastTime == UINT64_MAX || nowMs < lastTime) lastTime = nowMs;
    if (nowMs - lastTime < 1000) return false;
    lastTime = nowMs;
    // As in Moonlight V+, number observation intervals even when a summary
    // cannot be sent. Foundation v1 recognizes discontinuities in sequence.
    ++sequence;
    uint64_t snapshot = atomic_exchange_explicit(&pending, 0, memory_order_relaxed);
    uint64_t counts = snapshot & ~UNKNOWN_LOSS;
    if ((counts >> 32) > 1000000 || (uint32_t)counts > (counts >> 32)) counts = 0;
    atomic_store_explicit(&window, counts | (snapshot & UNKNOWN_LOSS), memory_order_relaxed);
    if (!counts) return false;
    words[0] = sequence;
    words[1] = counts >> 32;
    words[2] = (uint32_t)counts;
    // Accumulate once per report on the existing control thread. A quiet
    // desktop window must not count as much as a high-motion video window.
    observed += words[1];
    missing += words[2];
    atomic_store_explicit(&sessionLoss, (int)((missing * 10000 + observed / 2) / observed),
                          memory_order_relaxed);
    // If a whole frame or block vanished, its size is unknown. Keep the measured
    // totals locally but never tell the host that this interval was clean.
    return !(snapshot & UNKNOWN_LOSS) || words[2] != 0;
}
