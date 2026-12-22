#include "Controller.h"

#include <EEPROM.h>
#include <cstring>

namespace {
constexpr uint32_t recordMagic = 0x4c454434;
constexpr uint16_t recordVersion = outputCount == 8 ? 2 : 1;
// Keep the x4 settings available when updating or reverting to the x4 firmware.
constexpr int recordAddress = outputCount == 8 ? 256 : 0;
constexpr uint8_t dipPins[] = {23, 24, 25, 26};

template <unsigned Count>
struct Record {
    uint32_t magic;
    uint16_t version;
    ControllerSettings<Count> settings;
    uint32_t checksum;
};

static_assert(sizeof(Record<4>) == 100, "Original x4 EEPROM record layout");

template <unsigned Count>
uint32_t checksum(const Record<Count>& record) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&record.settings);
    uint32_t sum = 2166136261u;
    for (unsigned i = 0; i < sizeof(record.settings); ++i) {
        sum = (sum ^ bytes[i]) * 16777619u;
    }
    return sum;
}

bool validHostname(const char (&hostname)[32]) {
    const size_t size = strnlen(hostname, sizeof(hostname));
    if (size == 0 || size == sizeof(hostname) || hostname[0] == '-' || hostname[size - 1] == '-') {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        const char c = hostname[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '-')) {
            return false;
        }
    }
    return true;
}

bool hostAddress(uint32_t address) {
    const IPAddress ip(address);
    return address && ip[0] && ip[0] != 127 && ip[0] < 224;
}
}

ColorOrder colorOrder(unsigned index) {
    constexpr ColorOrder rgbOrders[] = {
        {{1, 0, 2, 3}}, {{0, 1, 2, 3}}, {{0, 2, 1, 3}},
        {{1, 2, 0, 3}}, {{2, 0, 1, 3}}, {{2, 1, 0, 3}}
    };
    ColorOrder order = rgbOrders[index % 6];
    if (index >= 6) {
        const unsigned whitePosition = index / 6 - 1;
        for (unsigned i = 3; i > whitePosition; --i) {
            order.channels[i] = order.channels[i - 1];
        }
        order.channels[whitePosition] = 3;
    }
    return order;
}

bool validSettings(const Settings& settings) {
    if (!validHostname(settings.hostname) || settings.fixedIp > 1 || settings.multicast > 1) {
        return false;
    }
    if (settings.fixedIp) {
        const IPAddress mask(settings.mask);
        uint32_t hostMask = ~((uint32_t(mask[0]) << 24) | (uint32_t(mask[1]) << 16) |
                              (uint32_t(mask[2]) << 8) | mask[3]);
        if (!hostAddress(settings.ip) || !settings.mask || (hostMask & (hostMask + 1))) {
            return false;
        }
        if (settings.gateway && (!hostAddress(settings.gateway) ||
            (settings.gateway & settings.mask) != (settings.ip & settings.mask))) {
            return false;
        }
    }
    if ((settings.dns1 && !hostAddress(settings.dns1)) ||
        (settings.dns2 && !hostAddress(settings.dns2))) {
        return false;
    }
    for (const Output& output : settings.outputs) {
        if (!output.universe || output.universe > maxUniverse || !output.address ||
            output.address > universeSlots || output.count > maxPixels || output.rgbw > 1 ||
            output.order >= (output.rgbw ? 24 : 6) ||
            (output.count && lastUniverse(output) > maxUniverse)) {
            return false;
        }
    }
    return true;
}

void readMac(uint8_t mac[6]) {
    const uint32_t high = HW_OCOTP_MAC1;
    const uint32_t low = HW_OCOTP_MAC0;
    mac[0] = high >> 8;
    mac[1] = high;
    mac[2] = low >> 24;
    mac[3] = low >> 16;
    mac[4] = low >> 8;
    mac[5] = low;
}

void initBoardId() {
    for (const uint8_t pin : dipPins) pinMode(pin, INPUT);
}

unsigned boardId() {
    unsigned id = 0;
    for (unsigned bit = 0; bit < sizeof(dipPins); ++bit) {
        if (digitalRead(dipPins[bit]) == LOW) id |= 1u << bit;
    }
    return id;
}

Settings loadSettings() {
    Record<outputCount> record{};
    EEPROM.get(recordAddress, record);
    if (record.magic == recordMagic && record.version == recordVersion &&
        record.checksum == checksum(record) && validSettings(record.settings)) {
        return record.settings;
    }

    Settings result{};
    uint8_t mac[6];
    readMac(mac);
    snprintf(result.hostname, sizeof(result.hostname), "LED-X%u-%02X%02X%02X",
             outputCount, mac[3], mac[4], mac[5]);
    result.ip = uint32_t(IPAddress(192, 168, 1, 200));
    result.mask = uint32_t(IPAddress(255, 255, 255, 0));
    result.gateway = uint32_t(IPAddress(192, 168, 1, 1));
    result.multicast = 1;
    for (unsigned i = 0; i < outputCount; ++i) {
        result.outputs[i] = {uint16_t(1 + i / 2), uint16_t(i % 2 ? 244 : 1), 60, 0, 0};
    }
#ifdef LED_CONTROLLER_X8
    Record<4> legacy{};
    EEPROM.get(0, legacy);
    if (legacy.magic == recordMagic && legacy.version == 1 && legacy.checksum == checksum(legacy)) {
        Settings migrated = result;
        for (unsigned i = 0; i < 4; ++i) migrated.outputs[i] = legacy.settings.outputs[i];
        for (unsigned i = 4; i < outputCount; ++i) migrated.outputs[i].count = 0;
        memcpy(migrated.hostname, legacy.settings.hostname, sizeof(migrated.hostname));
        migrated.ip = legacy.settings.ip;
        migrated.mask = legacy.settings.mask;
        migrated.gateway = legacy.settings.gateway;
        migrated.dns1 = legacy.settings.dns1;
        migrated.dns2 = legacy.settings.dns2;
        migrated.fixedIp = legacy.settings.fixedIp;
        migrated.multicast = legacy.settings.multicast;
        if (validSettings(migrated)) return migrated;
    }
#endif
    return result;
}

bool saveSettings(const Settings& settings) {
    if (!validSettings(settings)) return false;
    Record<outputCount> record{};
    record.magic = recordMagic;
    record.version = recordVersion;
    record.settings = settings;
    record.checksum = checksum(record);
    EEPROM.put(recordAddress, record);
    Record<outputCount> check{};
    EEPROM.get(recordAddress, check);
    return check.magic == record.magic && check.version == record.version &&
           check.checksum == record.checksum && checksum(check) == record.checksum;
}
