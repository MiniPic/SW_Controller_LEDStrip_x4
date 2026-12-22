#pragma once

#include "Controller.h"
#include <fnet.h>

class Portal {
public:
    bool begin();
    void stop();
    void update(uint32_t now, const Settings& settings, bool sacnActive);
    bool rebootDue(uint32_t now) const;

private:
    void closeClient();
    void process(const Settings& settings, bool sacnActive, uint32_t now);
    void respond(const char* status, const char* type, const String& body);

    fnet_socket_t listener_ = nullptr;
    fnet_socket_t client_ = nullptr;
    char request_[4096]{};
    size_t read_ = 0;
    size_t sent_ = 0;
    uint32_t deadline_ = 0;
    uint32_t rebootAt_ = 0;
    bool rebootPending_ = false;
    String response_;
};
