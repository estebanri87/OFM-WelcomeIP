#include "WelcomeIPConfig.h"
#ifdef OPENKNX_WELCOMEIP

#include "WipProtocol.h"
#include "OpenKNX.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>

namespace WelcomeIP
{
    // ---------------------------------------------------------------------------
    // Topics, all below "wipapi/<user>/":
    //   configuration/query  -> configuration/response   full model (getAll)
    //   datapoint/set        -> datapoint/response       write one input datapoint
    //   heartbeat            -> notification             changes, while heartbeats come
    // Requests carry an empty payload except datapoint/set.
    // ---------------------------------------------------------------------------

    void Protocol::setUser(const char *user)
    {
        _base = "wipapi/";
        _base += user ? user : "";
        _base += "/";
        _filter = _base + "#";
    }

    const char *channelName(uint8_t index, char *buf, size_t bufLen)
    {
        snprintf(buf, bufLen, "ch%04u", (unsigned)index);
        return buf;
    }

    const char *datapointName(uint8_t index, bool output, char *buf, size_t bufLen)
    {
        snprintf(buf, bufLen, "%sdp%04u", output ? "o" : "i", (unsigned)index);
        return buf;
    }

    // ---------------------------------------------------------------------------
    // Outgoing
    // ---------------------------------------------------------------------------

    bool Protocol::buildGetAll(std::string &topic, std::string &payload)
    {
        if (_base.empty()) return false;
        topic = _base + "configuration/query";
        payload.clear();
        return true;
    }

    bool Protocol::buildSetDatapoint(const Address &a, const char *value, bool secondLock,
                                     std::string &topic, std::string &payload)
    {
        if (_base.empty() || !a.serial[0] || a.output) return false; // only inputs are writable

        char ch[10], dp[12];
        topic = _base + "datapoint/set";

        // {"attributes":{"value":1},"path":"<serial>/ch0001/idp0000"}
        JsonDocument doc;
        JsonObject attr = doc["attributes"].to<JsonObject>();
        // The device sends numbers; a numeric value goes out as a number, anything
        // else as text.
        char *end = nullptr;
        const long n = value ? strtol(value, &end, 10) : 0;
        if (value && value[0] && end && *end == '\0')
            attr["value"] = n;
        else
            attr["value"] = value ? value : "";
        // From the ABB sample: is_secondlock 1 opens the second lock. Left out for the
        // default lock, as in the confirmed door test.
        if (secondLock) attr["is_secondlock"] = 1;
        std::string path = a.serial;
        path += "/";
        path += channelName(a.channel, ch, sizeof(ch));
        path += "/";
        path += datapointName(a.dp, false, dp, sizeof(dp));
        doc["path"] = path;

        payload.clear();
        serializeJson(doc, payload);
        return true;
    }

    bool Protocol::buildHeartbeat(std::string &topic, std::string &payload)
    {
        if (_base.empty()) return false;
        topic = _base + "heartbeat";
        payload.clear();
        return true;
    }

    // ---------------------------------------------------------------------------
    // Incoming
    // ---------------------------------------------------------------------------

    // A datapoint value arrives as a string, a number or -- for list-valued channels --
    // an array. Everything is handed upwards as text; the channels interpret it.
    static void valueToString(JsonVariantConst v, char *buf, size_t bufLen)
    {
        buf[0] = '\0';
        if (v.isNull()) return;
        if (v.is<const char *>())
        {
            const char *s = v.as<const char *>();
            if (s) strncpy(buf, s, bufLen - 1);
            buf[bufLen - 1] = '\0';
            return;
        }
        if (v.is<bool>() || v.is<int>() || v.is<unsigned>())
        {
            snprintf(buf, bufLen, "%ld", (long)v.as<long>());
            return;
        }
        if (v.is<float>())
        {
            snprintf(buf, bufLen, "%.3f", v.as<float>());
            return;
        }
        // Arrays/objects (e.g. an empty list value) stay empty -- nothing to map to KNX.
    }

    // Walks devices[] / devicelist[] of a getAll response. Free function so the header
    // stays free of ArduinoJson; smartApSerial is filled from the devices[] pass.
    static void parseDeviceList(JsonArrayConst devices, const DeviceFn &onDevice,
                                const DatapointFn &onDatapoint,
                                char *smartApSerial, size_t smartApSerialLen)
    {
        char value[32];

        for (JsonObjectConst dev : devices)
        {
            const char *serial = dev["serialNumber"];
            if (!serial || !serial[0]) continue;

            JsonArrayConst channels = dev["channels"];

            if (smartApSerial && !smartApSerial[0])
            {
                strncpy(smartApSerial, serial, smartApSerialLen - 1);
                smartApSerial[smartApSerialLen - 1] = '\0';
            }

            if (onDevice)
            {
                Device d;
                d.serial = serial;
                d.displayName = dev["displayName"] | "";
                d.deviceTypeId = dev["deviceTypeId"] | 0;
                d.channelCount = channels.isNull() ? 0 : (uint8_t)channels.size();
                onDevice(d);
            }

            if (!onDatapoint || channels.isNull()) continue;

            // getAll carries the current value of every output, so one response
            // initialises all channels -- no extra read per datapoint.
            for (JsonObjectConst chn : channels)
            {
                Address a;
                strncpy(a.serial, serial, sizeof(a.serial) - 1);
                a.channel = chn["i"] | 0;
                a.output = true;

                JsonArrayConst outputs = chn["outputs"];
                if (outputs.isNull()) continue;
                for (JsonObjectConst odp : outputs)
                {
                    a.dp = odp["i"] | 0;
                    valueToString(odp["value"], value, sizeof(value));
                    onDatapoint(a, value);
                }
            }
        }
    }

    // "<serial>/chXXXX/idpXXXX" or ".../odpXXXX" -> Address. false = not a datapoint path.
    static bool parsePath(const char *path, Address &a)
    {
        const char *s1 = path ? strchr(path, '/') : nullptr;
        if (!s1 || s1 == path || (size_t)(s1 - path) >= sizeof(a.serial)) return false;
        const char *s2 = strchr(s1 + 1, '/');
        if (!s2 || strncmp(s1 + 1, "ch", 2) != 0) return false;
        const char *dpn = s2 + 1;
        if (strncmp(dpn, "odp", 3) == 0)
            a.output = true;
        else if (strncmp(dpn, "idp", 3) == 0)
            a.output = false;
        else
            return false;
        memcpy(a.serial, path, s1 - path);
        a.serial[s1 - path] = '\0';
        a.channel = (uint8_t)strtoul(s1 + 3, nullptr, 10); // skip "/ch"
        a.dp = (uint8_t)strtoul(dpn + 3, nullptr, 10);     // skip "odp"/"idp"
        return true;
    }

    static bool endsWith(const char *s, const char *suffix)
    {
        const size_t n = strlen(s), m = strlen(suffix);
        return n >= m && strcmp(s + n - m, suffix) == 0;
    }

    bool Protocol::parse(const char *topic, const uint8_t *payload, size_t len,
                         const DatapointFn &onDatapoint,
                         const DeviceFn &onDevice,
                         const ResultFn &onResult)
    {
        (void)onResult;
        if (!topic || !payload || !len) return false;

        // The filter "wipapi/<user>/#" also returns our own requests; only the two
        // topics below come from the Smart Access Point with something to evaluate.
        // datapoint/response repeats the whole device after a write; the changed
        // outputs follow as notifications anyway, so it is not evaluated.
        const bool isConfig = endsWith(topic, "/configuration/response");
        const bool isNotification = endsWith(topic, "/notification");
        if (!isConfig && !isNotification) return true;

        // Keep only what the channels need. Without this filter a getAll response
        // (17-50 KB of JSON) would need several times its own size as a DOM.
        JsonDocument filter;
        if (isConfig)
        {
            // Built twice rather than copied: assigning one subtree of a document to
            // another position in the same document is not safe in ArduinoJson.
            for (const char *key : {"devices", "devicelist"})
            {
                JsonObject devFilter = filter["data"][key].add<JsonObject>();
                devFilter["serialNumber"] = true;
                devFilter["deviceTypeId"] = true;
                devFilter["displayName"] = true;
                JsonObject chnFilter = devFilter["channels"].add<JsonObject>();
                chnFilter["i"] = true;
                chnFilter["functionId"] = true;
                JsonObject odpFilter = chnFilter["outputs"].add<JsonObject>();
                odpFilter["i"] = true;
                odpFilter["value"] = true;
            }
        }
        else
        {
            // {"devices":[{"path":"<serial>/ch0002/odp0000","attributes":{"value":...}}],
            //  "datatype":"part","pushID":63}. Other notifications (messagecounts) drop out.
            JsonObject n = filter["devices"].add<JsonObject>();
            n["path"] = true;
            n["attributes"]["value"] = true;
        }

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, payload, len,
                                                  DeserializationOption::Filter(filter));
        if (err)
        {
            logError("WIP", "JSON parse failed: %s", err.c_str());
            return false;
        }

        if (isConfig)
        {
            // getAll: the SmartAP itself is in devices[], everything assigned to the API
            // user in devicelist[]. Both carry the same device/channel/datapoint shape.
            JsonObjectConst data = doc["data"];
            if (data.isNull()) return false;
            JsonArrayConst devices = data["devices"];
            JsonArrayConst devicelist = data["devicelist"];
            if (!devices.isNull())
                parseDeviceList(devices, onDevice, onDatapoint, _smartApSerial, sizeof(_smartApSerial));
            if (!devicelist.isNull())
                parseDeviceList(devicelist, onDevice, onDatapoint, nullptr, 0);
            return true;
        }

        if (!onDatapoint) return true;
        for (JsonObjectConst d : doc["devices"].as<JsonArrayConst>())
        {
            Address a;
            if (!parsePath(d["path"], a)) continue;
            JsonVariantConst v = d["attributes"]["value"];
            char value[32];
            // A call carries an object ({"status":0,"block":1,"floor":1,"room":1}).
            // V6.68 sends it once, when the call ends, not when the bell is pressed;
            // it is the only call signal, so hand it up as "1".
            if (v.is<JsonObjectConst>())
                strcpy(value, "1");
            else
                valueToString(v, value, sizeof(value));
            onDatapoint(a, value);
        }
        return true;
    }
} // namespace WelcomeIP

#endif // OPENKNX_WELCOMEIP
