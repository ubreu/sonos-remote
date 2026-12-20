#include "Xml.h"
#include <tinyxml2.h>
#include <cstring>
namespace remote {
namespace {
std::string local(const char* name) {
    const char* colon = std::strrchr(name, ':');
    return colon ? colon + 1 : name;
}
bool copyNode(const tinyxml2::XMLElement& src, Xml& dst, unsigned depth, unsigned& nodes) {
    if (depth > 24 || ++nodes > 2048)
        return false;
    dst.name = local(src.Name());
    for (auto a = src.FirstAttribute(); a; a = a->Next()) {
        if (dst.attributes.size() >= 64)
            return false;
        dst.attributes.emplace_back(local(a->Name()), a->Value());
    }
    for (auto n = src.FirstChild(); n; n = n->NextSibling()) {
        if (auto t = n->ToText())
            dst.text += t->Value();
        else if (auto e = n->ToElement()) {
            Xml child;
            if (!copyNode(*e, child, depth + 1, nodes))
                return false;
            dst.children.push_back(std::move(child));
        }
    }
    return true;
}
} // namespace
std::string Xml::attr(const std::string& key) const {
    for (auto& a : attributes)
        if (a.first == key)
            return a.second;
    return {};
}
const Xml* Xml::child(const std::string& key) const {
    for (auto& c : children)
        if (c.name == key)
            return &c;
    return nullptr;
}
const Xml* Xml::descendant(const std::string& key) const {
    if (name == key)
        return this;
    for (auto& c : children)
        if (auto v = c.descendant(key))
            return v;
    return nullptr;
}
bool parseXml(const std::string& input, Xml& result) {
    if (input.empty() || input.size() > 256 * 1024 ||
        input.find("<!DOCTYPE") != std::string::npos || input.find('\0') != std::string::npos)
        return false;
    tinyxml2::XMLDocument doc;
    if (doc.Parse(input.data(), input.size()) != tinyxml2::XML_SUCCESS)
        return false;
    auto root = doc.RootElement();
    if (!root || root->NextSiblingElement())
        return false;
    Xml tmp;
    unsigned nodes = 0;
    if (!copyNode(*root, tmp, 0, nodes))
        return false;
    result = std::move(tmp);
    return true;
}
std::string escapeXml(const std::string& value) {
    std::string out;
    for (char c : value) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        case '\'':
            out += "&apos;";
            break;
        default:
            out += c;
        }
    }
    return out;
}
} // namespace remote
