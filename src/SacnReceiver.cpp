#include "SacnReceiver.h"

#include <cstring>

namespace {
static_assert(FNET_CFG_MULTICAST_SOCKET_MAX >= maxActiveUniverses, "Multicast groups per socket");
static_assert(FNET_CFG_MULTICAST_MAX >= maxActiveUniverses + 1, "Multicast groups including mDNS");

uint16_t be16(const uint8_t* data) {
    return uint16_t((data[0] << 8) | data[1]);
}

bool pduLength(const uint8_t* bytes, size_t length, size_t offset) {
    return be16(bytes + offset) == (0x7000 | (length - offset));
}
}

SacnReceiver::Universe* SacnReceiver::find(uint16_t universe) {
    for (unsigned i = 0; i < count_; ++i) {
        if (universes_[i].number == universe) return &universes_[i];
    }
    return nullptr;
}

void SacnReceiver::configure(const Settings& settings) {
    multicast_ = settings.multicast;
    count_ = 0;
    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const Output& output = settings.outputs[lane];
        for (const Universe*& entry : patch_[lane]) entry = nullptr;
        if (!output.count) continue;
        for (unsigned u = output.universe; u <= lastUniverse(output); ++u) {
            Universe* universe = find(u);
            if (!universe) {
                universe = &universes_[count_++];
                *universe = {};
                universe->number = u;
            }
            patch_[lane][u - output.universe] = universe;
        }
    }
}

bool SacnReceiver::begin() {
    stop();
    socket_ = fnet_socket(AF_INET, SOCK_DGRAM, 0);
    if (!socket_) return false;
    fnet_sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = fnet_htons(sacnPort);
    const fnet_uint32_t queueBytes = outputCount * 8 * 1024;
    fnet_socket_setopt(socket_, SOL_SOCKET, SO_RCVBUF, &queueBytes, sizeof(queueBytes));
    if (fnet_socket_bind(socket_, reinterpret_cast<fnet_sockaddr*>(&address), sizeof(address)) == FNET_ERR) {
        stop();
        return false;
    }
    if (multicast_) {
        for (unsigned i = 0; i < count_; ++i) {
            const unsigned u = universes_[i].number;
            fnet_ip_mreq request{};
            request.imr_multiaddr.s_addr = uint32_t(IPAddress(239, 255, u >> 8, u & 0xff));
            if (fnet_socket_setopt(socket_, IPPROTO_IP, IP_ADD_MEMBERSHIP, &request, sizeof(request)) == FNET_ERR) {
                Serial.printf("Échec IGMP sur l’univers %u\n", u);
            }
        }
    }
    return true;
}

void SacnReceiver::stop() {
    if (socket_) fnet_socket_close(socket_);
    socket_ = nullptr;
}

bool SacnReceiver::receive(const uint8_t* bytes, size_t length, uint32_t now) {
    constexpr uint8_t id[] = {'A','S','C','-','E','1','.','1','7',0,0,0};
    if (length < 126 || length > 638 || be16(bytes) != 16 || be16(bytes + 2) ||
        std::memcmp(bytes + 4, id, sizeof(id)) || !pduLength(bytes, length, 16) ||
        !pduLength(bytes, length, 38) || !pduLength(bytes, length, 115) ||
        std::memcmp(bytes + 18, "\0\0\0\4", 4) || std::memcmp(bytes + 40, "\0\0\0\2", 4) ||
        bytes[117] != 2 || bytes[118] != 0xa1 || be16(bytes + 119) || be16(bytes + 121) != 1 ||
        be16(bytes + 123) != length - 125 || bytes[125] || bytes[108] > 200 || (bytes[112] & 0x80)) {
        return false;
    }
    Universe* universe = find(be16(bytes + 113));
    if (!universe) return false;
    const bool sameSource = universe->active && !std::memcmp(universe->cid, bytes + 22, 16);
    if (universe->active && !sameSource && bytes[108] <= universe->priority) return false;

    const uint8_t sequence = bytes[111];
    const uint8_t advance = uint8_t(sequence - universe->sequence);
    if (sameSource && (!advance || advance > 236)) return false;
    if (bytes[112] & 0x40) {
        if (!sameSource) return false;
        universe->active = false;
        memset(universe->data, 0, sizeof(universe->data));
        return true;
    }

    const size_t count = length - 126;
    bool changed = !universe->active || std::memcmp(universe->data, bytes + 126, count);
    for (size_t i = count; !changed && i < universeSlots; ++i) {
        changed = universe->data[i] != 0;
    }
    memcpy(universe->cid, bytes + 22, sizeof(universe->cid));
    memcpy(universe->data, bytes + 126, count);
    memset(universe->data + count, 0, universeSlots - count);
    universe->priority = bytes[108];
    universe->sequence = sequence;
    universe->lastSeen = now;
    universe->active = true;
    return changed;
}

bool SacnReceiver::update(uint32_t now) {
    bool changed = false;
    for (unsigned i = 0; i < count_; ++i) {
        Universe& universe = universes_[i];
        if (universe.active && now - universe.lastSeen >= signalTimeoutMs) {
            universe.active = false;
            memset(universe.data, 0, sizeof(universe.data));
            changed = true;
        }
    }
    if (!socket_) return changed;
    uint8_t bytes[639];
    for (unsigned i = 0; i < maxActiveUniverses + 12; ++i) {
        const auto size = fnet_socket_recv(socket_, bytes, sizeof(bytes), 0);
        if (size <= 0) break;
        changed |= receive(bytes, size, now);
    }
    return changed;
}

bool SacnReceiver::active() const {
    for (unsigned i = 0; i < count_; ++i) {
        if (universes_[i].active) return true;
    }
    return false;
}
