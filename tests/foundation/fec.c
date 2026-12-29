#include "../../app/src/foundation/FoundationFec.h"
#include <assert.h>
#include <string.h>
static bool hasGap(void) {
    bool gap;
    uint64_t copy = foundationFecReadWindow(&gap);
    assert(copy == foundationFecWindow());
    return gap;
}
int main(void) {
    uint32_t out[3];
    assert(!strcmp(foundationFecPreference(), "-2"));
    foundationFecRequest(true);
    foundationFecConfigure(true);
    assert(!strcmp(foundationFecPreference(), "-1"));
    assert(foundationFecActive());
    assert(foundationFecSessionLoss() == -1);
    assert(!foundationFecSummary(100, out));
    foundationFecBlock(1,0,12,10,20);
    foundationFecBlock(1,0,12,10,20);
    foundationFecBlock(1,1,8,8,15);
    foundationFecBlock(2,0,4,5,10);
    assert(foundationFecSummary(1100,out));
    assert(out[0]==1 && out[1]==20 && out[2]==2);
    assert(foundationFecSessionLoss() == 1000);
    assert(foundationFecPercentage()==15);
    assert(!foundationFecSummary(2100,out));
    assert(foundationFecSessionLoss() == 1000 && !foundationFecWindow());
    // Minimum parity on small blocks can put the wire field above 100.
    // The invalid frame 2 sample above did not advance the tracker.
    foundationFecBlock(2,0,1,1,101);
    assert(foundationFecPercentage()==101);
    assert(foundationFecSummary(3100,out));
    assert(out[0]==3 && out[1]==1 && out[2]==0);
    assert(foundationFecSessionLoss() == 952); // 2 / 21, not (10% + 0%) / 2
    assert(foundationFecWindow()==((uint64_t)1 << 32));
    // No old sequence number, counters or duplicate block key on reconnect.
    foundationFecRequest(false);
    foundationFecConfigure(true);
    assert(!strcmp(foundationFecPreference(), "-2"));
    assert(!foundationFecPercentage() && !foundationFecWindow());
    assert(foundationFecSessionLoss() == -1);
    assert(!foundationFecSummary(3101,out));
    foundationFecBlock(3,0,4,3,20);
    assert(foundationFecSummary(4101,out));
    assert(out[0]==1 && out[1]==4 && out[2]==1);
    assert(foundationFecSessionLoss() == 2500);
    foundationFecConfigure(true);
    assert(!foundationFecSummary(0, out));
    foundationFecBlock(1,0,50,0,10);
    assert(foundationFecSummary(1000, out) && foundationFecSessionLoss() == 10000);
    // Complete loss of a one-packet frame is invisible to block counters.
    // Preserve the known counts, signal an unknown interval via the sequence
    // number, and do not turn a frame gap into an invented packet estimate.
    foundationFecConfigure(true);
    assert(!foundationFecSummary(0,out));
    foundationFecBlock(100,0,1,1,0);
    assert(foundationFecSummary(1000,out) && out[0]==1);
    foundationFecBlock(102,0,1,1,0);
    foundationFecBlock(102,0,1,1,0);
    foundationFecBlock(102,1,2,2,0);
    foundationFecBlock(102,0,1,1,0);
    foundationFecBlock(101,0,1,1,0);
    foundationFecBlock(105,0,1,1,0);
    assert(!foundationFecSummary(2000,out));
    assert(foundationFecWindow()==(UINT64_C(4)<<32));
    assert(foundationFecFrameGaps()==3 && hasGap());
    assert(foundationFecSessionLoss()==0);
    foundationFecBlock(106,0,10,10,34);
    assert(foundationFecSummary(3000,out));
    assert(out[0]==3 && out[1]==10 && out[2]==0);
    assert(!hasGap());
    // Real partial losses still reach the controller, even with a gap.
    foundationFecBlock(108,0,5,4,20);
    assert(foundationFecSummary(4000,out));
    assert(out[0]==4 && out[1]==5 && out[2]==1);
    assert(foundationFecFrameGaps()==4 && hasGap());
    assert(foundationFecSessionLoss()==500);
    foundationFecConfigure(true);
    assert(!foundationFecFrameGaps() && !hasGap());
    assert(!foundationFecSummary(20,out));
    foundationFecBlock(UINT32_MAX,0,1,1,0);
    foundationFecBlock(0,0,1,1,0);
    foundationFecBlock(UINT32_MAX,0,1,1,0);
    assert(foundationFecSummary(1020,out));
    assert(out[0]==1 && out[1]==2 && !foundationFecFrameGaps());
    foundationFecBlock(2,0,1,1,0);
    assert(!foundationFecSummary(2020,out) && hasGap());
    // Skipped blocks have unknown lengths. A new frame index is still
    // evidence of that frame, even if no complete block was accepted.
    foundationFecConfigure(true);
    assert(!foundationFecSummary(0,out));
    foundationFecBlock(UINT32_MAX,0,3,3,34);
    foundationFecBlockGap(UINT32_MAX,1);
    foundationFecBlockGap(0,0);
    foundationFecBlock(1,0,2,2,50);
    assert(!foundationFecSummary(1000,out) && hasGap());
    assert(foundationFecWindow()==(UINT64_C(5)<<32) && !foundationFecFrameGaps());
    foundationFecBlockGap(UINT32_MAX,2);
    foundationFecBlockGap(1,0);
    foundationFecBlockGap(1,4);
    assert(!foundationFecSummary(2000,out) && !hasGap());
    foundationFecBlockGap(3,0);
    assert(!foundationFecSummary(3000,out) && hasGap() && !foundationFecWindow());
    assert(foundationFecPercentage()==50 && foundationFecFrameGaps()==1);
    foundationFecConfigure(false);
    assert(!foundationFecFrameGaps() && !hasGap());
    assert(!foundationFecActive() && !foundationFecWindow());
    assert(foundationFecSessionLoss() == -1);
}
