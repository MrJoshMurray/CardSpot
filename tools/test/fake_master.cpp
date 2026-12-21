// Test only: a tiny Homebrew DMR master on 127.0.0.1:62031. It accepts any login, answers pings, and after the
// login sends one group call (header, voice, terminator) from 2340001 to TG 2350 on slot 2.
#include "DMRFullLC.h"
#include "DMRLC.h"
#include "DMRSlotType.h"
#include "DMRDefines.h"
#include "Sync.h"
#include "DMRNetwork.h"
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>

CDMRNetwork* MMDVMHostCreateDMRNetwork(const std::string&, unsigned short, const std::string&, unsigned short, unsigned int, bool, bool, bool, bool) { return nullptr; }
class IModemPort;
IModemPort* MMDVMHostCreateModemPort(const std::string&, const std::string&, unsigned int) { return nullptr; }

int s; sockaddr_in peer{}; socklen_t peerLen = sizeof(peer); unsigned char clientId[4];
void reply(const void* d, size_t n) { sendto(s, d, n, 0, (sockaddr*)&peer, peerLen); }

void sendFrame(unsigned char seq, unsigned int src, unsigned int dst, unsigned char bits, unsigned int stream, const unsigned char* data) {
    unsigned char p[55] = {'D','M','R','D'};
    p[4] = seq; p[5] = src >> 16; p[6] = src >> 8; p[7] = src; p[8] = dst >> 16; p[9] = dst >> 8; p[10] = dst;
    memcpy(p + 11, clientId, 4); p[15] = bits;
    p[16] = stream >> 24; p[17] = stream >> 16; p[18] = stream >> 8; p[19] = stream;
    memcpy(p + 20, data, 33); reply(p, 55);
}

void sendCall(unsigned int src, unsigned int dst, int superframes) {
    CDMRLC lc(FLCO::GROUP, src, dst); CDMRFullLC full; CDMRSlotType st; st.setColorCode(1);
    unsigned char d[33]; unsigned char seq = 0; unsigned int stream = 0x12345678 + src;
    const unsigned char slot2 = 0x80;
    for (int i = 0; i < 3; i++) {   // headers
        memset(d, 0, 33); full.encode(lc, d, DT_VOICE_LC_HEADER); st.setDataType(DT_VOICE_LC_HEADER); st.getData(d);
        CSync::addDMRDataSync(d, false); sendFrame(seq++, src, dst, slot2 | 0x20 | DT_VOICE_LC_HEADER, stream, d);
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
    }
    for (int sf = 0; sf < superframes; sf++) {
        for (int n = 0; n < 6; n++) {
            memset(d, 0, 33);
            if (n == 0) { CSync::addDMRAudioSync(d, false); sendFrame(seq++, src, dst, slot2 | 0x10, stream, d); }
            else sendFrame(seq++, src, dst, slot2 | n, stream, d);
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
        }
    }
    memset(d, 0, 33); full.encode(lc, d, DT_TERMINATOR_WITH_LC); st.setDataType(DT_TERMINATOR_WITH_LC); st.getData(d);
    CSync::addDMRDataSync(d, false); sendFrame(seq++, src, dst, slot2 | 0x20 | DT_TERMINATOR_WITH_LC, stream, d);
}

int main() {
    s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(62031); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (sockaddr*)&a, sizeof(a)) != 0) { perror("bind"); return 1; }
    printf("fake master on 127.0.0.1:62031\n"); fflush(stdout);
    bool logged = false; auto loginAt = std::chrono::steady_clock::now(); int calls = 0;
    timeval tv{0, 100000}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    for (;;) {
        unsigned char b[512]; peerLen = sizeof(peer);
        ssize_t n = recvfrom(s, b, sizeof(b), 0, (sockaddr*)&peer, &peerLen);
        if (n > 0) {
            if (!memcmp(b, "RPTL", 4)) { memcpy(clientId, b + 4, 4); unsigned char r[10] = {'R','P','T','A','C','K',1,2,3,4}; reply(r, 10); printf("login\n"); }
            else if (!memcmp(b, "RPTK", 4) || !memcmp(b, "RPTO", 4)) { unsigned char r[10] = {'R','P','T','A','C','K'}; memcpy(r + 6, clientId, 4); reply(r, 10); }
            else if (!memcmp(b, "RPTC", 4)) { unsigned char r[10] = {'R','P','T','A','C','K'}; memcpy(r + 6, clientId, 4); reply(r, 10);
                printf("config: callsign %.8s\n", b + 8); logged = true; loginAt = std::chrono::steady_clock::now(); }
            else if (!memcmp(b, "RPTPING", 7)) { unsigned char r[11] = {'M','S','T','P','O','N','G'}; memcpy(r + 7, clientId, 4); reply(r, 11); }
            fflush(stdout);
        }
        if (logged && calls < 2 && std::chrono::steady_clock::now() - loginAt > std::chrono::seconds(1 + calls * 3)) {
            if (calls == 0) { sendCall(2340001, 2350, 4); printf("sent call 1\n"); }
            else { sendCall(2341234, 91, 30); printf("sent call 2\n"); }
            calls++; fflush(stdout);
        }
    }
}
