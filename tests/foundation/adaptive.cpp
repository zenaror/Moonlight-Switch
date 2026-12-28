#include "../../app/src/foundation/AdaptiveBitrate.hpp"
#include <cassert>
using namespace foundation;
int main() {
    AdaptiveBitrate a;
    Window ok{60,0,60,60,9,false}, idle{2,0,2,2,1,false}, slow{60,0,60,50,18,false};
    assert(a.next(10000,10000,60,{55,5,55,55,8,false}) == 7000);
    for(int n=0;n<6;n++) assert(a.next(7000,10000,60,ok)==7000);
    assert(a.next(7000,10000,60,ok)==7350);
    for(int n=0;n<20;n++) assert(a.next(7350,10000,60,idle)==7350);
    assert(a.next(10000,10000,60,slow)==10000);
    assert(a.next(10000,10000,60,slow)==9000);
    a.reset();
    Window protectedStream{60,0,60,60,9,false,true};
    for(int n=0;n<15;n++) assert(a.next(7000,10000,60,protectedStream)==7000);
    assert(a.next(2000,10000,60,{50,10,50,50,9,false})==2000);
    for(int n=0;n<10;n++) assert(a.next(10000,10000,60,ok)==10000);

    for (unsigned fps : {30u, 60u}) {
        for (int ceiling : {500, 1800, 2000, 10100, 100000}) {
            a.reset();
            int rate = ceiling;
            Window burst{fps - 4, 4, float(fps), float(fps), 9, false};
            Window stable{fps, 0, float(fps), float(fps), 9, false};
            for (int i = 0; i < 12; ++i) {
                const int next = a.next(rate, ceiling, fps, burst);
                assert(next <= rate && next >= std::min(ceiling, 2000));
                rate = next;
            }
            if (ceiling > 2000) assert(rate < ceiling);
            for (int i = 0; i < 500; ++i) {
                const int next = a.next(rate, ceiling, fps, stable);
                assert(next >= rate && next <= ceiling);
                rate = next;
            }
            assert(rate == ceiling);
        }
    }
}
