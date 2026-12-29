// SPDX-License-Identifier: GPL-3.0-only
// Exercise the sender and the pinned common-c using a loopback-only endpoint.
// Each session uses fresh in-memory test data. No audio device or host is used.
#include "Limelight-internal.h"
#include "Microphone.h"
#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

// Release common-c headers may disable assertions. Keep the fixture active.
#undef NDEBUG
#include <assert.h>

struct sockaddr_storage RemoteAddr, LocalAddr;
SOCKADDR_LEN AddrLen;
STREAM_CONFIGURATION StreamConfig;
CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
uint32_t EncryptionFeaturesEnabled;
static uint64_t ticks;
static int receiver;

uint64_t PltGetMillis(void) {
    return ticks;
}

static uint32_t readLe32(const unsigned char* p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void expectQuiet(void) {
    unsigned char byte;
    assert(recv(receiver, &byte, 1, MSG_DONTWAIT) < 0);
    assert(errno == EAGAIN || errno == EWOULDBLOCK);
}

static void roundTrip(unsigned char* data, int size, uint16_t sequence) {
    unsigned char original[1400], packet[1500], output[1500], iv[16] = {0};
    memcpy(original, data, sizeof(original));
    ticks += 20;
    int sent = foundationMicSend(data, size);
    assert(sent > 12 && sent <= 1400);
    assert(!memcmp(data, original, sizeof(original)));

    struct sockaddr_in from = {0};
    socklen_t len = sizeof(from);
    int n = (int)recvfrom(receiver, packet, sizeof(packet), MSG_DONTWAIT, (struct sockaddr*)&from, &len);
    assert(n == sent && (n - 12) % 16 == 0);
    assert(from.sin_family == AF_INET && from.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    assert(packet[0] == 0 && packet[1] == 0x61);
    assert((packet[2] | (packet[3] << 8)) == sequence);
    assert(readLe32(packet + 4) == (uint32_t)ticks);
    assert(readLe32(packet + 8) == 0x12345678);

    // Like the Foundation receiver, strip one standard pad and pass the
    // resulting bytes to the codec. Do not use the sender's framing helpers.
    uint32_t base;
    memcpy(&base, StreamConfig.remoteInputAesIv, sizeof(base));
    uint32_t id = htonl(ntohl(base) + sequence);
    memcpy(iv, &id, sizeof(id));
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int written, last;
    assert(ctx);
    assert(EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), NULL,
                              (unsigned char*)StreamConfig.remoteInputAesKey, iv) == 1);
    assert(EVP_DecryptUpdate(ctx, output, &written, packet + 12, n - 12) == 1);
    assert(EVP_DecryptFinal_ex(ctx, output + written, &last) == 1);
    EVP_CIPHER_CTX_free(ctx);
    assert(written + last == size && !memcmp(output, original, size));
    expectQuiet();
}

int main(void) {
    const char offer[] = "m=audio 48002 RTP/AVP 96\r\na=rtpmap:96 opus/48000/2\r\n"
                         "a=fmtp:96 minptime=20;useinbandfec=1\r\n";
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    AddrLen = sizeof(addr);
    memcpy(&LocalAddr, &addr, sizeof(addr));
    memcpy(&RemoteAddr, &addr, sizeof(addr));
    receiver = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(receiver >= 0 && bind(receiver, (struct sockaddr*)&addr, sizeof(addr)) == 0);
    socklen_t len = sizeof(addr);
    assert(getsockname(receiver, (struct sockaddr*)&addr, &len) == 0);
    unsigned char data[1400];
    assert(RAND_bytes(data, sizeof(data)) == 1);
    for (int session = 0; session < 2; ++session) {
        assert(RAND_bytes((unsigned char*)StreamConfig.remoteInputAesKey, sizeof(StreamConfig.remoteInputAesKey)) == 1);
        assert(RAND_bytes((unsigned char*)StreamConfig.remoteInputAesIv, sizeof(StreamConfig.remoteInputAesIv)) == 1);
        ticks = UINT32_MAX - 39;
        foundationMicRequest(true);
        assert(foundationMicDescribe(offer, true));
        assert(foundationMicOpen() < 0);
        foundationMicSetPort(ntohs(addr.sin_port));
        EncryptionFeaturesEnabled = 0;
        assert(foundationMicOpen() < 0);
        EncryptionFeaturesEnabled = FOUNDATION_MIC_ENCRYPTION;
        assert(foundationMicOpen() == 0);
        assert(foundationMicSend(NULL, 1) < 0);
        // A 12-byte header and a full pad leave room for 1375 bytes.
        const int invalid[] = {-1, 0, 1376, 1388, 1400, INT_MAX};
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
            assert(foundationMicSend(data, invalid[i]) < 0);
        }
        expectQuiet();
        uint16_t sequence = 0;
        for (int size = 1; size <= 1375; ++size) {
            roundTrip(data, size, sequence++);
        }
        foundationMicClose();
        assert(foundationMicSend(data, 86) < 0);
        assert(foundationMicOpen() == 0);
        roundTrip(data, 86, sequence++);
        EncryptionFeaturesEnabled = 0;
        assert(foundationMicSend(data, 86) < 0);
        EncryptionFeaturesEnabled = FOUNDATION_MIC_ENCRYPTION;
        foundationMicSetPort(0);
        assert(foundationMicSend(data, 86) < 0);
        expectQuiet();
        foundationMicClose();
        assert(!foundationMicDescribe(NULL, false));
    }
    assert(close(receiver) == 0);
    return 0;
}
