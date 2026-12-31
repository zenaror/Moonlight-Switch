// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../app/src/foundation/NetworkProbe.hpp"
#include <cassert>
#include <cmath>

using namespace foundation;

static std::string capabilities(int minimum, int maximum) {
    return R"({"version":1,"features":["bandwidth-probe-v1"],"bandwidthProbe":{
        "version":1,"endpoint":"/api/network/probe","minBytes":)" +
        std::to_string(minimum) + ",\"maxBytes\":" + std::to_string(maximum) + "}}";
}

int main() {
    const auto offer = capabilities(65536, maxProbeBytes);
    constexpr size_t preferred = 512 * 1024;
    const auto bytes = networkProbeBytes(offer);
    assert(bytes == preferred);
    assert(networkProbeBytes(capabilities(65536, 65536)) == 65536);
    assert(networkProbeBytes(capabilities(65536, maxProbeBytes * 2)) == preferred);
    assert(networkProbeBytes(capabilities(1024 * 1024, maxProbeBytes)) == 1024 * 1024);
    assert(networkProbeBytes(capabilities(maxProbeBytes, maxProbeBytes * 2)) == maxProbeBytes);
    assert(!networkProbeBytes(capabilities(0, 65536)));
    assert(!networkProbeBytes(capabilities(65536, 65535)));
    assert(!networkProbeBytes(capabilities(maxProbeBytes + 1, maxProbeBytes * 2)));
    assert(!networkProbeBytes("{}") && !networkProbeBytes("bad"));
    assert(!networkProbeBytes(offer + std::string(32768, ' ')));
    assert(!networkProbeBytes("{\"version\":1," + offer.substr(1)));
    for (std::string token : {"/api/network/probe", "bandwidth-probe-v1", "version", "minBytes"}) {
        auto invalid = offer;
        invalid.replace(invalid.find(token), token.size(), "https://example.org/");
        assert(!networkProbeBytes(invalid));
    }
    ProbeSample sample(1000000, "Ab3");
    assert(sample.header("HTTP/1.1 200 OK\r\n"));
    assert(sample.header("Content-Length: 1000000\r\n"));
    assert(sample.header("X-Bandwidth-Probe-Version: 1\r\n"));
    assert(sample.header("x-bandwidth-probe-nonce:\tAb3 \r\n"));
    auto duplicate = sample;
    assert(!duplicate.header("X-Bandwidth-Probe-Nonce: Ab3\r\n"));
    assert(!duplicate.consume(1));
    auto wrong = ProbeSample(16, "Ab3");
    assert(!wrong.header("X-Bandwidth-Probe-Nonce: ab3\r\n"));
    auto missing = ProbeSample(16, "Ab3");
    assert(!missing.consume(1));
    auto badVersion = ProbeSample(16, "Ab3");
    assert(!badVersion.header("X-Bandwidth-Probe-Version: 2\r\n"));

    const std::array<double, 4> ms{1000, 3, 6, 3};
    ProbeSample slow(bytes, "abc");
    assert(slow.header("X-Bandwidth-Probe-Version: 1\r\n"));
    assert(slow.header("X-Bandwidth-Probe-Nonce: abc\r\n"));
    assert(slow.consume(bytes));
    const double seconds = bytes * 8.0 / 4800000;
    assert(seconds < 3 && maxProbeBytes * 8.0 / 4800000 > 3);
    assert(slow.measure(seconds, ms).startingMbps(20) == 3);
    assert(sample.consume(2));
    assert(sample.measure(.1, ms).status == ProbeStatus::Failed);
    assert(sample.consume(999998));
    assert(sample.measure(0, ms).status == ProbeStatus::Failed);
    assert(sample.measure(NAN, ms).status == ProbeStatus::Failed);
    assert(sample.measure(.1, {1, 1, INFINITY, 1}).status == ProbeStatus::Failed);
    auto result = sample.measure(.1, ms);
    assert(result.status == ProbeStatus::Complete);
    assert(result.mbps == 80 && result.responseMs == 4 && result.variationMs == 3);
    assert(result.startingMbps(20) == 20 && result.startingMbps(10) == 10);
    assert(sample.measure(.5, ms).startingMbps(20) == 10);
    assert(sample.measure(1, ms).startingMbps(10) == 5);
    assert(!sample.consume(1));
    assert(sample.measure(.1, ms).status == ProbeStatus::Failed);
}
