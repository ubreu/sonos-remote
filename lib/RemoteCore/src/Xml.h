#pragma once
#include <string>
#include <vector>
#include <utility>

namespace remote {
struct Xml {
    std::string name, text;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::vector<Xml> children;
    std::string attr(const std::string& key) const;
    const Xml* child(const std::string& key) const;
    const Xml* descendant(const std::string& key) const;
};
// Bounded, namespace-local XML adapter around TinyXML2.
// No DTDs, external entities or mixed-content reconstruction.
bool parseXml(const std::string& input, Xml& result);
std::string escapeXml(const std::string& value);
} // namespace remote
