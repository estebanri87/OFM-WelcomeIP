#pragma once
#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP


#include <Arduino.h>
#include <NetworkClient.h>
#include <string>

// Ring detection over the Smart Access Point's SIP server, or another SIP server
// such as a PBX the indoor station forwards to.
//
// The local API reports a call only when it ends. The SIP server sends its INVITE the
// moment the bell is pressed, to every device registered on the account the indoor
// station forwards its calls to. This listener registers as one more device of that
// account (TCP, port 5060 by default) and only ever answers 100 Trying, so the call is never taken
// and every other device keeps ringing. CANCEL -- picked up elsewhere, or timed out --
// ends the ring.
//
// The INVITE names the indoor station, not the outdoor station that was pressed, so a
// ring cannot be assigned to one outdoor station.
//
// Runs in its own FreeRTOS task, because connect and read block. The KNX loop only
// reads callCount() and ringing(); it never calls into the task.
class WipSipListener
{
  public:
    struct Settings
    {
        const char *host = nullptr;
        uint16_t port = 5060; // TCP
        const char *user = nullptr;
        const char *password = nullptr;
    };

    void setup(const Settings &s);

    // Counts calls; a change means a new call has started ringing.
    uint32_t callCount() const { return _callCount; }
    // true from the INVITE until CANCEL, BYE or the ring window runs out.
    bool ringing() const { return _ringing; }
    bool registered() const { return _registered; }

  private:
    TaskHandle_t _task = nullptr;
    NetworkClient _client;

    std::string _host;
    uint16_t _port = 5060;
    std::string _user;
    std::string _password;

    std::string _localIp;
    uint16_t _localPort = 0;
    std::string _callId;  // of our registration
    std::string _fromTag; // of our registration
    std::string _toTag;   // put on our final responses
    uint32_t _cseq = 0;
    bool _authSent = false;
    bool _connectFailed = false;

    std::string _rx;

    uint32_t _lastAttempt = 0;
    uint32_t _retryMs = 0;
    uint32_t _registerSentAt = 0; // 0 = no REGISTER waiting for its answer
    uint32_t _registeredAt = 0;
    uint32_t _refreshMs = 0;

    std::string _ringCallId;
    std::string _invite; // kept to answer a CANCEL with 487
    uint32_t _ringSince = 0;

    volatile uint32_t _callCount = 0;
    volatile bool _ringing = false;
    volatile bool _registered = false;

    static void taskRun(void *arg);
    void step();
    void connect();
    void disconnect(uint32_t retryMs);
    bool takeMessage(std::string &msg);
    void handle(const std::string &msg);
    void handleResponse(const std::string &msg);
    void onInvite(const std::string &msg);
    void onCancel(const std::string &msg);
    void endRing(const char *why);
    void sendRegister(const std::string *challenge, bool proxy);
    std::string authorization(const std::string &challenge, bool proxy, const std::string &uri);
    void respond(const std::string &request, int code, const char *reason);
    void send(const std::string &data);
};

#endif // OPENKNX_WELCOMEIP
