#pragma once
#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP


#include "WIPChannelOwnerModule.h"
#include "WipMqttLink.h"
#include "WipSipListener.h"
#if defined(OPENKNX_WEBSERVER)
#include "WelcomeIPWebPage.h"
#endif

#ifndef WIP_DEVICE_LIST
#define WIP_DEVICE_LIST 24
#endif

// One device of the last getAll response, copied out of the parse buffer.
struct WelcomeIPDeviceInfo
{
    char serial[20] = {};
    char displayName[48] = {}; // UTF-8, as sent by the Smart Access Point
    uint16_t deviceTypeId = 0;
    uint8_t channelCount = 0;
};

// What the web page shows of the module, the same as the console command "wip".
struct WelcomeIPStatus
{
    bool active = false;
    bool connected = false;
    bool sipEnabled = false;
    bool sipRegistered = false;
    uint32_t sipCalls = 0;
    bool ringing = false;
    bool globalLock = false;
    char smartApSerial[20] = {};
};

// Busch-Welcome IP door entry system on the KNX bus, via the Smart Access Point's
// local API (MQTT). Ring, door opener, door state and the IP actuator outputs.
// No video, no audio -- deliberately out of scope.
class WelcomeIPModule : public WIPChannelOwnerModule
{
  public:
    WelcomeIPModule();

    const std::string name() override;
    const std::string version() override;

    void setup(bool configured) override;
    void loop(bool configured) override;
    void processInputKo(GroupObject &ko) override;

    OpenKNX::Channel *createChannel(uint8_t _channelIndex) override;

    void showHelp() override;
    bool processCommand(const std::string command, bool debugKo) override;

    WipMqttLink &link() { return _link; }

    // Set from the global lock object; a channel checks it before opening.
    bool globallyLocked() const { return _globalLock; }
    // A channel reports its ring so the collective object can follow.
    void ringDetected();
    // A channel reports the late "call ended" message of the local API.
    void callEnded();

    void status(WelcomeIPStatus &s);

    // Device query (getAll), as the console command "wip devices". false = not connected.
    // Never waits: the answer arrives in the MQTT task and ends up in the device list.
    bool requestDevices();
    // true from requestDevices() until the answer is complete or overdue.
    bool deviceQueryRunning() const { return _deviceCollecting || _deviceRequested; }
    // true if the last requestDevices() got no answer.
    bool deviceQueryFailed() const { return _deviceFailed; }
    // Counts finished device queries, including the one after every connect.
    uint32_t deviceSeq() const { return _deviceSeq; }
    // Devices in the list / devices in the last response (more than fit are not kept).
    uint8_t deviceCount();
    uint8_t deviceTotal();
    // Copies one entry of the list. false = no such entry.
    bool device(uint8_t index, WelcomeIPDeviceInfo &d);

  private:
    WipMqttLink _link;
    WipSipListener _sip;
#if defined(OPENKNX_WEBSERVER)
    WelcomeIPWebPage _webPage{*this};
#endif

    // Device list. Filled by storeDevice() in the MQTT task, read in the KNX loop:
    // everything down to _deviceLastMs is only touched while holding _deviceMutex.
    SemaphoreHandle_t _deviceMutex = nullptr;
    WelcomeIPDeviceInfo _devices[WIP_DEVICE_LIST];
    uint8_t _deviceCount = 0;
    uint8_t _deviceTotal = 0;
    uint32_t _deviceLastMs = 0;
    volatile bool _deviceCollecting = false; // a response is arriving; written under the mutex
    volatile bool _deviceLog = false;        // console "wip devices": also log every device
    uint32_t _deviceRequested = 0;           // KNX loop only: when requestDevices() ran, 0 = not waiting
    bool _deviceFailed = false;              // KNX loop only
    uint32_t _deviceSeq = 0;                 // KNX loop only

    bool _globalLock = false;
    bool _lastConnected = false;
    uint32_t _ringAnyStarted = 0;

    uint32_t _sipCalls = 0;       // last callCount() seen
    uint32_t _sipLastCall = 0;    // when the last SIP ring started, 0 = never
    uint32_t _sipPulseStarted = 0;
    bool _sipRingOn = false;

    void dispatchDatapoint(const WelcomeIP::Address &a, const char *value);
    void handleSmartApDatapoint(const WelcomeIP::Address &a, bool on);
    void handleSipRing();
    void storeDevice(const WelcomeIP::Device &d);
    void handleDeviceList();
};

extern WelcomeIPModule openknxWelcomeIPModule;

#endif // OPENKNX_WELCOMEIP
