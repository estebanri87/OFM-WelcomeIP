#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP

#include "WelcomeIPModule.h"
#include "WelcomeIPChannel.h"
#include <stdio.h>

// The collective ring object always pulses -- unlike a channel it has no single call to
// follow, because a second station may ring while the first one is still active.
#define WIP_RING_ANY_PULSE_MS 1000

// A getAll response is parsed in one go, so its devices follow each other within
// milliseconds: this much silence after a device means the list is complete.
#define WIP_DEVICE_LIST_DONE_MS 500
// How long requestDevices() waits for the first device before it reports a failure.
#define WIP_DEVICE_LIST_TIMEOUT_MS 10000

// "Aktiv" in the module list of OpenKNX/Common. Without that list the module is on.
static bool moduleEnabled()
{
#ifdef ParamBASE_ModuleEnabled_WIP
    return ParamBASE_ModuleEnabled_WIP;
#else
    return true;
#endif
}

WelcomeIPModule::WelcomeIPModule()
    : WIPChannelOwnerModule(WIP_ChannelCount)
{
}

const std::string WelcomeIPModule::name()
{
    return "WelcomeIP";
}

const std::string WelcomeIPModule::version()
{
    return "0.1.0";
}

OpenKNX::Channel *WelcomeIPModule::createChannel(uint8_t _channelIndex)
{
    // Nur aktivierte, nicht suspendierte Geraete anlegen (Kanalauswahl).
    if (!ParamWIP_CHActive || ParamWIP_CHSuspended) return nullptr;
    return new WelcomeIPChannel(_channelIndex, *this);
}

void WelcomeIPModule::setup(bool configured)
{
    WIPChannelOwnerModule::setup(configured);
    if (!configured || !moduleEnabled()) return;

    _link.onDatapoint([this](const WelcomeIP::Address &a, const char *value) {
        dispatchDatapoint(a, value);
    });
    _deviceMutex = xSemaphoreCreateMutex();
    _link.onDevice([this](const WelcomeIP::Device &d) { storeDevice(d); });

    WipMqttLink::Settings s;
    s.host = (const char *)ParamWIP_WIPHost;
    s.port = ParamWIP_WIPPort;
    s.username = (const char *)ParamWIP_WIPUser;
    s.password = (const char *)ParamWIP_WIPPass;
    s.tls = ParamWIP_WIPTls;
    // TODO(Stufe3): ParamWIP_WIPCertCheck == 1 loads /wip_ca.pem from LittleFS.
    s.caCert = nullptr;
    // A getAll response is 17-50 KB of JSON; the 1 KB default would reconnect forever.
    s.rxBufferSize = 64 * 1024;
    _link.setup(s);

    if (ParamWIP_WIPSipEnable)
    {
        // 0.0.0.0 means the Smart Access Point (API host); otherwise a SIP server of its
        // own, e.g. a PBX the indoor station forwards to.
        WipSipListener::Settings sip;
        const uint32_t sipServer = ParamWIP_WIPSipServer;
        char sipHost[16]; // setup() copies the host
        if (sipServer)
        {
            snprintf(sipHost, sizeof(sipHost), "%u.%u.%u.%u", (unsigned)(sipServer >> 24) & 0xFF,
                     (unsigned)(sipServer >> 16) & 0xFF, (unsigned)(sipServer >> 8) & 0xFF, (unsigned)sipServer & 0xFF);
            sip.host = sipHost;
        }
        else
            sip.host = s.host;
        sip.port = ParamWIP_WIPSipPort;
        sip.user = (const char *)ParamWIP_WIPSipUser;
        sip.password = (const char *)ParamWIP_WIPSipPass;
        _sip.setup(sip);
    }
#if defined(OPENKNX_WEBSERVER)
    _webPage.setup();
#endif
}

void WelcomeIPModule::loop(bool configured)
{
    WIPChannelOwnerModule::loop(configured);
    if (!configured || !moduleEnabled()) return;

    _link.loop();

    const bool up = _link.connected();
    if (up != _lastConnected)
    {
        _lastConnected = up;
        KoWIP_WIPConnected.value(up, DPT_Switch);
        KoWIP_WIPDiag.value(up ? "API verbunden" : "API getrennt", DPT_String_8859_1);
    }

    if (_ringAnyStarted && delayCheck(_ringAnyStarted, WIP_RING_ANY_PULSE_MS))
    {
        _ringAnyStarted = 0;
        KoWIP_WIPRingAny.value(false, DPT_Switch);
    }

    if (ParamWIP_WIPSipEnable) handleSipRing();
    handleDeviceList();
#if defined(OPENKNX_WEBSERVER)
    _webPage.loop();
#endif
}

// Runs in the MQTT task, once per device of a getAll response. The strings of d are only
// valid during this call.
void WelcomeIPModule::storeDevice(const WelcomeIP::Device &d)
{
    if (_deviceLog)
        logInfoP("%-16s type=%-3u ch=%-2u %s", d.serial, (unsigned)d.deviceTypeId,
                 (unsigned)d.channelCount, d.displayName ? d.displayName : "");

    xSemaphoreTake(_deviceMutex, portMAX_DELAY);
    if (!_deviceCollecting)
    {
        // first device of a new response replaces the old list
        _deviceCollecting = true;
        _deviceCount = 0;
        _deviceTotal = 0;
    }
    if (_deviceCount < WIP_DEVICE_LIST)
    {
        WelcomeIPDeviceInfo &e = _devices[_deviceCount++];
        e = WelcomeIPDeviceInfo();
        strncpy(e.serial, d.serial ? d.serial : "", sizeof(e.serial) - 1);
        strncpy(e.displayName, d.displayName ? d.displayName : "", sizeof(e.displayName) - 1);
        e.deviceTypeId = d.deviceTypeId;
        e.channelCount = d.channelCount;
    }
    if (_deviceTotal < 255) _deviceTotal++;
    _deviceLastMs = millis();
    xSemaphoreGive(_deviceMutex);
}

// KNX loop: closes the device list once the response is through, and gives up on a
// request that was never answered.
void WelcomeIPModule::handleDeviceList()
{
    if (_deviceCollecting)
    {
        xSemaphoreTake(_deviceMutex, portMAX_DELAY);
        const bool done = delayCheck(_deviceLastMs, WIP_DEVICE_LIST_DONE_MS);
        if (done) _deviceCollecting = false;
        xSemaphoreGive(_deviceMutex);
        if (!done) return;
        _deviceRequested = 0;
        _deviceFailed = false;
        _deviceSeq++;
    }
    else if (_deviceRequested && delayCheck(_deviceRequested, WIP_DEVICE_LIST_TIMEOUT_MS))
    {
        _deviceRequested = 0;
        _deviceFailed = true;
        _deviceSeq++;
    }
}

bool WelcomeIPModule::requestDevices()
{
    if (!_link.connected()) return false;
    _link.requestGetAll();
    _deviceFailed = false;
    _deviceRequested = millis();
    if (_deviceRequested == 0) _deviceRequested = 1;
    return true;
}

uint8_t WelcomeIPModule::deviceCount()
{
    xSemaphoreTake(_deviceMutex, portMAX_DELAY);
    const uint8_t count = _deviceCount;
    xSemaphoreGive(_deviceMutex);
    return count;
}

uint8_t WelcomeIPModule::deviceTotal()
{
    xSemaphoreTake(_deviceMutex, portMAX_DELAY);
    const uint8_t total = _deviceTotal;
    xSemaphoreGive(_deviceMutex);
    return total;
}

bool WelcomeIPModule::device(uint8_t index, WelcomeIPDeviceInfo &d)
{
    xSemaphoreTake(_deviceMutex, portMAX_DELAY);
    const bool found = index < _deviceCount;
    if (found) d = _devices[index];
    xSemaphoreGive(_deviceMutex);
    return found;
}

void WelcomeIPModule::status(WelcomeIPStatus &s)
{
    s.active = moduleEnabled();
    s.connected = _link.connected();
    s.sipEnabled = ParamWIP_WIPSipEnable;
    s.sipRegistered = _sip.registered();
    s.sipCalls = _sip.callCount();
    s.ringing = _ringAnyStarted != 0 || _sip.ringing();
    s.globalLock = _globalLock;
    strncpy(s.smartApSerial, _link.smartApSerial(), sizeof(s.smartApSerial) - 1);
}

void WelcomeIPModule::ringDetected()
{
    KoWIP_WIPRingAny.value(true, DPT_Switch);
    _ringAnyStarted = millis();
    if (_ringAnyStarted == 0) _ringAnyStarted = 1;
}

// The local API reports a call only when it ends, up to 30 s after the bell. If SIP
// already reported that call, the collective object pulsed back then; a second pulse
// would sound like a second visitor.
void WelcomeIPModule::callEnded()
{
    if (_sipLastCall && !delayCheck(_sipLastCall, 60000)) return;
    ringDetected();
}

// Polls the SIP task; KNX objects are only written here, in the KNX loop.
void WelcomeIPModule::handleSipRing()
{
    const uint32_t calls = _sip.callCount();
    if (calls != _sipCalls)
    {
        _sipCalls = calls;
        _sipLastCall = millis();
        if (_sipLastCall == 0) _sipLastCall = 1;
        _sipRingOn = true;
        KoWIP_WIPSipRing.value(true, DPT_Switch);
        ringDetected();
        _sipPulseStarted = _sipLastCall;
    }
    if (!_sipRingOn) return;

    // 0 = pulse, 1 = for the duration of the call (ends with CANCEL from the server)
    const bool ended = ParamWIP_WIPSipRingMode
                           ? !_sip.ringing()
                           : delayCheck(_sipPulseStarted, ParamWIP_WIPSipPulse * 100);
    if (ended)
    {
        _sipRingOn = false;
        KoWIP_WIPSipRing.value(false, DPT_Switch);
    }
}

void WelcomeIPModule::processInputKo(GroupObject &ko)
{
    WIPChannelOwnerModule::processInputKo(ko);
    if (!moduleEnabled()) return;

    const uint16_t asap = ko.asap();
    if (asap == WIP_KoWIPLockAll)
    {
        _globalLock = ko.value(DPT_Enable);
        return;
    }
    if (!ParamWIP_WIPSapEnable) return;

    const char *serial = _link.smartApSerial();
    if (!serial[0]) return;

    WelcomeIP::Address a;
    strncpy(a.serial, serial, sizeof(a.serial) - 1);
    a.dp = 0;
    a.output = false;

    switch (asap)
    {
        case WIP_KoWIPSapMute:
            a.channel = WelcomeIP::SAP_CH_MUTE;
            _link.setDatapoint(a, ko.value(DPT_Switch) ? "1" : "0", false);
            break;
        case WIP_KoWIPSapDayNight:
            a.channel = WelcomeIP::SAP_CH_DAYNIGHT;
            // 1.024 has no named constant in the knx library.
            _link.setDatapoint(a, ko.value(Dpt(1, 24)) ? "1" : "0", false);
            break;
        case WIP_KoWIPSapBinOut:
            a.channel = WelcomeIP::SAP_CH_BINARY_OUT;
            _link.setDatapoint(a, ko.value(DPT_Switch) ? "1" : "0", false);
            break;
    }
}

// Runs in the KNX loop (WipMqttLink queues and defers), so touching KNX is safe here.
void WelcomeIPModule::dispatchDatapoint(const WelcomeIP::Address &a, const char *value)
{
    const bool on = value && value[0] == '1';

    if (ParamWIP_WIPSapEnable)
    {
        const char *sap = _link.smartApSerial();
        if (sap[0] && strcmp(a.serial, sap) == 0)
        {
            handleSmartApDatapoint(a, on);
            return;
        }
    }

    for (uint8_t i = 0; i < getNumberOfChannels(); i++)
    {
        auto *channel = static_cast<WelcomeIPChannel *>(getChannel(i));
        if (channel) channel->onDatapoint(a, value);
    }
}

void WelcomeIPModule::handleSmartApDatapoint(const WelcomeIP::Address &a, bool on)
{
    if (!a.output) return;
    switch (a.channel)
    {
        case WelcomeIP::SAP_CH_DOORBELL:
            KoWIP_WIPSapDoorbell.value(on, DPT_Switch);
            if (on) ringDetected();
            break;
        case WelcomeIP::SAP_CH_MUTE:
            KoWIP_WIPSapMuteStat.value(on, DPT_Switch);
            break;
        case WelcomeIP::SAP_CH_BINARY_IN:
            KoWIP_WIPSapBinIn.value(on, DPT_Switch);
            break;
        case WelcomeIP::SAP_CH_ALARM:
            KoWIP_WIPSapAlarm.value(on, DPT_Alarm);
            break;
        case WelcomeIP::SAP_CH_TAMPER:
            KoWIP_WIPSapTamper.value(on, DPT_Alarm);
            break;
    }
}

void WelcomeIPModule::showHelp()
{
    openknx.console.printHelpLine("wip", "Welcome IP status");
    openknx.console.printHelpLine("wip devices", "Request the device model (getAll)");
    openknx.console.printHelpLine("wip set <sn> <ch> <dp> <val>", "Write an input datapoint");
    openknx.console.printHelpLine("wip raw on|off", "Log every received payload");
}

bool WelcomeIPModule::processCommand(const std::string command, bool debugKo)
{
    if (command.rfind("wip", 0) != 0) return false;

    if (command == "wip")
    {
        logInfoP("active: %s", moduleEnabled() ? "yes" : "no");
        logInfoP("host: %s:%u tls=%s", (const char *)ParamWIP_WIPHost,
                 (unsigned)ParamWIP_WIPPort, ParamWIP_WIPTls ? "yes" : "no");
        logInfoP("connected: %s", _link.connected() ? "yes" : "no");
        logInfoP("SmartAP serial: %s",
                 _link.smartApSerial()[0] ? _link.smartApSerial() : "(unknown)");
        if (ParamWIP_WIPSipEnable)
            logInfoP("SIP: %s, calls: %u", _sip.registered() ? "registered" : "not registered",
                     (unsigned)_sip.callCount());
        logInfoP("channels: %u, global lock: %s",
                 (unsigned)getNumberOfChannels(), _globalLock ? "on" : "off");
        return true;
    }

    if (command == "wip devices")
    {
        _deviceLog = true; // storeDevice() logs from now on
        _link.requestGetAll();
        logInfoP("getAll requested");
        return true;
    }

    if (command.rfind("wip set ", 0) == 0)
    {
        char sn[24] = {}, val[24] = {};
        unsigned ch = 0, dp = 0;
        if (sscanf(command.c_str() + 8, "%23s %u %u %23s", sn, &ch, &dp, val) != 4)
        {
            logErrorP("usage: wip set <sn> <ch> <dp> <val>");
            return true;
        }
        WelcomeIP::Address a;
        strncpy(a.serial, sn, sizeof(a.serial) - 1);
        a.channel = (uint8_t)ch;
        a.dp = (uint8_t)dp;
        a.output = false;
        logInfoP("set %s ch%u dp%u = %s: %s", sn, ch, dp, val,
                 _link.setDatapoint(a, val, false) ? "sent" : "failed");
        return true;
    }

    if (command.rfind("wip raw", 0) == 0)
    {
        _link.rawLog = (command.find("on") != std::string::npos);
        logInfoP("raw logging %s", _link.rawLog ? "on" : "off");
        return true;
    }

    return false;
}

#endif // OPENKNX_WELCOMEIP
