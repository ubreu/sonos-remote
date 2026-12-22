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
    // Volume of the whole session; not filled by Sonos::poll.
    bool groupVolumeKnown = false;
    int groupVolume = 0;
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
// A Sonos group: every room that shares one coordinator.
struct Session {
    std::string coordinatorId, coordinatorIp, name;
    std::vector<std::string> roomIds; // sorted by room name
    bool playing = false;
    std::string title;
};
// Sorted by name. The name is the coordinator's room name (or the first member's if the
// coordinator is not a visible room), followed by " + N" for N further members.
std::vector<Session> deriveSessions(const std::vector<Room>& rooms);
int sessionOf(const std::vector<Session>& sessions, const std::string& roomId);
// Whether `leaving` may leave the session of `selected`: false if it is not in that session or
// is its only room. newSelected is `selected`, or, when `selected` itself leaves, the first
// other member by room name, so control stays with the rooms that keep playing.
bool planLeave(const std::vector<Room>& rooms, const std::string& selected,
               const std::string& leaving, std::string& newSelected);
// Whether both rooms are known and share a coordinator.
bool sameSession(const std::vector<Room>& rooms, const std::string& a, const std::string& b);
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
    // Session (group) volume, addressed to the room's coordinator.
    bool groupVolume(const Room& room, int& volume);
    bool adjustGroupVolume(const Room& room, int delta, int& volume);
    bool join(const Room& room, const Room& anchor);      // room joins anchor's session
    bool leave(const Room& room);                         // room becomes a session of its own
    Playback transport(const std::string& coordinatorIp); // transport state and title only
};
} // namespace remote
