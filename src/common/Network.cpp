#include "Network.h"
#include "Config.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <algorithm>
#include <cstring>

namespace {
constexpr size_t MAX_BODY = 256 * 1024;
class BodyStream : public Stream {
  public:
    std::string data;
    bool overflow = false;
    size_t write(uint8_t b) override {
        return write(&b, 1);
    }
    size_t write(const uint8_t* b, size_t n) override {
        if (n > MAX_BODY - data.size()) {
            overflow = true;
            return 0;
        }
        data.append(reinterpret_cast<const char*>(b), n);
        return n;
    }
    int available() override {
        return 0;
    }
    int read() override {
        return -1;
    }
    int peek() override {
        return -1;
    }
    void flush() override {}
};
class Http : public remote::Transport {
    remote::Response post(const std::string& ip, const std::string& path, const std::string& action,
                          const std::string& body) override {
        WiFiClient client;
        HTTPClient http;
        auto url = "http://" + ip + ":1400" + path;
        if (!http.begin(client, url.c_str()))
            return {-1, {}};
        http.setConnectTimeout(1000);
        // A speaker that regroups hands its stream over before it answers, which takes longer
        // than any other request.
        const bool regroup =
            action.find("#BecomeCoordinatorOfStandaloneGroup") != std::string::npos ||
            action.find("#SetAVTransportURI") != std::string::npos;
        http.setTimeout(regroup ? 10000 : 1500);
        http.setReuse(false);
        http.addHeader("Content-Type", "text/xml; charset=utf-8");
        http.addHeader("SOAPACTION", action.c_str());
        int status = http.POST(String(body.c_str()));
        BodyStream sink;
        if (status > 0 && http.getSize() <= int(MAX_BODY)) {
            if (http.writeToStream(&sink) < 0 || sink.overflow)
                status = -2;
        } else if (status > 0)
            status = -2;
        http.end();
        return {status, std::move(sink.data)};
    }
};
std::vector<std::string> discover() {
    std::vector<std::string> ips;
    WiFiUDP udp;
    if (!udp.begin(0))
        return ips;
    const IPAddress multicast(239, 255, 255, 250);
    static const char search[] =
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: "
        "1\r\nST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n\r\n";
    for (int i = 0; i < 2; i++) {
        udp.beginPacket(multicast, 1900);
        udp.write(reinterpret_cast<const uint8_t*>(search), sizeof(search) - 1);
        udp.endPacket();
        if (i == 0)
            delay(70);
    }
    auto start = millis();
    while (millis() - start < 1600 && ips.size() < 16) {
        int n = udp.parsePacket();
        if (n > 0) {
            char packet[2048];
            int read = udp.read(reinterpret_cast<uint8_t*>(packet), sizeof(packet));
            if (read > 0) {
                auto ip = remote::discoveryIp(std::string(packet, read));
                if (!ip.empty() && ip == udp.remoteIP().toString().c_str() &&
                    std::find(ips.begin(), ips.end(), ip) == ips.end())
                    ips.push_back(ip);
            }
        } else
            delay(15);
    }
    udp.stop();
    return ips;
}
remote::Action translate(CommandType t) {
    switch (t) {
    case CommandType::Next:
        return remote::Action::Next;
    case CommandType::Previous:
        return remote::Action::Previous;
    case CommandType::Up:
        return remote::Action::VolumeUp;
    case CommandType::Down:
        return remote::Action::VolumeDown;
    default:
        return remote::Action::Toggle;
    }
}
} // namespace
void Network::entry(void* arg) {
    static_cast<Network*>(arg)->run();
}
bool Network::start() {
    queue = xQueueCreate(8, sizeof(Command));
    if (!queue)
        return false;
    if (xTaskCreate(entry, "sonos-network", 16384, this, 1, &task) != pdPASS) {
        vQueueDelete(queue);
        queue = nullptr;
        return false;
    }
    return true;
}
bool Network::submit(CommandType t, const std::string& id, int delta, const std::string& session) {
    if (!queue || id.size() >= sizeof(Command::room) || session.size() >= sizeof(Command::session))
        return false;
    Command c{};
    c.type = t;
    c.created = millis();
    c.delta = int8_t(std::max(-100, std::min(100, delta)));
    std::memcpy(c.room, id.c_str(), id.size());
    std::memcpy(c.session, session.c_str(), session.size());
    if (xQueueSend(queue, &c, 0) != pdTRUE)
        return false;
    xTaskNotifyGive(task); // the worker may be waiting
    return true;
}
void Network::setIdle(bool value) {
    idle.store(value);
    if (task)
        xTaskNotifyGive(task);
}
void Network::readIfNew(Snapshot& target) {
    std::lock_guard<std::mutex> lock(mutex);
    if (target.revision != shared.revision)
        target = shared;
}
void Network::publish(Snapshot& s) {
    ++s.revision;
    std::lock_guard<std::mutex> lock(mutex);
    shared = s;
}
void Network::run() {
    Preferences prefs;
    bool havePrefs = prefs.begin("sonos-remote", false);
    if (!havePrefs)
        Serial.println("NVS unavailable; settings will not persist");
    if (havePrefs && REMOTE_RESET_CONFIG)
        prefs.clear();
    std::string ssid = havePrefs ? prefs.getString("ssid", "").c_str() : "";
    std::string pass = havePrefs ? prefs.getString("pass", "").c_str() : "";
    std::string seed = havePrefs ? prefs.getString("seed", "").c_str() : "";
    Snapshot s;
    if (havePrefs)
        s.selected = prefs.getString("room", "").c_str();
    if (std::strlen(REMOTE_WIFI_SSID)) {
        ssid = REMOTE_WIFI_SSID;
        pass = REMOTE_WIFI_PASSWORD;
        if (havePrefs && (prefs.getString("ssid", "") != ssid.c_str() ||
                          prefs.getString("pass", "") != pass.c_str())) {
            prefs.putString("ssid", ssid.c_str());
            prefs.putString("pass", pass.c_str());
        }
    }
    if (remote::validIp(REMOTE_SEED_IP)) {
        seed = REMOTE_SEED_IP;
        if (havePrefs && prefs.getString("seed", "") != seed.c_str())
            prefs.putString("seed", seed.c_str());
    }
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(true);
    if (!ssid.empty()) {
        WiFi.begin(ssid.c_str(), pass.c_str());
        s.message = "Connecting WiFi";
    } else
        s.message = "Set WiFi in config";
    publish(s);
    Http http;
    remote::Sonos sonos(http);
    uint32_t lastTopology = 0, lastPoll = 0, lastWifi = millis();
    // Sessions mode: a second topology refresh after a join or leave, and the slow poll of the
    // sessions other than the current one.
    uint32_t regroupAt = 0, lastOther = 0;
    size_t otherIndex = 0;
    bool topologyDue = true, pollDue = true, wasIdle = false;
    std::string workingSeed = seed;
    auto refresh = [&](bool forceDiscovery) {
        std::vector<remote::Room> rooms;
        bool ok = false;
        if (!forceDiscovery && !workingSeed.empty())
            ok = sonos.topology(workingSeed, rooms);
        if (!ok && !seed.empty() && (forceDiscovery || seed != workingSeed)) {
            ok = sonos.topology(seed, rooms);
            if (ok)
                workingSeed = seed;
        }
        if (!ok) {
            for (auto& ip : discover()) {
                if (sonos.topology(ip, rooms)) {
                    workingSeed = ip;
                    ok = true;
                    break;
                }
            }
        }
        lastTopology = millis();
        topologyDue = false;
        if (!ok) {
            s.available = false;
            s.playback = {};
            s.message = "No Sonos rooms";
            Serial.println("Sonos topology unavailable");
            publish(s);
            return false;
        }
        s.rooms = std::move(rooms);
        if (sessionsMode.load()) {
            auto sessions = remote::deriveSessions(s.rooms);
            for (auto& fresh : sessions)
                for (auto& old : s.sessions)
                    if (old.coordinatorId == fresh.coordinatorId) {
                        fresh.playing = old.playing;
                        fresh.title = old.title;
                    }
            s.sessions = std::move(sessions);
        }
        int i = remote::selectRoom(s.rooms, s.selected);
        auto selected = s.rooms[i].id;
        if (s.selected != selected) {
            s.selected = selected;
            s.playback = {};
            if (havePrefs)
                prefs.putString("room", selected.c_str());
        }
        if (havePrefs && !workingSeed.empty() && prefs.getString("seed", "") != workingSeed.c_str())
            prefs.putString("seed", workingSeed.c_str());
        s.available = true;
        s.message = "";
        pollDue = true;
        Serial.printf("Sonos topology: %u rooms\n", unsigned(s.rooms.size()));
        publish(s);
        return true;
    };
    auto selectedRoom = [&]() -> const remote::Room* {
        for (auto& r : s.rooms)
            if (r.id == s.selected)
                return &r;
        return nullptr;
    };
    // A leave of the selected room whose request failed may still have happened, so the
    // topology decides whether control moves on to the room that keeps playing.
    std::string handoverFrom, handoverTo;
    auto settleHandover = [&]() {
        if (handoverTo.empty() || s.selected != handoverFrom || !s.available)
            return false;
        bool both = false;
        for (auto& r : s.rooms)
            both = both || r.id == handoverTo;
        if (!both || !selectedRoom() || remote::sameSession(s.rooms, handoverFrom, handoverTo))
            return false;
        s.selected = handoverTo;
        s.playback = {};
        s.message = "";
        if (havePrefs)
            prefs.putString("room", handoverTo.c_str());
        handoverTo.clear();
        pollDue = true;
        publish(s);
        return true;
    };
    for (;;) {
        bool connected = WiFi.status() == WL_CONNECTED;
        if (connected != s.wifi) {
            s.wifi = connected;
            s.available = false;
            s.playback = {};
            s.message = connected ? "Finding rooms" : "WiFi disconnected";
            topologyDue = true;
            Serial.println(connected ? "WiFi connected" : "WiFi disconnected");
            publish(s);
        }
        if (!connected) {
            if (ssid.empty()) {
                if (s.message != "Set WiFi in config") {
                    s.message = "Set WiFi in config";
                    publish(s);
                }
            } else if (millis() - lastWifi >= 15000) {
                WiFi.reconnect();
                lastWifi = millis();
            }
            Command c;
            while (xQueueReceive(queue, &c, 0) == pdTRUE) {
            }
            delay(100);
            continue;
        }
        Command c;
        if (xQueueReceive(queue, &c, 0) == pdTRUE) {
            if (millis() - c.created > 10000) {
                s.message = "Command expired";
                publish(s);
                continue;
            }
            if (c.type == CommandType::Refresh) {
                s.message = "Finding rooms";
                s.busy = true;
                publish(s);
                refresh(true);
                s.busy = false;
                publish(s);
            } else if (c.type == CommandType::Select) {
                for (auto& r : s.rooms)
                    if (r.id == c.room && s.available) {
                        s.selected = r.id;
                        s.playback = {};
                        s.message = "";
                        if (havePrefs)
                            prefs.putString("room", r.id.c_str());
                        pollDue = true;
                        publish(s);
                        break;
                    }
            } else if (c.type == CommandType::Join || c.type == CommandType::Leave) {
                if (!sessionsMode.load())
                    continue;
                if (!s.available || s.selected != c.session) {
                    s.message = "Room changed";
                    publish(s);
                    continue;
                }
                s.busy = true;
                s.message = "";
                publish(s);
                handoverTo.clear();
                bool ready = true;
                if (millis() - lastTopology >= 5000)
                    ready = refresh(false);
                const remote::Room* target = nullptr;
                for (auto& r : s.rooms)
                    if (r.id == c.room)
                        target = &r;
                auto anchor = selectedRoom();
                std::string failure;
                if (ready && target && anchor && s.selected == c.session) {
                    bool sent = false, ok = true;
                    if (c.type == CommandType::Join) {
                        if (target->coordinatorId != anchor->coordinatorId) {
                            sent = true;
                            ok = sonos.join(*target, *anchor);
                        }
                    } else {
                        std::string next;
                        if (!remote::planLeave(s.rooms, s.selected, c.room, next))
                            failure = "Last speaker";
                        else {
                            sent = true;
                            ok = sonos.leave(*target);
                            // Stay with the rooms that keep playing, not the one that left.
                            if (ok && next != s.selected) {
                                s.selected = next;
                                if (havePrefs)
                                    prefs.putString("room", next.c_str());
                            } else if (!ok && next != s.selected) {
                                handoverFrom = s.selected;
                                handoverTo = next;
                            }
                        }
                    }
                    if (!ok) {
                        failure = sonos.error;
                        Serial.printf("Sonos command failed: %s\n", sonos.error.c_str());
                    }
                    if (sent) {
                        // Sonos reports the new grouping with a short delay, so look twice.
                        if (refresh(false) && settleHandover())
                            failure.clear();
                        regroupAt = millis() + 1500;
                        if (!regroupAt)
                            regroupAt = 1;
                        pollDue = true;
                    }
                } else if (ready)
                    failure = "Room changed";
                if (!failure.empty())
                    s.message = failure;
                s.busy = false;
                publish(s);
            } else if (s.available && s.selected == c.room) {
                s.busy = true;
                s.message = "";
                publish(s);
                // Re-resolve group membership immediately before each transport command.
                bool transport = c.type == CommandType::Toggle || c.type == CommandType::Next ||
                                 c.type == CommandType::Previous;
                bool ready = true;
                if (transport && millis() - lastTopology >= 5000)
                    ready = refresh(false);
                auto r = selectedRoom();
                if (ready && r && s.selected == c.room) {
                    bool ok;
                    if (c.type == CommandType::VolumeBy) {
                        // Merge the volume steps already waiting, so that a long hold costs
                        // one request pair at a time and the shown number never trails.
                        int delta = c.delta;
                        Command more;
                        while (xQueuePeek(queue, &more, 0) == pdTRUE &&
                               more.type == CommandType::VolumeBy &&
                               std::strcmp(more.room, c.room) == 0 &&
                               xQueueReceive(queue, &more, 0) == pdTRUE)
                            delta += more.delta;
                        delta = std::max(-100, std::min(100, delta));
                        int volume = 0;
                        ok = sessionsMode.load() && sonos.adjustGroupVolume(*r, delta, volume);
                        if (ok) {
                            s.playback.groupVolumeKnown = true;
                            s.playback.groupVolume = volume;
                        }
                    } else
                        ok = sonos.execute(*r, translate(c.type));
                    if (!ok) {
                        s.message = sonos.error;
                        Serial.printf("Sonos command failed: %s\n", sonos.error.c_str());
                    }
                    pollDue = true;
                } else if (ready) {
                    s.message = "Room changed";
                }
                s.busy = false;
                publish(s);
            }
            continue;
        }
        if (regroupAt && int32_t(millis() - regroupAt) >= 0) {
            regroupAt = 0;
            if (refresh(false))
                settleHandover();
            handoverTo.clear();
            continue;
        }
        // With the screen off nothing is polled on a timer. Waking makes a poll due, and a
        // topology older than its interval is refreshed first.
        const bool sleeping = idle.load();
        if (sleeping != wasIdle) {
            wasIdle = sleeping;
            WiFi.setSleep(sleeping ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
            if (!sleeping)
                pollDue = true;
        }
        const uint32_t topologyInterval = s.available ? 30000 : 15000;
        if (topologyDue || (!sleeping && millis() - lastTopology >= topologyInterval)) {
            refresh(false);
            continue;
        }
        if (s.available && (pollDue || (!sleeping && millis() - lastPoll >= 2500))) {
            if (auto r = selectedRoom()) {
                s.playback = sonos.poll(*r);
                if (!s.playback.transportKnown && !s.playback.volumeKnown) {
                    s.available = false;
                    s.message = "Speaker unavailable";
                    lastTopology = millis();
                } else if (sessionsMode.load()) {
                    int volume = 0;
                    s.playback.groupVolumeKnown = sonos.groupVolume(*r, volume);
                    s.playback.groupVolume = volume;
                    int i = remote::sessionOf(s.sessions, s.selected);
                    if (i >= 0) {
                        s.sessions[i].playing = s.playback.playing;
                        s.sessions[i].title = s.playback.title;
                    }
                }
                publish(s);
            }
            pollDue = false;
            lastPoll = millis();
        }
        // One other session per round, and only when nothing is waiting, so that showing what
        // plays elsewhere never holds up a command for long.
        if (sessionsMode.load() && s.available && !sleeping && s.sessions.size() > 1 &&
            millis() - lastOther >= 5000 && uxQueueMessagesWaiting(queue) == 0) {
            lastOther = millis();
            const int current = remote::sessionOf(s.sessions, s.selected);
            otherIndex = (otherIndex + 1) % s.sessions.size();
            if (int(otherIndex) == current)
                otherIndex = (otherIndex + 1) % s.sessions.size();
            if (int(otherIndex) != current) {
                auto& other = s.sessions[otherIndex];
                auto p = sonos.transport(other.coordinatorIp);
                const bool playing = p.transportKnown && p.playing;
                if (playing != other.playing || p.title != other.title) {
                    other.playing = playing;
                    other.title = p.title;
                    publish(s);
                }
            }
        }
        // Returns at once when a command arrives or the screen changes state.
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(sleeping ? 1000 : 50));
    }
}
