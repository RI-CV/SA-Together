// Load test of coop-server (2.1.0, eight players): up to eight simulated clients join a local server as a game does (the
// key exchange, the sealed Hello with its slots, the Welcome, "in the game") and send bursts of states, vehicles, ramps
// and G_ messages for some seconds; each one measures how long the others' messages took to come back through the relay.
// Then a ninth client (full) and an older one (four slots, more than four players) must be refused. Run by
// tools/tests/run_freeroam_tests.py, which starts and stops the server and watches its memory.
//
//   load_client.exe --port N --clients 8 --seconds 20 --host-token T [--refusals]
#include <enet/enet.h>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "common/api/net/Kex.h"
#include "common/api/net/Net.h"
#include "common/api/protocol/Protocol.h"
#include "common/config/version/Version.h"
#include "common/lib/crypto/Crypto.h"
#include "entities/freeroam/FreeroamRules.h"

using namespace coop;

namespace {
constexpr uint8_t kProbe = 0xEE;  // a G_FREEROAM op no game knows: games drop it, the test reads its time

double NowMsF() {
    static LARGE_INTEGER f = [] {
        LARGE_INTEGER x;
        QueryPerformanceFrequency(&x);
        return x;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

struct Client {
    int index = 0;
    std::string name;
    uint8_t slots = proto::kMaxPlayers;
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr;
    crypto::KexPair pair;
    net::KexHello hello;
    crypto::Channel channel;
    bool connected = false, secure = false, welcomed = false, rejected = false, dropped = false;
    std::string reject;
    uint8_t id = 0xFF, hostId = 0xFF;
    bool freeroam = false;
    int othersAtWelcome = 0;
    std::vector<uint8_t> sealed, opened;
    // what came
    uint64_t received = 0, bytesIn = 0, bytesOut = 0, badSender = 0, unopened = 0;
    uint64_t byId[256] = {};
    std::vector<double> latencies;
    uint32_t seq = 0;
};

void SendPlain(Client& c, uint8_t channel, const Writer& w) { net::Send(c.peer, channel, w); }
void SendSealed(Client& c, uint8_t channel, const Writer& w) {
    c.channel.Seal(w.Data(), w.Size(), c.sealed);
    ENetPacket* p = net::MakePacket(c.sealed.data(), c.sealed.size(), channel);
    if (p && enet_peer_send(c.peer, channel, p) != 0) enet_packet_destroy(p);
    c.bytesOut += w.Size();
}

bool Start(Client& c, uint16_t port) {
    c.host = enet_host_create(nullptr, 1, proto::CH_COUNT, 0, 0);
    if (!c.host) return false;
    net::Limit(c.host);
    enet_host_compress_with_range_coder(c.host);  // as the game's client and the server
    c.host->mtu = net::kMtu;
    ENetAddress a;
    enet_address_set_host(&a, "127.0.0.1");
    a.port = port;
    c.peer = enet_host_connect(c.host, &a, proto::CH_COUNT, 0);
    return c.peer != nullptr;
}

void Handle(Client& c, const uint8_t* data, size_t size, const std::string& token) {
    uint8_t id = size ? data[0] : 0;
    if (!c.secure) {
        if (id == proto::S_KEX) {
            net::KexReply reply;
            Reader kr(data + 1, size - 1);
            if (!reply.Read(kr) || !net::ClientFinish(c.pair, c.hello, reply, nullptr, c.channel)) {
                c.rejected = true, c.reject = "key exchange failed";
                return;
            }
            c.secure = true;
            proto::Hello h;
            h.protocol = kProtocolVersion, h.version = "2.1.0-load", h.name = c.name, h.hostToken = c.index == 0 ? token : "";
            h.slots = c.slots;
            Writer w(proto::C_HELLO);
            if (c.slots == proto::kMaxPlayers) h.Write(w);
            else {  // 2.0.4's hello: no slots byte at its end
                h.Write(w);
                Writer cut(proto::C_HELLO);
                std::vector<uint8_t> body(w.Data() + 1, w.Data() + w.Size() - 1);
                for (uint8_t b : body) cut.U8(b);
                return SendSealed(c, proto::CH_RELIABLE, cut);
            }
            SendSealed(c, proto::CH_RELIABLE, w);
        } else if (id == proto::S_REJECT || id == proto::S_KICKED) {
            Reader r(data + 1, size - 1);
            r.Str(512);
            c.reject = r.Str(512);
            c.rejected = true;
        }
        return;
    }
    if (!c.channel.Open(data, size, c.opened)) {
        ++c.unopened;
        return;
    }
    const uint8_t* d = c.opened.data();
    size_t n = c.opened.size();
    if (!n) return;
    id = d[0];
    c.bytesIn += n;
    if (id == proto::S_WELCOME) {
        proto::Welcome w;
        Reader r(d + 1, n - 1);
        if (w.Read(r)) {
            c.welcomed = true, c.id = w.yourId, c.hostId = w.hostId, c.freeroam = w.freeroam, c.othersAtWelcome = (int)w.players.size();
            Writer st(proto::C_STATUS);
            st.U8(proto::STATUS_INGAME);
            SendSealed(c, proto::CH_RELIABLE, st);
        }
        return;
    }
    if (id == proto::S_REJECT || id == proto::S_KICKED) {
        Reader r(d + 1, n - 1);
        r.Str(512);
        c.reject = r.Str(512);
        c.rejected = true;
        return;
    }
    if (!proto::IsRelayed(id)) return;
    ++c.received;
    ++c.byId[id];
    uint8_t from = n > 1 ? d[1] : 0xFF;
    if (from >= proto::kMaxPlayers || from == c.id) ++c.badSender;
    if (id == proto::G_FREEROAM && n >= 2 + 1 + 8 && d[2] == kProbe) {
        double sent;
        memcpy(&sent, d + 3, 8);
        c.latencies.push_back(NowMsF() - sent);
    }
}

void Service(std::vector<Client>& all, const std::string& token) {
    for (Client& c : all) {
        if (!c.host) continue;
        ENetEvent ev;
        while (enet_host_service(c.host, &ev, 0) > 0) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                c.connected = true;
                c.pair = crypto::NewKexPair();
                c.hello = net::NewKexHello(c.pair, false);
                Writer kw(proto::C_HELLO);
                c.hello.Write(kw);
                SendPlain(c, proto::CH_RELIABLE, kw);
            } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                Handle(c, ev.packet->data, ev.packet->dataLength, token);
                enet_packet_destroy(ev.packet);
            } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                if (c.welcomed) c.dropped = true;
                c.connected = false;
                c.peer = nullptr;
            }
        }
    }
}

std::vector<uint8_t> Noise(size_t n, uint32_t seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; ++i) seed = seed * 1664525u + 1013904223u, v[i] = (uint8_t)(seed >> 24);
    return v;
}

void Burst(Client& c, double now, double& lastState, double& lastProbe, double& lastVeh, double& lastRamp, double& lastFlood) {
    if (now - lastState >= 50) {  // twenty states a second, as a game in a car
        lastState = now;
        Writer w(proto::G_PLAYER_DRIVER);
        for (uint8_t b : Noise(72, c.seq++)) w.U8(b);
        SendSealed(c, proto::CH_STATE, w);
    }
    if (now - lastProbe >= 100) {
        lastProbe = now;
        Writer w(proto::G_FREEROAM);
        w.U8(kProbe);
        double t = NowMsF();
        uint8_t raw[8];
        memcpy(raw, &t, 8);
        for (uint8_t b : raw) w.U8(b);
        w.U32(c.seq++);
        SendSealed(c, proto::CH_RELIABLE, w);
    }
    if (now - lastVeh >= 250) {
        lastVeh = now;
        Writer w(proto::G_VEH_STATUS);
        for (uint8_t b : Noise(96, c.seq++)) w.U8(b);
        SendSealed(c, proto::CH_RELIABLE, w);
    }
    if (now - lastRamp >= 1000) {  // a ramp and the removal of the one before
        lastRamp = now;
        freeroam::RampAdd a;
        a.slot = (uint8_t)(c.seq % 255), a.model = freeroam::kRamps[c.seq % freeroam::kRampModels].model;
        a.x = 2495.0f + c.index * 10, a.y = -1668.0f, a.z = 13.0f, a.heading = 0.5f, a.lifeS = 30;
        Writer w(proto::G_FREEROAM);
        a.Write(w);
        SendSealed(c, proto::CH_RELIABLE, w);
        Writer d(proto::G_FREEROAM);
        d.U8(freeroam::OP_RAMP_DEL);
        d.U8((uint8_t)((c.seq + 254) % 255));
        SendSealed(c, proto::CH_RELIABLE, d);
        if (c.id == c.hostId) {  // the host's world state, as features/cheats sends it
            freeroam::GlobalState s;
            s.on = {11, 74};
            Writer g(proto::G_CHEAT);
            s.Write(g);
            SendSealed(c, proto::CH_RELIABLE, g);
        }
        ++c.seq;
    }
    if (now - lastFlood >= 3000) {  // a burst: forty reliable messages at once (a mission's start, a garage)
        lastFlood = now;
        for (int i = 0; i < 40; ++i) {
            Writer w((uint8_t)(proto::G_FIRST + 20 + i % 30));
            for (uint8_t b : Noise(120, c.seq++)) w.U8(b);
            SendSealed(c, proto::CH_RELIABLE, w);
        }
    }
}

bool WaitFor(std::vector<Client>& all, const std::string& token, double ms, bool (*done)(const std::vector<Client>&)) {
    double until = NowMsF() + ms;
    while (NowMsF() < until) {
        Service(all, token);
        if (done(all)) return true;
        Sleep(2);
    }
    return done(all);
}

void Close(std::vector<Client>& all, const std::string& token) {
    for (Client& c : all)
        if (c.peer) enet_peer_disconnect_later(c.peer, proto::kByeLeaving);
    double until = NowMsF() + 1500;
    while (NowMsF() < until) {
        Service(all, token);
        bool any = false;
        for (Client& c : all) any |= c.peer != nullptr;
        if (!any) break;
        Sleep(2);
    }
    for (Client& c : all)
        if (c.host) enet_host_destroy(c.host), c.host = nullptr;
}

// a refused client: its reason
std::string Refused(uint16_t port, const std::string& token, const char* name, uint8_t slots, int index) {
    std::vector<Client> one(1);
    one[0].index = index, one[0].name = name, one[0].slots = slots;
    if (!Start(one[0], port)) return "no connection";
    WaitFor(one, token, 5000, [](const std::vector<Client>& a) { return a[0].rejected || a[0].welcomed; });
    std::string why = one[0].welcomed ? "welcomed" : one[0].rejected ? one[0].reject : "no answer";
    Close(one, token);
    return why;
}
}  // namespace

int main(int argc, char** argv) {
    uint16_t port = 17788;
    int clients = 8, seconds = 20;
    std::string token;
    bool refusals = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--port") port = (uint16_t)atoi(next().c_str());
        else if (a == "--clients") clients = std::clamp(atoi(next().c_str()), 1, 8);
        else if (a == "--seconds") seconds = atoi(next().c_str());
        else if (a == "--host-token") token = next();
        else if (a == "--refusals") refusals = true;
    }
    if (!net::Init()) return 2;
    std::vector<Client> all(clients);
    for (int i = 0; i < clients; ++i) {
        all[i].index = i;
        all[i].name = "Load" + std::to_string(i + 1);
        if (!Start(all[i], port)) return std::printf("client %d: no ENet host\n", i), 2;
        // one after another, as players come: the host first
        WaitFor(all, token, 5000, [](const std::vector<Client>& a) {
            for (const Client& c : a)
                if (c.host && !c.welcomed && !c.rejected) return false;
            return true;
        });
    }
    int welcomed = 0, failures = 0;
    std::vector<int> ids;
    for (const Client& c : all) {
        if (c.welcomed) ++welcomed, ids.push_back(c.id);
        else std::printf("client %d not in: %s\n", c.index, c.rejected ? c.reject.c_str() : "no answer"), ++failures;
    }
    std::sort(ids.begin(), ids.end());
    bool idsOk = std::adjacent_find(ids.begin(), ids.end()) == ids.end() && (ids.empty() || ids.back() < proto::kMaxPlayers);
    std::printf("joined %d/%d, ids %s, host %d, Freeroam %s, the last one saw %d others\n", welcomed, clients, idsOk ? "distinct, under 8" : "WRONG",
                all[0].hostId, all[0].freeroam ? "on" : "off", all.back().othersAtWelcome);
    if (!idsOk || all.back().othersAtWelcome != welcomed - 1) ++failures;

    // the bursts
    std::vector<double> lastState(clients, 0), lastProbe(clients, 0), lastVeh(clients, 0), lastRamp(clients, 0), lastFlood(clients, 0);
    double start = NowMsF(), end = start + seconds * 1000.0;
    while (NowMsF() < end) {
        double now = NowMsF();
        for (int i = 0; i < clients; ++i)
            if (all[i].welcomed && all[i].peer) Burst(all[i], now, lastState[i], lastProbe[i], lastVeh[i], lastRamp[i], lastFlood[i]);
        Service(all, token);
        Sleep(1);
    }
    // what is still on the way
    WaitFor(all, token, 1500, [](const std::vector<Client>&) { return false; });

    std::vector<double> lat;
    uint64_t in = 0, out = 0, bad = 0, unopened = 0, rampsIn = 0, statesIn = 0;
    int dropped = 0;
    for (const Client& c : all) {
        lat.insert(lat.end(), c.latencies.begin(), c.latencies.end());
        in += c.bytesIn, out += c.bytesOut, bad += c.badSender, unopened += c.unopened;
        rampsIn += c.byId[proto::G_FREEROAM], statesIn += c.byId[proto::G_PLAYER_DRIVER];
        dropped += c.dropped || c.rejected;
        if (c.dropped || (c.welcomed && c.rejected)) std::printf("client %d lost the server: %s\n", c.index, c.reject.c_str());
    }
    std::sort(lat.begin(), lat.end());
    double avg = 0;
    for (double l : lat) avg += l;
    avg = lat.empty() ? 0 : avg / (double)lat.size();
    double p95 = lat.empty() ? 0 : lat[(size_t)(lat.size() * 0.95)], mx = lat.empty() ? 0 : lat.back();
    // each probe reaches the clients-1 others
    uint64_t probesSent = (uint64_t)clients * (uint64_t)(seconds * 10);
    double share = probesSent ? (double)lat.size() / (double)(probesSent * (clients - 1)) : 0;
    std::printf("relay latency: %zu probes, avg %.2f ms, p95 %.2f ms, max %.2f ms; %.0f%% of the probes came\n", lat.size(), avg, p95, mx,
                share * 100.0);
    std::printf("traffic: %.1f KB out, %.1f KB in (states %llu, G_FREEROAM %llu); wrong senders %llu, unopened %llu, dropped %d\n",
                out / 1024.0, in / 1024.0, (unsigned long long)statesIn, (unsigned long long)rampsIn, (unsigned long long)bad,
                (unsigned long long)unopened, dropped);
    if (dropped || bad || unopened || share < 0.95 || p95 > 250.0) ++failures;

    if (refusals) {
        std::string ninth = Refused(port, token, "Load9", proto::kMaxPlayers, 8);
        std::printf("a ninth player: %s\n", ninth.c_str());
        if (ninth != "the server is full") ++failures;
    }
    Close(all, token);
    if (refusals) {
        // 2.0.4's game (four slots) at a game for eight: refused with the reason
        std::string old = Refused(port, token, "Old204", proto::kOldMaxPlayers, 1);
        std::printf("a 2.0.4 game: %s\n", old.c_str());
        if (old.find("2.1.0") == std::string::npos) ++failures;
    }
    net::Shutdown();
    std::printf("%s\n", failures ? "LOAD TEST FAILED" : "LOAD TEST OK");
    return failures ? 1 : 0;
}
