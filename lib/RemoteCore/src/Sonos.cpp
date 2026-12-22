#include "Sonos.h"
#include <algorithm>
#include <cctype>
namespace remote {
namespace {
std::string trim(std::string s) {
    auto a = s.find_first_not_of(" \r\n\t");
    if (a == std::string::npos)
        return {};
    return s.substr(a, s.find_last_not_of(" \r\n\t") - a + 1);
}
std::string text(const Xml& x, const std::string& key) {
    auto c = x.descendant(key);
    return c ? trim(c->text) : "";
}
std::string ipFromLocation(const std::string& url) {
    const std::string prefix = "http://";
    if (url.compare(0, prefix.size(), prefix))
        return {};
    auto colon = url.find(':', prefix.size());
    if (colon == std::string::npos)
        return {};
    auto ip = url.substr(prefix.size(), colon - prefix.size());
    return validIp(ip) && url.compare(colon, 6, ":1400/") == 0 ? ip : "";
}
bool number(const std::string& s, int& n) {
    if (s.empty() || s.size() > 3)
        return false;
    n = 0;
    for (char c : s) {
        if (c < '0' || c > '9')
            return false;
        n = n * 10 + c - '0';
    }
    return n <= 100;
}
const char* av = "AVTransport";
const char* rc = "RenderingControl";
const char* grc = "GroupRenderingControl";
const Args instance = {{"InstanceID", "0"}};
const Args master = {{"InstanceID", "0"}, {"Channel", "Master"}};
} // namespace
bool validIp(const std::string& ip) {
    int dots = 0, n = 0, digits = 0;
    for (char c : ip) {
        if (c == '.') {
            if (!digits || n > 255)
                return false;
            ++dots;
            n = digits = 0;
        } else {
            if (c < '0' || c > '9' || ++digits > 3)
                return false;
            n = n * 10 + c - '0';
        }
    }
    return dots == 3 && digits > 0 && n <= 255;
}
std::string discoveryIp(const std::string& packet) {
    if (packet.compare(0, 12, "HTTP/1.1 200") != 0)
        return {};
    size_t start = packet.find('\n');
    if (start == std::string::npos)
        return {};
    ++start;
    while (start < packet.size()) {
        auto end = packet.find('\n', start);
        auto line = trim(packet.substr(start, end - start));
        if (line.empty())
            break;
        auto colon = line.find(':');
        if (colon != std::string::npos) {
            auto key = line.substr(0, colon);
            for (auto& c : key)
                c = char(std::tolower((unsigned char)c));
            if (key == "location")
                return ipFromLocation(trim(line.substr(colon + 1)));
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return {};
}
bool parseTopology(const std::string& xml, std::vector<Room>& rooms) {
    Xml root;
    if (!parseXml(xml, root))
        return false;
    const Xml* groups = root.descendant("ZoneGroups");
    if (!groups)
        return false;
    std::vector<Room> found;
    for (auto& g : groups->children) {
        if (g.name != "ZoneGroup")
            continue;
        auto coordinator = g.attr("Coordinator");
        std::string coordIp;
        for (auto& m : g.children)
            if (m.name == "ZoneGroupMember" && m.attr("UUID") == coordinator)
                coordIp = ipFromLocation(m.attr("Location"));
        if (coordinator.empty() || coordIp.empty())
            continue;
        for (auto& m : g.children) {
            if (m.name != "ZoneGroupMember" || m.attr("Invisible") == "1" ||
                m.attr("Invisible") == "true")
                continue;
            Room r{m.attr("UUID"), m.attr("ZoneName"), ipFromLocation(m.attr("Location")),
                   coordinator, coordIp};
            if (r.id.empty() || r.name.empty() || r.ip.empty() || r.id.size() >= 128)
                continue;
            if (std::none_of(found.begin(), found.end(),
                             [&](const Room& other) { return other.id == r.id; }))
                found.push_back(std::move(r));
        }
    }
    if (found.empty())
        return false;
    std::sort(found.begin(), found.end(), [](const Room& a, const Room& b) {
        return a.name == b.name ? a.id < b.id : a.name < b.name;
    });
    rooms = std::move(found);
    return true;
}
int selectRoom(const std::vector<Room>& rooms, const std::string& id) {
    for (size_t i = 0; i < rooms.size(); i++)
        if (rooms[i].id == id)
            return int(i);
    return rooms.empty() ? -1 : 0;
}
std::vector<Session> deriveSessions(const std::vector<Room>& rooms) {
    std::vector<Room> sorted = rooms;
    std::sort(sorted.begin(), sorted.end(), [](const Room& a, const Room& b) {
        return a.name == b.name ? a.id < b.id : a.name < b.name;
    });
    std::vector<Session> sessions;
    for (auto& r : sorted) {
        auto it = std::find_if(sessions.begin(), sessions.end(), [&](const Session& s) {
            return s.coordinatorId == r.coordinatorId;
        });
        if (it == sessions.end()) {
            sessions.push_back({r.coordinatorId, r.coordinatorIp, r.name, {}, false, {}});
            it = sessions.end() - 1;
        }
        if (r.id == r.coordinatorId)
            it->name = r.name;
        it->roomIds.push_back(r.id);
    }
    for (auto& s : sessions)
        if (s.roomIds.size() > 1)
            s.name += " + " + std::to_string(s.roomIds.size() - 1);
    std::sort(sessions.begin(), sessions.end(), [](const Session& a, const Session& b) {
        return a.name == b.name ? a.coordinatorId < b.coordinatorId : a.name < b.name;
    });
    return sessions;
}
int sessionOf(const std::vector<Session>& sessions, const std::string& roomId) {
    for (size_t i = 0; i < sessions.size(); i++)
        if (std::find(sessions[i].roomIds.begin(), sessions[i].roomIds.end(), roomId) !=
            sessions[i].roomIds.end())
            return int(i);
    return -1;
}
bool planLeave(const std::vector<Room>& rooms, const std::string& selected,
               const std::string& leaving, std::string& newSelected) {
    const auto sessions = deriveSessions(rooms);
    const int i = sessionOf(sessions, selected);
    if (i < 0 || i != sessionOf(sessions, leaving) || sessions[i].roomIds.size() < 2)
        return false;
    newSelected = selected;
    if (selected == leaving)
        for (auto& id : sessions[i].roomIds)
            if (id != leaving) {
                newSelected = id;
                break;
            }
    return true;
}
bool sameSession(const std::vector<Room>& rooms, const std::string& a, const std::string& b) {
    const Room *ra = nullptr, *rb = nullptr;
    for (auto& r : rooms) {
        if (r.id == a)
            ra = &r;
        if (r.id == b)
            rb = &r;
    }
    return ra && rb && ra->coordinatorId == rb->coordinatorId;
}
std::string soapEnvelope(const std::string& service, const std::string& action, const Args& args) {
    std::string s = "<?xml version=\"1.0\" encoding=\"utf-8\"?><s:Envelope "
                    "xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                    "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
                    action + " xmlns:u=\"urn:schemas-upnp-org:service:" + service + ":1\">";
    for (auto& a : args)
        s += "<" + a.first + ">" + escapeXml(a.second) + "</" + a.first + ">";
    return s + "</u:" + action + "></s:Body></s:Envelope>";
}
std::string soapAction(const std::string& service, const std::string& action) {
    return "\"urn:schemas-upnp-org:service:" + service + ":1#" + action + "\"";
}
bool Sonos::request(const std::string& ip, const std::string& service, const std::string& action,
                    const Args& args, Xml& result) {
    if (!validIp(ip)) {
        error = "Invalid speaker address";
        return false;
    }
    auto path = (service == "ZoneGroupTopology" ? "/ZoneGroupTopology/Control"
                                                : "/MediaRenderer/" + service + "/Control");
    auto response =
        http.post(ip, path, soapAction(service, action), soapEnvelope(service, action, args));
    Xml root;
    bool parsed = parseXml(response.body, root);
    auto fault = parsed ? root.descendant("Fault") : nullptr;
    if (response.status != 200 || fault) {
        error =
            action + ": " + (fault ? text(*fault, "errorCode") : std::to_string(response.status));
        return false;
    }
    auto body = parsed ? root.child("Body") : nullptr;
    auto actionResult = body ? body->child(action + "Response") : nullptr;
    if (!actionResult) {
        error = action + ": invalid response";
        return false;
    }
    result = *actionResult;
    return true;
}
bool Sonos::topology(const std::string& ip, std::vector<Room>& rooms) {
    Xml response;
    if (!request(ip, "ZoneGroupTopology", "GetZoneGroupState", {}, response))
        return false;
    if (!parseTopology(text(response, "ZoneGroupState"), rooms)) {
        error = "No valid rooms in topology";
        return false;
    }
    return true;
}
Playback Sonos::poll(const Room& room) {
    Playback p;
    Xml x;
    if (request(room.coordinatorIp, av, "GetTransportInfo", instance, x)) {
        auto state = text(x, "CurrentTransportState");
        p.transportKnown = !state.empty();
        p.playing = state == "PLAYING";
        p.transitioning = state == "TRANSITIONING";
    }
    if (request(room.ip, rc, "GetVolume", master, x))
        p.volumeKnown = number(text(x, "CurrentVolume"), p.volume);
    if (request(room.coordinatorIp, av, "GetPositionInfo", instance, x)) {
        Xml meta;
        if (parseXml(text(x, "TrackMetaData"), meta)) {
            p.title = text(meta, "title");
            p.artist = text(meta, "creator");
            if (p.artist.empty())
                p.artist = text(meta, "artist");
            p.album = text(meta, "album");
        }
    }
    return p;
}
bool Sonos::execute(const Room& room, Action action) {
    error.clear();
    Xml x;
    if (action == Action::VolumeUp || action == Action::VolumeDown) {
        if (!request(room.ip, rc, "GetVolume", master, x))
            return false;
        int volume;
        if (!number(text(x, "CurrentVolume"), volume)) {
            error = "Invalid current volume";
            return false;
        }
        int target = std::max(0, std::min(100, volume + (action == Action::VolumeUp ? 3 : -3)));
        if (target == volume)
            return true;
        Args args = master;
        args.emplace_back("DesiredVolume", std::to_string(target));
        return request(room.ip, rc, "SetVolume", args, x);
    }
    if (action == Action::Next || action == Action::Previous)
        return request(room.coordinatorIp, av, action == Action::Next ? "Next" : "Previous",
                       instance, x);
    if (!request(room.coordinatorIp, av, "GetTransportInfo", instance, x))
        return false;
    auto state = text(x, "CurrentTransportState");
    if (state == "PLAYING")
        return request(room.coordinatorIp, av, "Pause", instance, x);
    if (state == "PAUSED_PLAYBACK" || state == "STOPPED") {
        Args args = instance;
        args.emplace_back("Speed", "1");
        return request(room.coordinatorIp, av, "Play", args, x);
    }
    error = "Playback state unavailable";
    return false;
}
bool Sonos::groupVolume(const Room& room, int& volume) {
    error.clear();
    Xml x;
    if (!request(room.coordinatorIp, grc, "GetGroupVolume", instance, x))
        return false;
    if (!number(text(x, "CurrentVolume"), volume)) {
        error = "Invalid group volume";
        return false;
    }
    return true;
}
bool Sonos::adjustGroupVolume(const Room& room, int delta, int& volume) {
    if (delta == 0)
        return groupVolume(room, volume);
    error.clear();
    Xml x;
    // The snapshot fixes the ratio between the speakers that the relative change preserves.
    if (!request(room.coordinatorIp, grc, "SnapshotGroupVolume", instance, x))
        return false;
    Args args = instance;
    args.emplace_back("Adjustment", std::to_string(delta));
    if (!request(room.coordinatorIp, grc, "SetRelativeGroupVolume", args, x))
        return false;
    if (!number(text(x, "NewVolume"), volume)) {
        error = "Invalid group volume";
        return false;
    }
    return true;
}
bool Sonos::join(const Room& room, const Room& anchor) {
    error.clear();
    Xml x;
    Args args = instance;
    args.emplace_back("CurrentURI", "x-rincon:" + anchor.coordinatorId);
    args.emplace_back("CurrentURIMetaData", "");
    return request(room.ip, av, "SetAVTransportURI", args, x);
}
bool Sonos::leave(const Room& room) {
    error.clear();
    Xml x;
    return request(room.ip, av, "BecomeCoordinatorOfStandaloneGroup", instance, x);
}
Playback Sonos::transport(const std::string& coordinatorIp) {
    Playback p;
    Xml x;
    if (request(coordinatorIp, av, "GetTransportInfo", instance, x)) {
        auto state = text(x, "CurrentTransportState");
        p.transportKnown = !state.empty();
        p.playing = state == "PLAYING";
        p.transitioning = state == "TRANSITIONING";
    }
    if (request(coordinatorIp, av, "GetPositionInfo", instance, x)) {
        Xml meta;
        if (parseXml(text(x, "TrackMetaData"), meta))
            p.title = text(meta, "title");
    }
    return p;
}
} // namespace remote
