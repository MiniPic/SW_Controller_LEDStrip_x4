#include "Portal.h"
#include "Effects.h"

#include <NativeEthernet.h>
#include <algorithm>
#include <cctype>
#include <cstring>

namespace {
constexpr char style[] = R"HTML(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>Contrôleur LED sACN</title>
<style>
:root{color-scheme:light dark;font:16px system-ui,sans-serif}
body{max-width:66rem;margin:2rem auto;padding:0 1rem}
header{display:flex;align-items:baseline;justify-content:space-between;gap:1rem;flex-wrap:wrap}
fieldset{border:1px solid #8889;border-radius:.5rem;padding:1rem;margin:1.5rem 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(11rem,1fr));gap:.8rem}
.grid label{display:grid;gap:.3rem}.table{overflow:auto}
table{width:100%;border-collapse:collapse;text-align:left}th,td{padding:.35rem;border-bottom:1px solid #8885}
input,select,button{font:inherit;padding:.35rem}input[type=number]{width:5.5rem}
button{cursor:pointer}code{white-space:nowrap}output{display:block;margin:1rem 0}
</style></head><body>)HTML";

String ipText(const IPAddress& ip) {
    char text[16];
    snprintf(text, sizeof(text), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    return text;
}

String field(const char* label, const char* name, const String& value, unsigned size) {
    return String("<label>") + label + "<input name='" + name + "' maxlength='" +
           size + "' value='" + value + "' required></label>";
}

String numeric(const char* name, unsigned i, unsigned value, unsigned min, unsigned max, const char* label) {
    return String("<input aria-label='") + label + "' type='number' name='" + name +
           i + "' value='" + value + "' min='" + min + "' max='" + max + "' required>";
}

bool startsWith(const char* text, const char* prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void location(String& page, unsigned universe, unsigned offset) {
    page += String(universe + offset / universeSlots) + "/" + String(1 + offset % universeSlots);
}

String configuration(const Settings& settings, bool sacnActive) {
    String page;
    page.reserve(outputCount == 8 ? 21000 : 12500);
    page += style;
    page += String("<header><h1>Contrôleur LED ×") + outputCount +
            "</h1><a href='/documentation'>Documentation</a></header>";
    page += String("<p>Teensy 4.1 · ID DIP <code>") + boardId() + "</code> · Ethernet <code>" +
            ipText(Ethernet.localIP()) + "</code> · sACN " + (sacnActive ? "actif" : "en attente") + "</p>";
    page += "<form id='settings'><fieldset><legend>Identification</legend><div class='grid'>";
    page += field("Nom du contrôleur", "hostname", settings.hostname, 31);
    page += "</div></fieldset><fieldset><legend>Départs LED</legend>"
            "<p>L’adresse de départ est celle du dimmer du premier pixel. Saisir 0 LED pour désactiver un départ.</p>"
            "<div class='table'><table><thead><tr><th>Départ</th><th>Univers</th><th>Adresse</th>"
            "<th>LED</th><th>Type</th><th>Ordre sur le ruban</th></tr></thead><tbody>";
    constexpr char colors[] = "RGBW";
    for (unsigned i = 0; i < outputCount; ++i) {
        const Output& output = settings.outputs[i];
        page += String("<tr data-output><th scope='row'>") + (i + 1) + "</th><td>" +
                numeric("u", i, output.universe, 1, maxUniverse, "Univers") + "</td><td>" +
                numeric("a", i, output.address, 1, universeSlots, "Adresse DMX") + "</td><td>" +
                numeric("n", i, output.count, 0, maxPixels, "Nombre de LED") + "</td><td>";
        page += String("<select name='t") + i + "' aria-label='Type' data-type><option value='0'" +
                (!output.rgbw ? " selected" : "") + ">RGB</option><option value='1'" +
                (output.rgbw ? " selected" : "") + ">RGBW</option></select></td><td>";
        page += String("<select name='o") + i + "' aria-label='Ordre des couleurs' data-order>";
        for (unsigned type = 0; type < 2; ++type) {
            page += String("<optgroup data-type='") + type + "' label='" + (type ? "RGBW" : "RGB") + "'>";
            for (unsigned order = 0; order < (type ? 24u : 6u); ++order) {
                page += String("<option value='") + order + "'" +
                        (type == output.rgbw && order == output.order ? " selected" : "") + ">";
                const ColorOrder map = colorOrder(order);
                for (unsigned component = 0; component < 3 + type; ++component) {
                    page += colors[map.channels[component]];
                }
                page += "</option>";
            }
            page += "</optgroup>";
        }
        page += "</select></td></tr>";
    }
    page += "</tbody></table></div></fieldset><fieldset><legend>Ethernet</legend>";
    page += String("<label><input type='checkbox' name='fixed' value='1'") +
            (settings.fixedIp ? " checked" : "") + "> IP fixe (sinon DHCP)</label><div class='grid'>";
    page += field("Adresse IPv4", "ip", ipText(IPAddress(settings.ip)), 15);
    page += field("Masque", "mask", ipText(IPAddress(settings.mask)), 15);
    page += field("Passerelle", "gateway", ipText(IPAddress(settings.gateway)), 15);
    page += field("DNS primaire", "dns1", ipText(IPAddress(settings.dns1)), 15);
    page += field("DNS secondaire", "dns2", ipText(IPAddress(settings.dns2)), 15);
    page += String("</div></fieldset><fieldset><legend>Réception sACN</legend>") +
            "<label><input type='checkbox' name='multicast' value='1'" +
            (settings.multicast ? " checked" : "") +
            "> Rejoindre les groupes multicast (unicast toujours accepté)</label></fieldset>";
    page += R"HTML(<button type="submit">Enregistrer et redémarrer</button><output role="status"></output></form>
<script>
const form = document.querySelector('form');
const status = form.querySelector('output');
const button = form.querySelector('button');
for (const row of document.querySelectorAll('[data-output]')) {
  const type = row.querySelector('select[data-type]');
  const order = row.querySelector('select[data-order]');
  function updateOrder() {
    const index = Number(order.value) % 6;
    for (const group of order.querySelectorAll('optgroup')) {
      group.hidden = group.disabled = group.dataset.type !== type.value;
      if (!group.disabled && order.selectedOptions[0]?.parentElement !== group) group.children[index].selected = true;
    }
  }
  type.addEventListener('change', updateOrder);
  updateOrder();
}
form.addEventListener('submit', async event => {
  event.preventDefault();
  button.disabled = true;
  try {
    const reply = await fetch('/save', {method:'POST', headers:{'X-LED-Config':'1'},
      body:new URLSearchParams(new FormData(form))});
    status.textContent = await reply.text();
    if (!reply.ok) button.disabled = false;
  } catch {
    status.textContent = 'Le contrôleur ne répond plus. Vérifier son adresse Ethernet.';
    button.disabled = false;
  }
});
</script></body></html>)HTML";
    return page;
}

String documentation(const Settings& settings) {
    String page;
    page.reserve(9300);
    page += style;
    page += "<header><h1>Documentation</h1><a href='/'>Configuration</a></header>"
            "<h2>Patch DMX</h2><p>RGB : dimmer, rouge, vert, bleu. RGBW : dimmer, rouge, vert, bleu, blanc. "
            "Le dimmer du pixel agit aussi sur le blanc et les effets. L’ordre sur le ruban est indépendant "
            "du patch et accepte les 6 permutations RGB ou les 24 permutations RGBW.</p>"
            "<p>Après le canal 512, le patch continue au canal 1 de l’univers suivant, même au milieu d’un pixel. "
            "Trois canaux suivent les pixels de chaque départ.</p>"
            "<div class='table'><table><thead><tr><th>Départ</th><th>GPIO</th><th>Début univers/adresse</th><th>Strobe</th>"
            "<th>Effet</th><th>Vitesse</th></tr></thead><tbody>";
    for (unsigned i = 0; i < outputCount; ++i) {
        const Output& output = settings.outputs[i];
        page += String("<tr><th scope='row'>") + (i + 1) + "</th><td>" + outputPins[i] + "</td>";
        if (!output.count) {
            page += "<td colspan='4'>Désactivé</td></tr>";
            continue;
        }
        page += "<td>";
        location(page, output.universe, output.address - 1);
        for (unsigned j = 0; j < 3; ++j) {
            page += "</td><td>";
            location(page, output.universe, controlsOffset(output) + j);
        }
        page += "</td></tr>";
    }
    page += "</tbody></table></div><h2>Strobe</h2><ul>"
            "<li>0 à 10 : affichage continu.</li><li>11 à 128 : strobe sur le départ entier.</li>"
            "<li>129 à 254 : un pixel choisi à chaque flash.</li><li>255 : un pixel tiré à chaque rafraîchissement.</li>"
            "</ul><p>Dans les deux plages strobe, la fréquence augmente de 0,5 Hz jusqu’à 20 Hz selon le temps de "
            "rafraîchissement. Les flashs durent environ 100 ms à basse fréquence et raccourcissent à haute "
            "fréquence pour laisser les LED éteintes entre deux flashs. Le strobe s’applique aussi aux effets.</p>"
            "<h2>Effets</h2><p>Les animations 1D sont adaptées au Teensy, avec les noms et identifiants WLED correspondants. "
            "Le canal Effet couvre toute la plage 0 à 255. Les seuils de sélection sont indiqués séparément des identifiants WLED. "
            "La vitesse 0 fige l’animation et 1 à 255 l’accélère. "
            "Les effets 2D et audio ne sont pas inclus.</p><div class='table'><table><thead>"
            "<tr><th>Valeurs DMX</th><th>Identifiant WLED</th><th>Effet</th></tr></thead><tbody>";
    for (unsigned first = 0; first < 256;) {
        const Effect& effect = effectForDmx(first);
        unsigned last = first;
        while (last < 255 && effectForDmx(last + 1).id == effect.id) ++last;
        page += String("<tr><td>") + first;
        if (last != first) page += String("–") + last;
        page += String("</td><td>") + effect.id + "</td><td>" + effect.name + "</td></tr>";
        first = last + 1;
    }
    page += "</tbody></table></div><p><a href='https://kno.wled.ge/features/effects/'>Catalogue WLED</a></p>"
            "<h2>Identification de la carte</h2><p>L’ID affiché sur la page de configuration est lu sur les quatre DIP. "
            "De DIP 1 à DIP 4, les poids sont 1, 2, 4 et 8. Additionner les poids des interrupteurs sur ON "
            "pour obtenir l’ID décimal de 0 à 15. Actualiser la page après un changement.</p>"
            "<h2>Réseau et diagnostic</h2><p>Ouvrir l’IP du contrôleur ou son nom suivi de .local. "
            "Le moniteur USB série (115200) affiche aussi l’adresse. En IP fixe, "
            "le DNS secondaire est utilisé quand le DNS primaire vaut 0.0.0.0.</p>"
            "<p>Réception IPv4 UDP 5568. Une source prioritaire prend la main par univers. "
            "À priorité égale, la première source conserve la main. Après 2,5 s sans trame acceptée, "
            "les canaux de l’univers passent à zéro. Le voyant réseau clignote quand l’adresse Ethernet est active et le voyant sACN quand des trames sont reçues.</p>"
            "</body></html>";
    return page;
}

bool number(const char* value, unsigned max, unsigned& result) {
    if (!*value) return false;
    result = 0;
    for (; *value; ++value) {
        if (*value < '0' || *value > '9') return false;
        result = result * 10 + unsigned(*value - '0');
        if (result > max) return false;
    }
    return true;
}

bool getField(const char* form, const char* name, char* result, size_t capacity) {
    const size_t keyLength = strlen(name);
    while (*form) {
        const char* end = strchr(form, '&');
        if (!end) end = form + strlen(form);
        if (size_t(end - form) > keyLength && form[keyLength] == '=' &&
            !strncmp(form, name, keyLength)) {
            const char* value = form + keyLength + 1;
            const size_t length = end - value;
            if (length >= capacity) return false;
            memcpy(result, value, length);
            result[length] = 0;
            return true;
        }
        form = *end ? end + 1 : end;
    }
    return false;
}

bool readSettings(const char* form, Settings& candidate) {
    char value[32];
    if (!getField(form, "hostname", candidate.hostname, sizeof(candidate.hostname))) return false;
    candidate.fixedIp = getField(form, "fixed", value, sizeof(value)) && !strcmp(value, "1");
    candidate.multicast = getField(form, "multicast", value, sizeof(value)) && !strcmp(value, "1");
    const char* ipNames[] = {"ip", "mask", "gateway", "dns1", "dns2"};
    uint32_t* ips[] = {&candidate.ip, &candidate.mask, &candidate.gateway, &candidate.dns1, &candidate.dns2};
    for (unsigned i = 0; i < 5; ++i) {
        IPAddress ip;
        if (!getField(form, ipNames[i], value, sizeof(value)) || !ip.fromString(value)) return false;
        *ips[i] = uint32_t(ip);
    }
    for (unsigned i = 0; i < outputCount; ++i) {
        unsigned parsed[5]{};
        constexpr unsigned maximum[] = {maxUniverse, universeSlots, maxPixels, 1, 23};
        constexpr char names[] = "uanto";
        for (unsigned k = 0; k < 5; ++k) {
            const char fieldName[] = {names[k], char('0' + i), 0};
            if (!getField(form, fieldName, value, sizeof(value)) ||
                !number(value, maximum[k], parsed[k])) return false;
        }
        candidate.outputs[i] = {uint16_t(parsed[0]), uint16_t(parsed[1]), uint16_t(parsed[2]),
                                uint8_t(parsed[3]), uint8_t(parsed[4])};
    }
    return validSettings(candidate);
}

bool header(const char* request, const char* end, const char* name, char* result, size_t size) {
    const size_t nameLength = strlen(name);
    for (const char* line = strstr(request, "\r\n"); line && line < end;) {
        const char* start = line + 2;
        line = strstr(start, "\r\n");
        if (!line || size_t(line - start) <= nameLength || start[nameLength] != ':' ||
            strncasecmp(start, name, nameLength)) continue;
        start += nameLength + 1;
        while (start != line && (*start == ' ' || *start == '\t')) ++start;
        const size_t count = line - start;
        if (count >= size) return false;
        memcpy(result, start, count);
        result[count] = 0;
        return true;
    }
    return false;
}

bool validHost(const char* request, const char* boundary, const Settings& settings) {
    char host[64];
    if (!header(request, boundary, "Host", host, sizeof(host))) return false;
    if (char* port = strchr(host, ':')) {
        if (strcmp(port, ":80")) return false;
        *port = 0;
    }
    const String ip = ipText(Ethernet.localIP());
    const String local = String(settings.hostname) + ".local";
    return !strcmp(host, ip.c_str()) || !strcasecmp(host, settings.hostname) ||
           !strcasecmp(host, local.c_str());
}
}

bool Portal::begin() {
    stop();
    listener_ = fnet_socket(AF_INET, SOCK_STREAM, 0);
    if (!listener_) return false;
    fnet_sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = fnet_htons(80);
    if (fnet_socket_bind(listener_, reinterpret_cast<fnet_sockaddr*>(&address), sizeof(address)) == FNET_ERR ||
        fnet_socket_listen(listener_, 2) == FNET_ERR) {
        stop();
        return false;
    }
    return true;
}

void Portal::closeClient() {
    if (client_) fnet_socket_close(client_);
    client_ = nullptr;
    read_ = sent_ = 0;
    response_ = "";
}

void Portal::stop() {
    closeClient();
    if (listener_) fnet_socket_close(listener_);
    listener_ = nullptr;
}

void Portal::respond(const char* status, const char* type, const String& body) {
    response_.reserve(body.length() + 180);
    response_ = String("HTTP/1.1 ") + status + "\r\nConnection: close\r\n"
                "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                "Content-Type: " + type + "; charset=utf-8\r\nContent-Length: " + body.length() +
                "\r\n\r\n";
    response_ += body;
}

void Portal::process(const Settings& settings, bool sacnActive, uint32_t now) {
    char* boundary = strstr(request_, "\r\n\r\n");
    if (!boundary) return;
    if (startsWith(request_, "GET / HTTP/")) {
        respond("200 OK", "text/html", configuration(settings, sacnActive));
    } else if (startsWith(request_, "GET /documentation HTTP/")) {
        respond("200 OK", "text/html", documentation(settings));
    } else if (startsWith(request_, "POST /save HTTP/")) {
        char value[48];
        unsigned length;
        if (!header(request_, boundary, "Content-Length", value, sizeof(value)) ||
            !number(value, sizeof(request_) - 1, length) ||
            size_t(boundary + 4 - request_) + length >= sizeof(request_) ||
            !header(request_, boundary, "Content-Type", value, sizeof(value)) ||
            !startsWith(value, "application/x-www-form-urlencoded")) {
            respond("400 Bad Request", "text/plain", "Formulaire invalide.");
            return;
        }
        if (!validHost(request_, boundary, settings) ||
            !header(request_, boundary, "X-LED-Config", value, sizeof(value)) || strcmp(value, "1")) {
            respond("403 Forbidden", "text/plain", "Ouvrir la page de configuration via son IPv4 ou son nom .local.");
            return;
        }
        if (read_ < size_t(boundary + 4 - request_) + length) return;
        boundary[4 + length] = 0;
        Settings candidate{};
        if (!readSettings(boundary + 4, candidate)) {
            respond("422 Unprocessable Content", "text/plain",
                    "Vérifier le nom, les adresses IPv4 et le patch DMX, y compris les trois canaux de contrôle.");
        } else if (rebootPending_) {
            respond("409 Conflict", "text/plain", "Redémarrage déjà demandé.");
        } else if (!saveSettings(candidate)) {
            respond("500 Internal Server Error", "text/plain", "L’enregistrement en mémoire a échoué.");
        } else {
            const String address = candidate.fixedIp ? ipText(IPAddress(candidate.ip)) :
                                   String(candidate.hostname) + ".local";
            respond("200 OK", "text/plain", String("Configuration enregistrée. Après redémarrage : http://") + address + "/");
            rebootPending_ = true;
            rebootAt_ = now + 2500;
        }
    } else {
        respond("404 Not Found", "text/plain", "Page introuvable.");
    }
}

void Portal::update(uint32_t now, const Settings& settings, bool sacnActive) {
    if (!listener_) return;
    if (!client_) {
        fnet_sockaddr remote{};
        fnet_size_t size = sizeof(remote);
        client_ = fnet_socket_accept(listener_, &remote, &size);
        if (!client_) return;
        deadline_ = now + 4000;
    }
    if (int32_t(now - deadline_) >= 0) {
        closeClient();
        return;
    }
    if (response_.length()) {
        const size_t remaining = response_.length() - sent_;
        const auto count = fnet_socket_send(client_, response_.c_str() + sent_,
                                            std::min(size_t(1400), remaining), 0);
        if (count > 0) sent_ += count;
        if (sent_ == response_.length()) closeClient();
        return;
    }
    const size_t room = sizeof(request_) - read_ - 1;
    if (!room) {
        respond("413 Content Too Large", "text/plain", "Requête trop longue.");
        return;
    }
    const auto count = fnet_socket_recv(client_, request_ + read_, room, 0);
    if (count > 0) {
        read_ += count;
        request_[read_] = 0;
        process(settings, sacnActive, now);
    }
}

bool Portal::rebootDue(uint32_t now) const {
    return rebootPending_ && int32_t(now - rebootAt_) >= 0;
}
