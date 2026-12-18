#pragma once
#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP


#include "WIPChannelOwnerModule.h"
#include "WipMqttLink.h"
#include "WipSipListener.h"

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

  private:
    WipMqttLink _link;
    WipSipListener _sip;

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
};

extern WelcomeIPModule openknxWelcomeIPModule;

#endif // OPENKNX_WELCOMEIP
