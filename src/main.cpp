#include <NativeEthernet.h>

#include "Controller.h"
#include "Pixels.h"
#include "Portal.h"
#include "SacnReceiver.h"

namespace {
constexpr unsigned networkLed = 22;
constexpr unsigned signalLed = 21;
constexpr uint8_t translatorEnablePin = 28;
constexpr unsigned ledStartupLowUs = 350;
Settings settings{};
SacnReceiver receiver;
Pixels pixels;
Portal portal;
IPAddress currentAddress;
fnet_mdns_desc_t mdns = nullptr;
bool receiverReady = false;
bool portalReady = false;
uint32_t lastServiceAttempt = 0;

void startNetwork() {
    uint8_t mac[6];
    readMac(mac);
    Ethernet.setStackHeap((outputCount == 8 ? 240 : 160) * 1024);
    Ethernet.setSocketNum(2);
    if (settings.fixedIp) {
        const uint32_t dns = settings.dns1 ? settings.dns1 : settings.dns2;
        Ethernet.begin(mac, IPAddress(settings.ip), IPAddress(dns),
                       IPAddress(settings.gateway), IPAddress(settings.mask));
    } else {
        // The FNET link service continues DHCP after begin() returns.
        Ethernet.begin(mac, 1);
    }
}

void updateNetwork(uint32_t now) {
    const IPAddress address = Ethernet.linkStatus() == LinkON ? Ethernet.localIP() : IPAddress();
    if (address != currentAddress) {
        currentAddress = address;
        receiver.stop();
        portal.stop();
        receiverReady = portalReady = false;
        if (mdns) fnet_mdns_release(mdns);
        mdns = nullptr;
        lastServiceAttempt = now - 1000;
        Serial.print("IP Ethernet : ");
        Serial.println(address);
    }
    if (!uint32_t(currentAddress) || now - lastServiceAttempt < 1000) return;
    if (receiverReady && portalReady && mdns) return;
    lastServiceAttempt = now;
    if (!receiverReady) receiverReady = receiver.begin();
    if (!portalReady) portalReady = portal.begin();
    if (!mdns) {
        fnet_mdns_params_t options{};
        options.netif_desc = fnet_netif_get_default();
        options.addr_family = AF_INET;
        options.rr_ttl = FNET_CFG_MDNS_RR_TTL;
        options.name = settings.hostname;
        mdns = fnet_mdns_init(&options);
    }
}

void showStatus(uint32_t now) {
    digitalWrite(networkLed, uint32_t(currentAddress) && (now / 500) % 2 == 0);
    digitalWrite(signalLed, uint32_t(currentAddress) && receiver.active() && (now / 125) % 2 == 0);
}
}

void setup() {
    digitalWriteFast(translatorEnablePin, LOW);
    pinMode(translatorEnablePin, OUTPUT);
    Serial.begin(115200);
    initBoardId();
    settings = loadSettings();
    Serial.printf("Contrôleur LED x%u – ID DIP %u – %s.local\n", outputCount, boardId(), settings.hostname);
    pinMode(networkLed, OUTPUT);
    pinMode(signalLed, OUTPUT);
    randomSeed(analogRead(A0));
    receiver.configure(settings);
    pixels.begin(settings);
    startNetwork();

    // DATA is already low on every output. Allow a full reset gap at DIN
    // after enabling the translator, before loop() can send the first frame.
    digitalWriteFast(translatorEnablePin, HIGH);
    delayMicroseconds(ledStartupLowUs);
}

void loop() {
    const uint32_t now = millis();
    updateNetwork(now);
    const bool changed = receiver.update(now);
    pixels.update(settings, receiver, now, changed);
    portal.update(now, settings, receiver.active());
    showStatus(now);
    if (portal.rebootDue(now)) {
        digitalWriteFast(translatorEnablePin, LOW);
        SCB_AIRCR = 0x05fa0004;
    }
}
