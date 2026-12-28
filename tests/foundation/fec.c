#include "../../app/src/foundation/FoundationFec.h"
#include <assert.h>
#include <string.h>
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
    foundationFecBlock(3,0,1,1,101);
    assert(foundationFecPercentage()==101);
    assert(foundationFecSummary(3100,out));
    assert(out[0]==2 && out[1]==1 && out[2]==0);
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
    foundationFecConfigure(false);
    assert(!foundationFecActive() && !foundationFecWindow());
    assert(foundationFecSessionLoss() == -1);
}
