#include <Gesture.h>
#include <Pending.h>
#include <Sonos.h>
#include <Text.h>
#include <Volume.h>
#include <cassert>
#include <deque>
#include <iostream>
using namespace remote;

static const std::string members = R"(<ZoneGroupState><ZoneGroups>
<ZoneGroup Coordinator="RINCON_A" ID="A">
<ZoneGroupMember UUID="RINCON_B" ZoneName="Kitchen &amp; Dining" Location="http://192.168.1.11:1400/xml/device_description.xml"/>
<ZoneGroupMember UUID="RINCON_A" ZoneName="Living Room" Location="http://192.168.1.10:1400/xml/device_description.xml"><Satellite UUID="RINCON_C"/></ZoneGroupMember>
<ZoneGroupMember UUID="RINCON_D" ZoneName="Hidden" Invisible="1" Location="http://192.168.1.12:1400/xml/device_description.xml"/>
</ZoneGroup><ZoneGroup Coordinator="Missing"><ZoneGroupMember UUID="RINCON_X" ZoneName="Other" Location="http://192.168.1.13:1400/xml/device_description.xml"/></ZoneGroup>
</ZoneGroups></ZoneGroupState>)";
std::string reply(const std::string& action, const std::string& content = "") {
    return "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:" +
           action + "Response xmlns:u=\"urn:test\">" + content + "</u:" + action +
           "Response></s:Body></s:Envelope>";
}
struct Request {
    std::string ip, path, action, body;
};
struct Fake : Transport {
    std::vector<Request> calls;
    std::deque<Response> responses;
    Response post(const std::string& ip, const std::string& path, const std::string& action,
                  const std::string& body) override {
        calls.push_back({ip, path, action, body});
        assert(!responses.empty());
        auto r = responses.front();
        responses.pop_front();
        return r;
    }
    void add(const std::string& action, const std::string& data = "") {
        responses.push_back({200, reply(action, data)});
    }
    void clear() {
        assert(responses.empty());
        calls.clear();
    }
};
#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            std::cerr << "FAIL " << __LINE__ << ": " << #expr << "\n";                             \
            return 1;                                                                              \
        }                                                                                          \
        ++checks;                                                                                  \
    } while (0)
int main() {
    int checks = 0;
    Xml x;
    CHECK(parseXml(
        "<?xml version=\"1.0\"?><a xmlns:d=\"urn:t\"><d:b x=\"a&amp;b\">foo &#xE9;</d:b></a>", x));
    CHECK(x.child("b")->attr("x") == "a&b");
    CHECK(x.child("b")->text == "foo é");
    CHECK(!parseXml("<a><b></a>", x));
    CHECK(!parseXml("<!DOCTYPE a SYSTEM 'file:///etc/passwd'><a/>", x));
    CHECK(!parseXml(std::string(256 * 1024 + 1, 'x'), x));
    CHECK(!parseXml("<a/><b/>", x));
    CHECK(validIp("192.168.1.10"));
    CHECK(!validIp("256.1.2.3"));
    CHECK(!validIp("foo.example"));
    CHECK(!validIp("1.2.3.4:1400"));
    CHECK(discoveryIp("HTTP/1.1 200 OK\r\nLoCaTiOn: "
                      "http://192.168.1.10:1400/xml/device_description.xml\r\n\r\n") ==
          "192.168.1.10");
    CHECK(
        discoveryIp("HTTP/1.1 404 Not Found\r\nLOCATION: http://192.168.1.10:1400/a\r\n").empty());
    CHECK(discoveryIp("HTTP/1.1 200 OK\r\nLOCATION: http://example.com:1400/a\r\n").empty());
    CHECK(discoveryIp("HTTP/1.1 200 OK\r\nLOCATION: http://192.168.1.10:14000/a\r\n").empty());
    CHECK(parseXml(soapEnvelope("AVTransport", "Play", {{"Speed", "1&<\""}}), x));
    CHECK(x.descendant("Speed")->text == "1&<\"");
    CHECK(soapAction("AVTransport", "Play") ==
          "\"urn:schemas-upnp-org:service:AVTransport:1#Play\"");
    std::vector<Room> rooms;
    CHECK(parseTopology(members, rooms));
    CHECK(rooms.size() == 2);
    CHECK(rooms[0].name == "Kitchen & Dining");
    CHECK(rooms[0].ip == "192.168.1.11");
    CHECK(rooms[0].coordinatorIp == "192.168.1.10");
    CHECK(selectRoom(rooms, "RINCON_A") == 1);
    CHECK(selectRoom(rooms, "absent") == 0);
    CHECK(selectRoom({}, "absent") == -1);
    CHECK(!parseTopology("<ZoneGroups/>", rooms));
    CHECK(rooms.size() == 2);
    Fake fake;
    Sonos client(fake);
    fake.add("GetZoneGroupState", "<ZoneGroupState>" + escapeXml(members) + "</ZoneGroupState>");
    CHECK(client.topology("192.168.1.10", rooms));
    CHECK(fake.calls[0].path == "/ZoneGroupTopology/Control");
    fake.clear();
    const Room room = rooms[0];
    fake.add("GetTransportInfo", "<CurrentTransportState>PLAYING</CurrentTransportState>");
    fake.add("Pause");
    CHECK(client.execute(room, Action::Toggle));
    CHECK(fake.calls.size() == 2);
    CHECK(fake.calls[1].ip == room.coordinatorIp);
    CHECK(fake.calls[1].action == soapAction("AVTransport", "Pause"));
    fake.clear();
    fake.add("GetTransportInfo", "<CurrentTransportState>PAUSED_PLAYBACK</CurrentTransportState>");
    fake.add("Play");
    CHECK(client.execute(room, Action::Toggle));
    CHECK(fake.calls[1].body.find("<Speed>1</Speed>") != std::string::npos);
    fake.clear();
    fake.add("GetTransportInfo", "<CurrentTransportState>TRANSITIONING</CurrentTransportState>");
    CHECK(!client.execute(room, Action::Toggle));
    CHECK(fake.calls.size() == 1);
    fake.clear();
    fake.add("Next");
    CHECK(client.execute(room, Action::Next));
    CHECK(fake.calls[0].ip == room.coordinatorIp);
    fake.clear();
    fake.add("Previous");
    CHECK(client.execute(room, Action::Previous));
    fake.clear();
    fake.add("GetVolume", "<CurrentVolume>99</CurrentVolume>");
    fake.add("SetVolume");
    CHECK(client.execute(room, Action::VolumeUp));
    CHECK(fake.calls[1].ip == room.ip);
    CHECK(fake.calls[1].body.find("<DesiredVolume>100</DesiredVolume>") != std::string::npos);
    fake.clear();
    fake.add("GetVolume", "<CurrentVolume>1</CurrentVolume>");
    fake.add("SetVolume");
    CHECK(client.execute(room, Action::VolumeDown));
    CHECK(fake.calls[1].body.find("<DesiredVolume>0</DesiredVolume>") != std::string::npos);
    fake.clear();
    fake.add("GetVolume", "<CurrentVolume>100</CurrentVolume>");
    CHECK(client.execute(room, Action::VolumeUp));
    CHECK(fake.calls.size() == 1);
    fake.clear();
    fake.add("GetVolume", "<CurrentVolume>oops</CurrentVolume>");
    CHECK(!client.execute(room, Action::VolumeDown));
    CHECK(fake.calls.size() == 1);
    fake.clear();
    fake.responses.push_back(
        {500, "<s:Envelope><s:Body><s:Fault><detail><UPnPError><errorCode>701</errorCode></"
              "UPnPError></detail></s:Fault></s:Body></s:Envelope>"});
    CHECK(!client.execute(room, Action::Next));
    CHECK(client.error == "Next: 701");
    CHECK(fake.calls.size() == 1);
    fake.clear();
    fake.responses.push_back({-1, {}});
    CHECK(!client.execute(room, Action::Next));
    fake.clear();
    fake.responses.push_back({200, "<html/>"});
    CHECK(!client.execute(room, Action::Next));
    fake.clear();
    fake.add("GetTransportInfo", "<CurrentTransportState>PLAYING</CurrentTransportState>");
    fake.add("GetVolume", "<CurrentVolume>34</CurrentVolume>");
    fake.add("GetPositionInfo",
             "<TrackMetaData>" +
                 escapeXml("<DIDL-Lite><item><dc:title>Rock &amp; "
                           "Roll</dc:title><dc:creator>Artist</dc:creator><upnp:album>Album</"
                           "upnp:album></item></DIDL-Lite>") +
                 "</TrackMetaData>");
    auto p = client.poll(room);
    CHECK(p.playing && p.transportKnown && p.volumeKnown && p.volume == 34);
    CHECK(p.title == "Rock & Roll");
    CHECK(p.artist == "Artist");
    CHECK(p.album == "Album");
    fake.clear();
    fake.responses.push_back({-1, {}});
    fake.add("GetVolume", "<CurrentVolume>20</CurrentVolume>");
    fake.add("GetPositionInfo", "<TrackMetaData>NOT_IMPLEMENTED</TrackMetaData>");
    p = client.poll(room);
    CHECK(!p.transportKnown && p.volumeKnown && p.volume == 20 && p.title.empty());
    fake.clear();
    CHECK(displayText("Plain text") == "Plain text");
    CHECK(displayText("K\xc3\xbc"
                      "che") == "K\x81"
                                "che");
    CHECK(displayText("\xc3\x84\xc3\x96\xc3\x9c\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f") ==
          "\x8e\x99\x9a\x84\x94\x81\xe1");
    CHECK(displayText("Caf\xc3\xa9 S\xc3\xa3o") == "Caf\x82 Sao");
    CHECK(displayText("a\xe2\x80\x99"
                      "b \xe2\x80\x93 c\xe2\x80\xa6") == "a'b - c...");
    CHECK(displayText("\xe6\x97\xa5\xf0\x9f\x8e\xb5") == "??");
    CHECK(displayText("a\tb\nc\x01") == "a b c");
    CHECK(displayText("bad\xc3") == "bad?" && displayText("\xff\x80z") == "??z");
    {
        std::vector<Room> r = {
            {"B", "Bedroom", "10.0.0.2", "B", "10.0.0.2"},
            {"K", "Kitchen", "10.0.0.1", "K", "10.0.0.1"},
            {"L", "Living room", "10.0.0.3", "K", "10.0.0.1"},
            {"O", "Office", "10.0.0.4", "HIDDEN", "10.0.0.9"},
        };
        auto s = deriveSessions(r);
        CHECK(s.size() == 3);
        CHECK(s[0].name == "Bedroom" && s[0].roomIds == std::vector<std::string>{"B"});
        CHECK(s[1].name == "Kitchen + 1" && s[1].coordinatorIp == "10.0.0.1");
        CHECK((s[1].roomIds == std::vector<std::string>{"K", "L"}));
        CHECK(s[2].name == "Office" && s[2].coordinatorId == "HIDDEN");
        CHECK(sessionOf(s, "L") == 1);
        CHECK(sessionOf(s, "nope") == -1);
        CHECK(deriveSessions({}).empty());
    }
    {
        Fake f;
        Sonos so(f);
        Room member{"L", "Living room", "10.0.0.3", "K", "10.0.0.1"};
        int v = -1;
        f.add("GetGroupVolume", "<CurrentVolume>40</CurrentVolume>");
        CHECK(so.groupVolume(member, v) && v == 40);
        CHECK(f.calls[0].ip == "10.0.0.1");
        CHECK(f.calls[0].path == "/MediaRenderer/GroupRenderingControl/Control");
        f.clear();
        f.add("SnapshotGroupVolume");
        f.add("SetRelativeGroupVolume", "<NewVolume>37</NewVolume>");
        CHECK(so.adjustGroupVolume(member, -3, v) && v == 37);
        CHECK(f.calls.size() == 2 && f.calls[1].ip == "10.0.0.1");
        CHECK(f.calls[1].body.find("<Adjustment>-3</Adjustment>") != std::string::npos);
        f.clear();
        f.add("GetGroupVolume", "<CurrentVolume>abc</CurrentVolume>");
        CHECK(!so.groupVolume(member, v));
        f.clear();
        f.responses.push_back({500, ""});
        CHECK(!so.adjustGroupVolume(member, 1, v) && !so.error.empty());
        f.clear();
    }
    {
        using GT = GestureType;
        GestureRecognizer g;
        CHECK(g.feed(true, 200, 300, 0).type == GT::Press);
        CHECK(g.feed(true, 205, 302, 20).type == GT::None);
        auto tap = g.feed(false, 205, 302, 40);
        CHECK(tap.type == GT::Tap && tap.x == 200 && tap.y == 300 && !tap.held);
        CHECK(g.feed(false, 0, 0, 60).type == GT::None);
        // A swipe that starts on a control never taps.
        g.feed(true, 233, 300, 100);
        CHECK(g.feed(true, 180, 305, 120).type == GT::None);
        CHECK(g.feed(true, 120, 310, 140).type == GT::None);
        CHECK(g.feed(false, 120, 310, 160).type == GT::SwipeLeft);
        g.feed(true, 100, 300, 200);
        g.feed(true, 220, 300, 220);
        CHECK(g.feed(false, 220, 300, 240).type == GT::SwipeRight);
        // Drifting off a button, even back again, is not a tap.
        g.feed(true, 233, 300, 300);
        g.feed(true, 270, 300, 320);
        g.feed(true, 235, 300, 340);
        CHECK(g.feed(false, 235, 300, 360).type == GT::Cancel);
        // A diagonal drag is not a swipe.
        g.feed(true, 100, 100, 400);
        g.feed(true, 200, 180, 420);
        CHECK(g.feed(false, 200, 180, 440).type == GT::Cancel);
        // A vertical drag scrolls and never swipes or taps.
        g.feed(true, 233, 200, 500);
        auto d = g.feed(true, 235, 240, 520);
        CHECK(d.type == GT::DragY && d.dy == 40);
        CHECK(g.feed(true, 235, 250, 540).dy == 10);
        CHECK(g.feed(false, 235, 250, 560).type == GT::Cancel);
        // Hold-to-repeat.
        g.feed(true, 316, 340, 1000);
        CHECK(g.feed(true, 316, 340, 1399).type == GT::None);
        CHECK(g.feed(true, 316, 340, 1400).type == GT::HoldRepeat);
        CHECK(g.feed(true, 316, 340, 1450).type == GT::None);
        CHECK(g.feed(true, 316, 340, 1500).type == GT::HoldRepeat);
        auto rel = g.feed(false, 316, 340, 1520);
        CHECK(rel.type == GT::Tap && rel.held);
    }
    {
        VolumeStepper v;
        CHECK(!v.known() && !v.step(1, 0));
        v.sync(40, true, 0);
        CHECK(v.known() && v.shown() == 40);
        CHECK(v.step(1, 1000) && v.step(1, 1050) && v.shown() == 42);
        CHECK(v.takePending(1050) == 2);
        CHECK(v.step(1, 1100) && v.takePending(1100) == 0); // too soon
        // A stale poll while holding does not pull the number back.
        v.sync(40, true, 1200);
        CHECK(v.shown() == 43);
        CHECK(v.takePending(1300) == 1);
        v.sync(42, true, 1400); // within SETTLE
        CHECK(v.shown() == 43);
        v.sync(43, true, 2900);
        CHECK(v.shown() == 43);
        v.sync(99, true, 5000);
        CHECK(v.step(1, 5000) && !v.step(1, 5010) && v.shown() == 100);
        CHECK(v.takePending(5300) == 1);
        v.sync(0, true, 9000);
        CHECK(!v.step(-1, 9000) && v.takePending(9300) == 0);
        v.sync(0, false, 12000);
        CHECK(!v.known());
    }
    {
        CHECK(utf8Prefix("Beyonc\xC3\xA9 live", 7) == "Beyonc\xC3\xA9");
        CHECK(utf8Prefix("\xE6\x97\xA5\xE6\x9C\xAC", 1) == "\xE6\x97\xA5");
        CHECK(utf8Prefix("abc", 10) == "abc" && utf8Prefix("", 3).empty());
        CHECK(utf8Prefix("a\xC3", 5) == "a\xC3"); // truncated sequence kept as one unit
        CHECK(utf8Prefix("\xFF\xFFz", 2) == "\xFF\xFF");
        CHECK(utf8Length("Beyonc\xC3\xA9") == 7 && utf8Length("\xFF\xFFz") == 3);
    }
    {
        std::vector<Room> r = {
            {"B", "Bedroom", "10.0.0.2", "B", "10.0.0.2"},
            {"K", "Kitchen", "10.0.0.1", "K", "10.0.0.1"},
            {"L", "Living room", "10.0.0.3", "K", "10.0.0.1"},
        };
        std::string next;
        CHECK(planLeave(r, "K", "L", next) && next == "K");
        CHECK(planLeave(r, "K", "K", next) && next == "L"); // selected coordinator leaves
        CHECK(planLeave(r, "L", "L", next) && next == "K");
        CHECK(!planLeave(r, "B", "B", next)); // last speaker
        CHECK(!planLeave(r, "K", "B", next)); // not in the session
        CHECK(!planLeave(r, "nope", "K", next));
        CHECK(sameSession(r, "K", "L") && sameSession(r, "L", "K") && sameSession(r, "K", "K"));
        CHECK(!sameSession(r, "K", "B") && !sameSession(r, "K", "nope"));
        Fake f;
        Sonos so(f);
        f.add("SetAVTransportURI");
        CHECK(so.join(r[0], r[2]));
        CHECK(f.calls[0].ip == "10.0.0.2");
        CHECK(f.calls[0].body.find("<CurrentURI>x-rincon:K</CurrentURI>") != std::string::npos);
        CHECK(f.calls[0].body.find("<CurrentURIMetaData></CurrentURIMetaData>") !=
              std::string::npos);
        f.clear();
        f.add("BecomeCoordinatorOfStandaloneGroup");
        CHECK(so.leave(r[2]) && f.calls[0].ip == "10.0.0.3");
        f.clear();
        f.responses.push_back({500, ""});
        CHECK(!so.join(r[0], r[2]) && !so.error.empty());
        f.clear();
        f.add("GetTransportInfo", "<CurrentTransportState>PLAYING</CurrentTransportState>");
        f.add("GetPositionInfo",
              "<TrackMetaData>" +
                  escapeXml("<DIDL-Lite><item><dc:title>Jazz FM</dc:title></item></DIDL-Lite>") +
                  "</TrackMetaData>");
        auto p = so.transport("10.0.0.2");
        CHECK(p.playing && p.transportKnown && p.title == "Jazz FM" && f.calls.size() == 2);
        CHECK(f.calls[0].ip == "10.0.0.2" && f.calls[1].ip == "10.0.0.2");
        f.clear();
    }
    CHECK(clampScroll(-30, 6, 4, 70) == 0);
    CHECK(clampScroll(90, 6, 4, 70) == 90);
    CHECK(clampScroll(500, 6, 4, 70) == 140);
    CHECK(clampScroll(50, 3, 4, 70) == 0);
    CHECK(clampScroll(50, 0, 4, 70) == 0);
    {
        // Rendering is slow enough to hide touch samples, so it waits while a touch could still
        // turn into a swipe: a young still touch, or a horizontal drag.
        using GT = GestureType;
        GestureRecognizer g;
        CHECK(!g.deferRender(0));
        g.feed(true, 233, 300, 1000);
        CHECK(g.deferRender(1000) && g.deferRender(1119));
        CHECK(!g.deferRender(1120)); // settled: the pressed highlight may be drawn
        g.feed(true, 180, 300, 1130);
        g.feed(true, 120, 300, 1150);
        CHECK(g.deferRender(1500)); // swiping
        CHECK(g.feed(false, 0, 0, 1520).type == GT::SwipeLeft);
        CHECK(!g.deferRender(1520));
        g.feed(true, 233, 200, 2000);
        g.feed(true, 233, 240, 2020);
        CHECK(!g.deferRender(2020)); // a scrolling list follows the finger
        g.feed(false, 0, 0, 2040);
        // Hold repeats catch up when samples arrive late.
        g.feed(true, 316, 340, 3000);
        auto first = g.feed(true, 316, 340, 3400);
        CHECK(first.type == GT::HoldRepeat && first.repeats == 1);
        auto late = g.feed(true, 316, 340, 3650);
        CHECK(late.type == GT::HoldRepeat && late.repeats == 2);
        CHECK(g.feed(true, 316, 340, 3690).type == GT::None);
        CHECK(g.feed(true, 316, 340, 3700).repeats == 1);
        g.feed(false, 0, 0, 3720);
    }
    {
        using O = PendingChange::Outcome;
        PendingChange p;
        CHECK(!p.active());
        p.begin("L", false, "old error", 1000);
        CHECK(p.active() && p.room() == "L");
        CHECK(p.check(true, false, "old error", 1100) == O::Waiting); // stale message
        CHECK(p.check(true, false, "", 1200) == O::Waiting);
        CHECK(p.check(true, false, "old error", 1300) == O::Failed); // same text, but new
        CHECK(!p.active() && p.room().empty());
        p.begin("L", false, "", 2000);
        CHECK(p.check(true, false, "Join: 500", 2100) == O::Failed);
        p.begin("L", false, "", 2000);
        CHECK(p.check(true, true, "", 2500) == O::Done && !p.active());
        p.begin("L", true, "", 3000);
        CHECK(p.check(false, false, "", 3100) == O::Gone);
        p.begin("L", true, "", 4000);
        CHECK(p.check(true, true, "", 18999) == O::Waiting); // a slow leave is still pending
        CHECK(p.check(true, true, "", 19000) == O::TimedOut);
        CHECK(p.check(true, true, "", 19100) == O::Waiting && !p.active()); // idle
    }
    std::cout << "PASS: " << checks << " checks\n";
}
