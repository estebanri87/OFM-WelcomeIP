#pragma once
#include "WelcomeIPConfig.h"
#if defined(OPENKNX_WELCOMEIP) && defined(OPENKNX_WEBSERVER)

#include "knxprod.h"
#include <cstddef>
#include <cstdint>
#include <string>

class WelcomeIPModule;
struct WelcomeIPStatus;

namespace OpenKNX
{
    namespace Network
    {
        class WebRequest;
        class WebResponse;
    } // namespace Network
} // namespace OpenKNX

// Status page /wip in the web interface of OFM-Network: connection, channels and the
// devices the Smart Access Point reports. Live data travels over the shared UI socket
// (key "wip"). No door opener here -- the webserver has no authentication.
class WelcomeIPWebPage
{
  public:
    explicit WelcomeIPWebPage(WelcomeIPModule &module)
        : _module(module) {}

    void setup();
    // Called from the module's loop(): sends changed rows to open pages.
    void loop();

  private:
    // Live rows of the section "Verbindung"; the channel rows follow them in _sentHash.
    static constexpr uint8_t infoRows = 6;

    void handleStatus(OpenKNX::Network::WebRequest &req, OpenKNX::Network::WebResponse &res);
    void handleDevices(OpenKNX::Network::WebRequest &req, OpenKNX::Network::WebResponse &res);
    std::string rowJson(const WelcomeIPStatus &status, uint8_t row);

    WelcomeIPModule &_module;
    size_t _sentHash[infoRows + WIP_ChannelCount] = {}; // hash of the JSON last sent per row
    uint32_t _renderedSeq = 0; // deviceSeq() the page was last built with
    uint32_t _reloadSeq = 0;   // deviceSeq() the last reload was sent for
    uint32_t _lastSentMs = 0;
    volatile bool _sendAll = false;
};

#endif
