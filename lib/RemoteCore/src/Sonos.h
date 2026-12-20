#pragma once
#include "Xml.h"
#include <string>
#include <vector>

namespace remote {
struct Room {
    std::string id, name, ip, coordinatorId, coordinatorIp;
};
struct Playback {
    bool transportKnown = false, volumeKnown = false, playing = false, transitioning = false;
    int volume = 0;
    std::string title, artist, album;
};
enum class Action { Toggle, Next, Previous, VolumeUp, VolumeDown };
using Args = std::vector<std::pair<std::string, std::string>>;
struct Response {
    int status = 0;
    std::string body;
};
class Transport {
  public:
    virtual ~Transport() = default;
    virtual Response post(const std::string& ip, const std::string& path,
                          const std::string& soapAction, const std::string& body) = 0;
};
bool validIp(const std::string& ip);
std::string discoveryIp(const std::string& packet);
bool parseTopology(const std::string& xml, std::vector<Room>& rooms);
std::string soapEnvelope(const std::string& service, const std::string& action, const Args& args);
std::string soapAction(const std::string& service, const std::string& action);
int selectRoom(const std::vector<Room>& rooms, const std::string& id);
class Sonos {
    Transport& http;
    bool request(const std::string& ip, const std::string& service, const std::string& action,
                 const Args& args, Xml& result);

  public:
    explicit Sonos(Transport& t) : http(t) {}
    std::string error;
    bool topology(const std::string& ip, std::vector<Room>& rooms);
    Playback poll(const Room& room);
    bool execute(const Room& room, Action action);
};
} // namespace remote
