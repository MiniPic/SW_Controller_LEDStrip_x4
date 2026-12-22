#pragma once

#include "Controller.h"
#include <fnet.h>

class SacnReceiver {
public:
    void configure(const Settings& settings);
    bool begin();
    void stop();
    bool update(uint32_t now);
    bool active() const;
    uint8_t slot(uint16_t firstUniverse, unsigned offset) const;

private:
    struct Universe {
        uint16_t number;
        uint8_t data[universeSlots];
        uint8_t cid[16];
        uint8_t priority;
        uint8_t sequence;
        bool active;
        uint32_t lastSeen;
    };

    Universe* find(uint16_t universe);
    const Universe* find(uint16_t universe) const;
    bool receive(const uint8_t* bytes, size_t length, uint32_t now);
    Universe universes_[maxActiveUniverses]{};
    unsigned count_ = 0;
    bool multicast_ = false;
    fnet_socket_t socket_ = nullptr;
};
