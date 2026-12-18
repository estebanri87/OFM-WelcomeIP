#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP

#include "WipSipListener.h"
#include "OpenKNX.h"
#include <MD5Builder.h>
#include <esp_random.h>
#include <strings.h>

static constexpr uint16_t SIP_PORT = 5060;
static constexpr uint32_t EXPIRES_S = 300;
static constexpr uint32_t RETRY_MS = 10000;          // after a lost or failed connection
static constexpr uint32_t REJECT_RETRY_MS = 60000;   // after the server refused us
static constexpr uint32_t ANSWER_TIMEOUT_MS = 10000; // for a REGISTER
// How long an INVITE counts as ringing when no CANCEL comes. The Smart Access Point
// ends an unanswered call after about 30 s.
static constexpr uint32_t RING_WINDOW_MS = 45000;
static constexpr size_t RX_MAX = 8192; // an INVITE with SDP is about 1.3 KB
static const char *USER_AGENT = "OpenKNX-WelcomeIP";

static std::string randomHex(size_t len)
{
    static const char *hex = "0123456789abcdef";
    std::string s;
    while (s.size() < len)
    {
        uint32_t r = esp_random();
        for (int i = 0; i < 8 && s.size() < len; i++, r >>= 4) s += hex[r & 0xF];
    }
    return s;
}

static std::string md5(const std::string &s)
{
    MD5Builder md;
    md.begin();
    md.add((const uint8_t *)s.data(), s.size());
    md.calculate();
    return md.toString().c_str();
}

static std::string trim(const std::string &s)
{
    const size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return "";
    return s.substr(b, s.find_last_not_of(" \t") - b + 1);
}

// Calls fn for every header `name` (or its one-letter compact form), in message order.
template <typename Fn>
static void forEachHeader(const std::string &msg, const char *name, char compact, Fn fn)
{
    size_t pos = msg.find("\r\n");
    while (pos != std::string::npos)
    {
        pos += 2;
        const size_t end = msg.find("\r\n", pos);
        if (end == std::string::npos || end == pos) return;
        const size_t colon = msg.find(':', pos);
        if (colon != std::string::npos && colon < end)
        {
            const std::string key = trim(msg.substr(pos, colon - pos));
            const bool match = strcasecmp(key.c_str(), name) == 0 ||
                               (compact && key.size() == 1 && tolower(key[0]) == compact);
            if (match) fn(trim(msg.substr(colon + 1, end - colon - 1)));
        }
        pos = end;
    }
}

static std::string header(const std::string &msg, const char *name, char compact = 0)
{
    std::string value;
    bool found = false;
    forEachHeader(msg, name, compact, [&](const std::string &v) {
        if (!found) value = v;
        found = true;
    });
    return value;
}

// key="value" or key=token from a Digest challenge.
static std::string authParam(const std::string &challenge, const char *key)
{
    const size_t keyLen = strlen(key);
    for (size_t pos = 0; (pos = challenge.find('=', pos)) != std::string::npos; pos++)
    {
        size_t k = pos;
        while (k > 0 && challenge[k - 1] == ' ') k--;
        if (k < keyLen || strncasecmp(challenge.c_str() + k - keyLen, key, keyLen) != 0) continue;
        if (k > keyLen && isalnum((unsigned char)challenge[k - keyLen - 1])) continue;
        size_t v = pos + 1;
        while (v < challenge.size() && challenge[v] == ' ') v++;
        if (v < challenge.size() && challenge[v] == '"')
        {
            const size_t end = challenge.find('"', v + 1);
            return challenge.substr(v + 1, end == std::string::npos ? std::string::npos : end - v - 1);
        }
        const size_t end = challenge.find_first_of(", ", v);
        return challenge.substr(v, end == std::string::npos ? std::string::npos : end - v);
    }
    return "";
}

void WipSipListener::setup(const Settings &s)
{
    if (_task || !s.host || !s.host[0] || !s.user || !s.user[0]) return;
    _host = s.host;
    _user = s.user;
    _password = s.password ? s.password : "";
    _toTag = randomHex(8);

    if (xTaskCreatePinnedToCore(taskRun, "wipsip", 6144, this, 3, &_task, 0) != pdPASS)
    {
        _task = nullptr;
        logError("WIP", "SIP task not started");
    }
}

void WipSipListener::taskRun(void *arg)
{
    auto *self = static_cast<WipSipListener *>(arg);
    for (;;)
    {
        self->step();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void WipSipListener::step()
{
    if (_ringing && delayCheck(_ringSince, RING_WINDOW_MS)) endRing("no CANCEL");

    if (!_client.connected())
    {
        if (_registered || _registerSentAt) logError("WIP", "SIP connection lost");
        _registered = false;
        _registerSentAt = 0;
        if (_lastAttempt && !delayCheck(_lastAttempt, _retryMs)) return;
        connect();
        return;
    }

    char buf[512];
    while (_client.available() > 0)
    {
        const int n = _client.read((uint8_t *)buf, sizeof(buf));
        if (n <= 0) break;
        _rx.append(buf, n);
        if (_rx.size() > RX_MAX)
        {
            logError("WIP", "SIP message too large, reconnecting");
            disconnect(RETRY_MS);
            return;
        }
    }

    std::string msg;
    while (_client.connected() && takeMessage(msg)) handle(msg);

    if (_registerSentAt && delayCheck(_registerSentAt, ANSWER_TIMEOUT_MS))
    {
        logError("WIP", "SIP registration not answered, reconnecting");
        disconnect(RETRY_MS);
        return;
    }
    if (_registered && !_registerSentAt && delayCheck(_registeredAt, _refreshMs))
        sendRegister(nullptr, false);
}

void WipSipListener::connect()
{
    _lastAttempt = millis();
    if (_lastAttempt == 0) _lastAttempt = 1;
    _retryMs = RETRY_MS;

    _client.stop();
    if (!_client.connect(_host.c_str(), SIP_PORT, 3000))
    {
        // Retried after RETRY_MS; reported once, not on every attempt.
        if (!_connectFailed) logError("WIP", "SIP server %s:%u not reachable", _host.c_str(), (unsigned)SIP_PORT);
        _connectFailed = true;
        return;
    }
    _connectFailed = false;
    _client.setNoDelay(true);

    _localIp = _client.localIP().toString().c_str();
    _localPort = _client.localPort();
    _rx.clear();
    _callId = randomHex(16) + "@" + _localIp;
    _fromTag = randomHex(8);
    sendRegister(nullptr, false);
}

void WipSipListener::disconnect(uint32_t retryMs)
{
    _client.stop();
    _registered = false;
    _registerSentAt = 0;
    _lastAttempt = millis();
    if (_lastAttempt == 0) _lastAttempt = 1;
    _retryMs = retryMs;
}

// Cuts one complete message off the receive buffer. Over TCP messages follow each
// other without gaps; Content-Length says where the body ends.
bool WipSipListener::takeMessage(std::string &msg)
{
    // Keep-alive pings are bare CRLFs between messages.
    const size_t start = _rx.find_first_not_of("\r\n");
    _rx.erase(0, start == std::string::npos ? _rx.size() : start);

    const size_t end = _rx.find("\r\n\r\n");
    if (end == std::string::npos) return false;
    msg = _rx.substr(0, end + 2); // start line and headers, each ending in CRLF
    const size_t total = end + 4 + strtoul(header(msg, "Content-Length", 'l').c_str(), nullptr, 10);
    if (_rx.size() < total) return false;
    _rx.erase(0, total);
    return true;
}

void WipSipListener::handle(const std::string &msg)
{
    if (msg.rfind("SIP/2.0 ", 0) == 0)
    {
        handleResponse(msg);
        return;
    }

    const std::string method = msg.substr(0, msg.find(' '));
    if (method == "INVITE")
        onInvite(msg);
    else if (method == "CANCEL")
        onCancel(msg);
    else if (method != "ACK")
    {
        // OPTIONS, NOTIFY, BYE, ...: acknowledge, nothing else to do.
        if (method == "BYE" && header(msg, "Call-ID", 'i') == _ringCallId) endRing("BYE");
        respond(msg, 200, "OK");
    }
}

void WipSipListener::handleResponse(const std::string &msg)
{
    if (header(msg, "CSeq").find("REGISTER") == std::string::npos) return;
    const int code = atoi(msg.c_str() + 8);
    if (code < 200) return;

    if ((code == 401 || code == 407) && !_authSent)
    {
        sendRegister(&msg, code == 407);
        return;
    }
    _registerSentAt = 0;

    if (code < 300)
    {
        // The granted time is in the Contact's expires parameter or the Expires header.
        uint32_t expires = 0;
        const std::string contact = header(msg, "Contact", 'm');
        const std::string granted = authParam(contact, "expires");
        expires = strtoul(granted.empty() ? header(msg, "Expires").c_str() : granted.c_str(), nullptr, 10);
        if (expires == 0) expires = EXPIRES_S;
        _refreshMs = (expires > 120 ? expires - 60 : expires / 2) * 1000;
        _registeredAt = millis();
        if (!_registered) logInfo("WIP", "SIP registered as %s (%u s)", _user.c_str(), (unsigned)expires);
        _registered = true;
        return;
    }

    logError("WIP", "SIP registration rejected: %d", code);
    disconnect(REJECT_RETRY_MS);
}

void WipSipListener::onInvite(const std::string &msg)
{
    respond(msg, 100, "Trying");

    const std::string callId = header(msg, "Call-ID", 'i');
    if (callId == _ringCallId) return; // repeated INVITE of the same call

    _ringCallId = callId;
    _invite = msg;
    _ringSince = millis();
    _ringing = true;
    _callCount = _callCount + 1;
    logInfo("WIP", "SIP ring: %s", header(msg, "From", 'f').c_str());
}

void WipSipListener::onCancel(const std::string &msg)
{
    respond(msg, 200, "OK");
    if (header(msg, "Call-ID", 'i') != _ringCallId || _invite.empty()) return;

    // The INVITE transaction still needs its final answer.
    respond(_invite, 487, "Request Terminated");
    _invite.clear();
    endRing("CANCEL");
}

void WipSipListener::endRing(const char *why)
{
    if (!_ringing) return;
    _ringing = false;
    logInfo("WIP", "SIP ring ended (%s)", why);
}

void WipSipListener::sendRegister(const std::string *challenge, bool proxy)
{
    _authSent = challenge != nullptr;
    const std::string uri = "sip:" + _host;
    const std::string port = std::to_string(_localPort);

    std::string out = "REGISTER " + uri + " SIP/2.0\r\n";
    out += "Via: SIP/2.0/TCP " + _localIp + ":" + port + ";branch=z9hG4bK" + randomHex(12) + ";rport\r\n";
    out += "Max-Forwards: 70\r\n";
    out += "From: <sip:" + _user + "@" + _host + ">;tag=" + _fromTag + "\r\n";
    out += "To: <sip:" + _user + "@" + _host + ">\r\n";
    out += "Call-ID: " + _callId + "\r\n";
    out += "CSeq: " + std::to_string(++_cseq) + " REGISTER\r\n";
    out += "Contact: <sip:" + _user + "@" + _localIp + ":" + port + ";transport=tcp>\r\n";
    out += "Expires: " + std::to_string(EXPIRES_S) + "\r\n";
    if (challenge)
    {
        const std::string auth = authorization(*challenge, proxy, uri);
        if (auth.empty())
        {
            logError("WIP", "SIP server asks for an unsupported authentication");
            disconnect(REJECT_RETRY_MS);
            return;
        }
        out += auth;
    }
    out += std::string("User-Agent: ") + USER_AGENT + "\r\n";
    out += "Content-Length: 0\r\n\r\n";

    send(out);
    _registerSentAt = millis();
    if (_registerSentAt == 0) _registerSentAt = 1;
}

std::string WipSipListener::authorization(const std::string &challengeMsg, bool proxy, const std::string &uri)
{
    const std::string challenge = header(challengeMsg, proxy ? "Proxy-Authenticate" : "WWW-Authenticate");
    if (strncasecmp(challenge.c_str(), "Digest", 6) != 0) return "";
    const std::string algorithm = authParam(challenge, "algorithm");
    if (!algorithm.empty() && strcasecmp(algorithm.c_str(), "MD5") != 0) return "";

    const std::string realm = authParam(challenge, "realm");
    const std::string nonce = authParam(challenge, "nonce");
    const std::string qop = authParam(challenge, "qop");
    const std::string opaque = authParam(challenge, "opaque");
    if (nonce.empty()) return "";

    const std::string ha1 = md5(_user + ":" + realm + ":" + _password);
    const std::string ha2 = md5("REGISTER:" + uri);

    std::string out = proxy ? "Proxy-Authorization: " : "Authorization: ";
    out += "Digest username=\"" + _user + "\", realm=\"" + realm + "\", nonce=\"" + nonce +
           "\", uri=\"" + uri + "\", algorithm=MD5";
    std::string response;
    if (!qop.empty())
    {
        if (qop.find("auth") == std::string::npos) return "";
        const std::string cnonce = randomHex(8);
        response = md5(ha1 + ":" + nonce + ":00000001:" + cnonce + ":auth:" + ha2);
        out += ", qop=auth, nc=00000001, cnonce=\"" + cnonce + "\"";
    }
    else
    {
        response = md5(ha1 + ":" + nonce + ":" + ha2);
    }
    out += ", response=\"" + response + "\"";
    if (!opaque.empty()) out += ", opaque=\"" + opaque + "\"";
    out += "\r\n";
    return out;
}

// Echoes Via, From, To, Call-ID and CSeq of the request, as every SIP response must.
void WipSipListener::respond(const std::string &request, int code, const char *reason)
{
    std::string out = "SIP/2.0 " + std::to_string(code) + " " + reason + "\r\n";
    forEachHeader(request, "Via", 'v', [&](const std::string &v) { out += "Via: " + v + "\r\n"; });
    out += "From: " + header(request, "From", 'f') + "\r\n";
    std::string to = header(request, "To", 't');
    if (code != 100 && to.find(";tag=") == std::string::npos) to += ";tag=" + _toTag;
    out += "To: " + to + "\r\n";
    out += "Call-ID: " + header(request, "Call-ID", 'i') + "\r\n";
    out += "CSeq: " + header(request, "CSeq") + "\r\n";
    out += std::string("User-Agent: ") + USER_AGENT + "\r\n";
    out += "Content-Length: 0\r\n\r\n";
    send(out);
}

void WipSipListener::send(const std::string &data)
{
    _client.write((const uint8_t *)data.data(), data.size());
}

#endif // OPENKNX_WELCOMEIP
