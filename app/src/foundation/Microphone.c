// SPDX-License-Identifier: GPL-3.0-only
// Adapted from qiin2333/moonlight-common-c, 39e442e1, src/MicrophoneStream.c.
// Restrict this transport to encrypted, explicitly negotiated Foundation sessions.
#include "Microphone.h"
#include "Limelight-internal.h"
#include "PlatformSockets.h"
#include <stdatomic.h>
#include <string.h>
#define MIC_PACKET_MAGIC 0x12345678
#define MIC_PACKET_TYPE_OPUS 0x61
#define MAX_MIC_PACKET_SIZE 1400
static atomic_bool requested, available;
static atomic_uint micPort;
static uint16_t micSequenceNumber;

// Both Foundation attributes must describe payload 96 in the same active
// audio section. Payload numbers can be reused in other SDP media sections.
static bool micMedia(const char* line, size_t length) {
    const char prefix[] = "m=audio ";
    const char profile[] = " RTP/AVP ";
    if (length < sizeof(prefix) || memcmp(line, prefix, sizeof(prefix) - 1)) return false;
    size_t i = sizeof(prefix) - 1;
    unsigned port = 0;
    while (i < length && line[i] >= '0' && line[i] <= '9') {
        port = port * 10 + (unsigned)(line[i++] - '0');
        if (port > UINT16_MAX) return false;
    }
    if (!port || length - i < sizeof(profile) ||
        memcmp(line + i, profile, sizeof(profile) - 1)) return false;
    i += sizeof(profile) - 1;
    while (i < length) {
        size_t start = i;
        while (i < length && line[i] != ' ') ++i;
        if (i - start == 2 && !memcmp(line + start, "96", 2)) return true;
        ++i;
    }
    return false;
}

static bool micOffered(const char* sdp) {
    const char codec[] = "a=rtpmap:96 opus/48000/2";
    const char format[] = "a=fmtp:96 minptime=20;useinbandfec=1";
    bool audio = false, opus = false, fec = false;
    while (sdp && *sdp) {
        size_t length = strcspn(sdp, "\r\n");
        if (length >= 2 && !memcmp(sdp, "m=", 2)) {
            audio = micMedia(sdp, length);
            opus = fec = false;
        } else if (audio) {
            if (length == sizeof(codec) - 1 && !memcmp(sdp, codec, length)) opus = true;
            if (length >= sizeof(format) - 1 && !memcmp(sdp, format, sizeof(format) - 1) &&
                (length == sizeof(format) - 1 || sdp[sizeof(format) - 1] == ';')) fec = true;
            if (opus && fec) return true;
        }
        sdp += length;
        sdp += strspn(sdp, "\r\n");
    }
    return false;
}

void foundationMicRequest(bool enable) { requested = enable; }
bool foundationMicDescribe(const char* payload, bool encrypted) {
    micPort = 0;
    micSequenceNumber = 0;
    available = encrypted && micOffered(payload);
    const bool prepare = atomic_exchange(&requested, false);
    if (available || prepare)
        Limelog("Foundation mic: SDP Opus/48k + encryption %s, SETUP %s",
                available ? "available" : "unavailable", prepare ? "requested" : "not requested");
    return available && prepare;
}
bool foundationMicAvailable(void) { return available; }
void foundationMicSetPort(uint16_t port) {
    micPort = port;
    Limelog("Foundation mic: RTSP SETUP accepted, UDP port %u, capture off", (unsigned)port);
}
bool foundationMicReady(void) { return available && micPort != 0; }

#define MIC_IV_LEN 16
#define MIC_HEADER_FLAGS 0x00

static SOCKET micSocket = INVALID_SOCKET;
static PPLT_CRYPTO_CONTEXT micEncryptionCtx = NULL;

// Microphone encryption state
static uint32_t micRiKeyId = 0;


#pragma pack(push, 1)
typedef struct _MICROPHONE_PACKET_HEADER {
    uint8_t flags;
    uint8_t packetType;
    uint16_t sequenceNumber;
    uint32_t timestamp;
    uint32_t ssrc;
} MICROPHONE_PACKET_HEADER, *PMICROPHONE_PACKET_HEADER;
#pragma pack(pop)

int foundationMicOpen(void) {
    if (!foundationMicReady() || !(EncryptionFeaturesEnabled & FOUNDATION_MIC_ENCRYPTION)) return -1;
    Limelog("Foundation mic: encrypted UDP negotiated, host capture device selected by server");
    if (micSocket != INVALID_SOCKET) {
        return 0;
    }

    micEncryptionCtx = PltCreateCryptoContext(0);
    if (micEncryptionCtx == NULL) {
        return -1;
    }

    // Initialize riKeyId from the first 4 bytes of remoteInputAesIv
    memcpy(&micRiKeyId, StreamConfig.remoteInputAesIv, sizeof(micRiKeyId));
    micRiKeyId = BE32(micRiKeyId);


    micSocket = bindUdpSocket(RemoteAddr.ss_family, &LocalAddr, AddrLen, 0, SOCK_QOS_TYPE_AUDIO);
    if (micSocket == INVALID_SOCKET) {
        PltDestroyCryptoContext(micEncryptionCtx);
        micEncryptionCtx = NULL;
        return LastSocketFail();
    }

    return 0;
}

void foundationMicClose(void) {
    if (micSocket != INVALID_SOCKET) {
        closeSocket(micSocket);
        micSocket = INVALID_SOCKET;
    }

    if (micEncryptionCtx != NULL) {
        PltDestroyCryptoContext(micEncryptionCtx);
        micEncryptionCtx = NULL;
    }

    micRiKeyId = 0;
}

int foundationMicSend(const unsigned char* opusData, int opusLength) {
    MICROPHONE_PACKET_HEADER header = {0};
    unsigned char packet[MAX_MIC_PACKET_SIZE];
    unsigned char payload[MAX_MIC_PACKET_SIZE - sizeof(header)];
    unsigned char iv[MIC_IV_LEN] = {0};

    // A failed or withdrawn negotiation must never send plaintext.
    if (micSocket == INVALID_SOCKET || micEncryptionCtx == NULL ||
        !(EncryptionFeaturesEnabled & FOUNDATION_MIC_ENCRYPTION) || !foundationMicReady()) {
        return -1;
    }
    if (!opusData || opusLength <= 0 || opusLength > (int)sizeof(payload)) {
        return -1;
    }

    // The pinned common-c adds a complete PKCS#7 pad in place, even for an
    // aligned frame. Give it a writable copy of the original Opus bytes.
    const int paddedLength = ROUND_TO_PKCS7_PADDED_LEN(opusLength);
    if (paddedLength > (int)sizeof(payload)) {
        return -1;
    }
    memcpy(payload, opusData, opusLength);

    header.flags = MIC_HEADER_FLAGS;
    header.packetType = MIC_PACKET_TYPE_OPUS;
    header.sequenceNumber = LE16(micSequenceNumber);
    header.timestamp = LE32((uint32_t)PltGetMillis());
    header.ssrc = LE32(MIC_PACKET_MAGIC);

    uint32_t ivSeq = BE32(micRiKeyId + micSequenceNumber);
    memcpy(iv, &ivSeq, sizeof(ivSeq));

    int encryptedLength = (int)sizeof(payload);
    if (!PltEncryptMessage(micEncryptionCtx, ALGORITHM_AES_CBC,
                           CIPHER_FLAG_RESET_IV | CIPHER_FLAG_PAD_TO_BLOCK_SIZE,
                           (unsigned char*)StreamConfig.remoteInputAesKey,
                           sizeof(StreamConfig.remoteInputAesKey),
                           iv, sizeof(iv), NULL, 0, payload, opusLength,
                           packet + sizeof(header), &encryptedLength) ||
        encryptedLength != paddedLength) {
        Limelog("MIC: Encryption failed\n");
        return -1;
    }

    memcpy(packet, &header, sizeof(header));
    ++micSequenceNumber;
    LC_SOCKADDR saddr;
    memcpy(&saddr, &RemoteAddr, sizeof(saddr));
    SET_PORT(&saddr, (uint16_t)micPort);
    int packetLength = (int)sizeof(header) + encryptedLength;
    int err = sendto(micSocket, (const char*)packet, packetLength, 0, (struct sockaddr*)&saddr, AddrLen);
    return err == packetLength ? err : -1;
}
