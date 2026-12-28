#include "../../app/src/foundation/FoundationFec.h"
#include <assert.h>
int main(void) {
    uint32_t out[3];
    foundationFecConfigure(true);
    assert(foundationFecActive());
    assert(!foundationFecSummary(100, out));
    foundationFecBlock(1,0,12,10,20);
    foundationFecBlock(1,0,12,10,20);
    foundationFecBlock(1,1,8,8,15);
    foundationFecBlock(2,0,4,5,10);
    assert(foundationFecSummary(1100,out));
    assert(out[0]==1 && out[1]==20 && out[2]==2);
    assert(foundationFecPercentage()==15);
    assert(!foundationFecSummary(2100,out));
    foundationFecConfigure(false);
    assert(!foundationFecActive() && !foundationFecWindow());
}
