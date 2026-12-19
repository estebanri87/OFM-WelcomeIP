#include "WelcomeIPConfig.h"
#if defined(OPENKNX_WELCOMEIP) && defined(OPENKNX_WEBSERVER)

#include "WelcomeIPWebPage.h"
#include "NetworkModule.h"
#include "OpenKNX/Charset.hpp"
#include "OpenKNX/Network/Webserver/WebRequest.h"
#include "OpenKNX/Network/Webserver/WebResponse.h"
#include "OpenKNX/Network/Webserver/Webserver.h"
#include "WelcomeIPChannel.h"
#include "WelcomeIPModule.h"
#include <functional>

using namespace OpenKNX::Network;

namespace
{
    std::string htmlEscape(const std::string &s)
    {
        std::string r;
        r.reserve(s.size());
        for (char c : s)
        {
            switch (c)
            {
                case '&': r += "&amp;"; break;
                case '<': r += "&lt;"; break;
                case '>': r += "&gt;"; break;
                case '"': r += "&quot;"; break;
                case '\'': r += "&#39;"; break;
                default: r += c; break;
            }
        }
        return r;
    }

    std::string jsonEscape(const std::string &s)
    {
        std::string r;
        r.reserve(s.size());
        for (char c : s)
        {
            if (c == '"' || c == '\\') r += '\\';
            if ((uint8_t)c < 0x20) continue; // control characters have no place on the page
            r += c;
        }
        return r;
    }

    // ETS text parameter (ISO-8859-15, at most maxLen bytes) -> UTF-8
    std::string etsText(const char *s, size_t maxLen)
    {
        std::string r;
        OpenKNX::Charset::encodeUtf8(r, s, strnlen(s, maxLen));
        return r;
    }

    // Beschreibung des Kanals aus der ETS (ISO-8859-15) -> UTF-8
    std::string channelName(uint8_t channelIndex)
    {
        const char *s = (const char *)knx.paramData(WIP_ParamBlockOffset + channelIndex * WIP_ParamBlockSize + WIP_DeviceName);
        std::string r;
        OpenKNX::Charset::encodeUtf8(r, s, strnlen(s, WIP_DeviceNameLength));
        return r;
    }

    void sendHtml(WebResponse &res, const std::string &html)
    {
        res.setContentType("text/html; charset=UTF-8");
        res.setLayout(true);
        res.setActiveMenu("/wip");
        res.send(html.c_str());
    }

    void sendBack(WebResponse &res, const char *message)
    {
        std::string html = "<div class='container'><meta http-equiv='refresh' content='1;url=/wip'>";
        html += "<h1>WelcomeIP</h1><p>" + std::string(message) + "</p><p><a href='/wip'>Zurück</a></p></div>";
        sendHtml(res, html);
    }

    const char *channelTypeText(uint8_t type)
    {
        switch (type)
        {
            case WelcomeIPChannel::TYPE_OUTDOOR: return "Außenstation";
            case WelcomeIPChannel::TYPE_ACTUATOR: return "IP-Schaltaktor";
            case WelcomeIPChannel::TYPE_GENERIC: return "Generischer Datenpunkt";
            default: return "-";
        }
    }

    std::string deviceTypeText(uint16_t deviceTypeId)
    {
        const char *name = nullptr;
        switch (deviceTypeId)
        {
            case WelcomeIP::DT_SMART_ACCESS_POINT: name = "Smart Access Point"; break;
            case WelcomeIP::DT_CYLINDER: name = "Zylinder"; break;
            case WelcomeIP::DT_REPEATER: name = "Repeater"; break;
            case WelcomeIP::DT_RF_IP_GATEWAY: name = "RF/IP-Gateway"; break;
            case WelcomeIP::DT_OUTDOOR_STATION: name = "Außenstation"; break;
            case WelcomeIP::DT_INDOOR_STATION: name = "Innenstation"; break;
            case WelcomeIP::DT_IP_ACTUATOR: name = "IP-Schaltaktor"; break;
            case WelcomeIP::DT_GUARD_UNIT: name = "Concierge-Station"; break;
            case WelcomeIP::DT_ELEVATOR_CONTROLLER: name = "Aufzugssteuerung"; break;
            default: break;
        }
        const std::string id = std::to_string(deviceTypeId);
        return name ? std::string(name) + " (" + id + ")" : id;
    }

    // One cell that changes during operation. The same text goes into the page as HTML and
    // over the UI socket as JSON. A cell either always has a class or never: the page
    // script cannot remove one.
    struct Cell
    {
        std::string text;
        const char *cssClass = "";
    };

    Cell yesNo(bool value, const char *yesClass)
    {
        Cell c;
        c.text = value ? "ja" : "nein";
        c.cssClass = value ? yesClass : "gray";
        return c;
    }

    // Row ids of the live rows in the section "Verbindung", in the order of infoCell().
    const char *const infoIds[] = {"mq", "sap", "sip", "calls", "ring", "lock"};

    Cell infoCell(const WelcomeIPStatus &s, uint8_t row)
    {
        Cell c;
        switch (row)
        {
            case 0:
                c.text = s.connected ? "verbunden" : "getrennt";
                c.cssClass = s.connected ? "green" : "red";
                break;
            case 1:
                c.text = s.smartApSerial[0] ? s.smartApSerial : "(unbekannt)";
                break;
            case 2:
                c.text = !s.sipEnabled ? "nicht aktiviert" : s.sipRegistered ? "registriert" : "nicht registriert";
                c.cssClass = !s.sipEnabled ? "gray" : s.sipRegistered ? "green" : "red";
                break;
            case 3:
                c.text = s.sipEnabled ? std::to_string(s.sipCalls) : "-";
                break;
            case 4:
                c = yesNo(s.ringing, "yellow");
                break;
            default:
                c = yesNo(s.globalLock, "red");
                break;
        }
        return c;
    }

    std::string classAttr(const Cell &c)
    {
        return c.cssClass[0] ? " class='" + std::string(c.cssClass) + "'" : "";
    }
} // namespace

void WelcomeIPWebPage::setup()
{
    openknxNetwork.webserver.addMenuItem("WelcomeIP", "/wip", 62);
    openknxNetwork.webserver.addRoute(WEB_GET, "/wip", [this](WebRequest &req, WebResponse &res) { handleStatus(req, res); });
    openknxNetwork.webserver.addRoute(WEB_GET, "/wip/devices", [this](WebRequest &req, WebResponse &res) { handleDevices(req, res); });
    // A page connected: send every row once. Only noted here, sent in loop().
    openknxNetwork.webserver.ui.receiveMessage([this](const char *key, const char *data, size_t len) {
        (void)data;
        (void)len;
        if (strcmp(key, "connect") == 0) _sendAll = true;
    });
}

// row < infoRows: a row of the section "Verbindung", above that a channel. "" = no such row.
std::string WelcomeIPWebPage::rowJson(const WelcomeIPStatus &status, uint8_t row)
{
    if (row < infoRows)
    {
        const Cell c = infoCell(status, row);
        std::string json = "{\"id\":\"" + std::string(infoIds[row]) + "\",\"f\":{\"v\":\"" + jsonEscape(c.text) + "\"}";
        if (c.cssClass[0]) json += ",\"c\":{\"v\":\"" + std::string(c.cssClass) + "\"}";
        return json + "}";
    }
    const uint8_t channelIndex = row - infoRows;
    auto channel = static_cast<WelcomeIPChannel *>(_module.getChannel(channelIndex));
    if (channel == nullptr) return "";
    WelcomeIPChannelStatus s;
    channel->status(s);
    const Cell ring = yesNo(s.ringing, "yellow");
    const Cell lock = yesNo(s.locked, "red");
    std::string json = "{\"id\":\"c" + std::to_string(channelIndex + 1) + "\",\"f\":{";
    json += "\"ring\":\"" + ring.text + "\",\"lock\":\"" + lock.text + "\"},";
    json += "\"c\":{\"ring\":\"" + std::string(ring.cssClass) + "\",\"lock\":\"" + std::string(lock.cssClass) + "\"}}";
    return json;
}

void WelcomeIPWebPage::loop()
{
    auto &webserver = openknxNetwork.webserver;
    if (!webserver.ui.hasClients()) return;
    if (millis() - _lastSentMs < 500) return;
    _lastSentMs = millis();

    const bool all = _sendAll;
    _sendAll = false;

    // Device query finished since the page was built: the server renders the device table,
    // so reload. Repeated for a page that connects afterwards -- it may have been built
    // while the query was still running, and would wait forever otherwise.
    const uint32_t seq = _module.deviceSeq();
    if (seq != _renderedSeq && (all || seq != _reloadSeq))
    {
        static const char reload[] = "{\"reload\":1}";
        if (!webserver.txFits("wip", sizeof(reload) - 1))
        {
            if (all) _sendAll = true;
            return;
        }
        webserver.ui.sendMessage("wip", reload, sizeof(reload) - 1);
        _reloadSeq = seq;
        return;
    }

    WelcomeIPStatus status;
    _module.status(status);
    for (uint8_t i = 0; i < infoRows + WIP_ChannelCount; i++)
    {
        const std::string json = rowJson(status, i);
        if (json.empty()) continue;
        const size_t hash = std::hash<std::string>()(json);
        if (!all && hash == _sentHash[i]) continue;
        // send buffer full: carry on next time
        if (!webserver.txFits("wip", json.size()))
        {
            if (all) _sendAll = true;
            return;
        }
        webserver.ui.sendMessage("wip", json.c_str(), json.size());
        _sentHash[i] = hash;
    }
}

void WelcomeIPWebPage::handleStatus(WebRequest &req, WebResponse &res)
{
    (void)req;
    _renderedSeq = _module.deviceSeq();
    WelcomeIPStatus status;
    _module.status(status);
    std::string html = "<div class='container'><h1>WelcomeIP</h1>";

    html += "<h2>Verbindung</h2><table class='attribute-table'><tbody>";
    html += "<tr><td>Modul aktiv</td><td>" + std::string(status.active ? "ja" : "nein") + "</td></tr>";
    html += "<tr><td>Smart Access Point</td><td>" + htmlEscape(etsText((const char *)ParamWIP_WIPHost, WIP_WIPHostLength));
    html += ":" + std::to_string((unsigned)ParamWIP_WIPPort) + (ParamWIP_WIPTls ? " (TLS)" : " (ohne TLS)") + "</td></tr>";
    static const char *const infoLabels[] = {"MQTT", "SmartAP-Seriennummer", "SIP", "Anrufe über SIP", "Klingelt gerade", "Globale Sperre"};
    for (uint8_t i = 0; i < infoRows; i++)
    {
        const Cell c = infoCell(status, i);
        html += "<tr id='" + std::string(infoIds[i]) + "'><td>" + infoLabels[i] + "</td>";
        html += "<td data-f='v'" + classAttr(c) + ">" + htmlEscape(c.text) + "</td></tr>";
    }
    html += "</tbody></table>";

    html += "<h2>Kanäle</h2>";
    html += "<table><thead><tr><th>Kanal</th><th>Name</th><th>Typ</th><th>Seriennummer</th><th>Klingelt</th><th>Gesperrt</th></tr></thead><tbody>";
    uint8_t shown = 0;
    for (uint8_t i = 0; i < WIP_ChannelCount; i++)
    {
        auto channel = static_cast<WelcomeIPChannel *>(_module.getChannel(i));
        if (channel == nullptr) continue;
        shown++;
        WelcomeIPChannelStatus s;
        channel->status(s);
        const Cell ring = yesNo(s.ringing, "yellow");
        const Cell lock = yesNo(s.locked, "red");
        std::string serial = s.serial[0] ? htmlEscape(etsText(s.serial, sizeof(s.serial))) : "-";
        if (s.serialOutdoor[0])
            serial += "<br>Außenstation " + htmlEscape(etsText(s.serialOutdoor, sizeof(s.serialOutdoor)));
        const std::string n = std::to_string(i + 1);
        html += "<tr id='c" + n + "'><td>" + n + "</td><td>" + htmlEscape(channelName(i)) + "</td><td>" + channelTypeText(s.type) + "</td><td>" + serial + "</td>";
        html += "<td data-f='ring'" + classAttr(ring) + ">" + ring.text + "</td>";
        html += "<td data-f='lock'" + classAttr(lock) + ">" + lock.text + "</td></tr>";
    }
    if (shown == 0)
        html += "<tr><td colspan='6'>Kein Kanal aktiviert. Kanäle werden in der ETS auf dem Tab „Kanalauswahl“ aktiviert.</td></tr>";
    html += "</tbody></table>";
    html += "<p class='gray'>„Klingelt“ je Kanal folgt dem Klingelobjekt des Kanals: Die lokale API meldet einen Ruf erst, wenn er endet.</p>";

    html += "<h2>Geräte am Smart Access Point</h2>";
    if (_module.deviceQueryRunning())
        html += "<p class='yellow'>Abfrage läuft …</p>";
    else
    {
        html += "<p><a href='/wip/devices'>Geräte abfragen</a></p>";
        if (_module.deviceQueryFailed())
            html += "<p class='red'>Der Smart Access Point hat nicht geantwortet.</p>";
    }
    const uint8_t count = _module.deviceCount();
    if (count > 0)
    {
        html += "<table><thead><tr><th>Seriennummer</th><th>Typ</th><th>Kanäle</th><th>Name</th></tr></thead><tbody>";
        for (uint8_t i = 0; i < count; i++)
        {
            WelcomeIPDeviceInfo d;
            if (!_module.device(i, d)) break;
            html += "<tr><td>" + htmlEscape(d.serial) + "</td><td>" + htmlEscape(deviceTypeText(d.deviceTypeId)) + "</td>";
            html += "<td>" + std::to_string(d.channelCount) + "</td><td>" + htmlEscape(d.displayName) + "</td></tr>";
        }
        html += "</tbody></table>";
        const uint8_t total = _module.deviceTotal();
        if (total > count)
            html += "<p class='yellow'>Der Smart Access Point hat mehr Geräte gemeldet; angezeigt werden die ersten " + std::to_string(count) + ".</p>";
    }

    // base.js is loaded with defer: OpenKNX only exists from DOMContentLoaded on.
    html += "<script>document.addEventListener('DOMContentLoaded',function(){OpenKNX.on('wip',function(d){"
            "var j=JSON.parse(d);if(j.reload){location.reload();return;}"
            "var r=document.getElementById(j.id);if(!r)return;"
            "for(var k in j.f){var c=r.querySelector('[data-f=\"'+k+'\"]');if(c){c.textContent=j.f[k];if(j.c&&j.c[k])c.className=j.c[k];}}"
            "});});</script>";
    html += "</div>";
    sendHtml(res, html);
}

void WelcomeIPWebPage::handleDevices(WebRequest &req, WebResponse &res)
{
    (void)req;
    if (_module.requestDevices())
        sendBack(res, "Die Abfrage läuft und dauert einen Moment.");
    else
        sendBack(res, "Der Smart Access Point ist nicht verbunden.");
}

#endif
