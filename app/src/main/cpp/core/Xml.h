#pragma once

// Internal to the core: hardened XML parsing for the files inside a book,
// and namespace resolution. Prefixes are conventional, not fixed, so every
// element and attribute is identified by its namespace URI and local name.

#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "core/Failure.h"
#include "core/Limits.h"
#include "pugixml.hpp"

namespace leanbook::core::detail {

// Namespaces the core reads.
enum class Ns : unsigned char {
    None,       // no namespace (unprefixed attributes, or no default namespace)
    Other,      // a namespace the core does not need
    Container,  // OCF container (META-INF/container.xml)
    Opf,        // OPF package document
    Dc,         // Dublin Core elements
    Xhtml,      // XHTML
    Ops,        // EPUB structural semantics (epub:type)
    Ncx,        // EPUB 2 NCX
    Enc,        // XML Encryption (META-INF/encryption.xml)
    Svg,        // SVG
    Xlink,      // XLink (SVG image references)
    Xml,        // the xml: prefix (xml:lang)
    MathMl,     // MathML
};

Ns NamespaceFromUri(std::string_view uri);

struct QName {
    Ns ns = Ns::None;
    const char* local = "";

    bool Is(Ns expected, const char* name) const {
        return ns == expected && std::strcmp(local, name) == 0;
    }
};

// A stack of xmlns bindings for a depth-first walk. Push() an element on the
// way down, Pop(mark) on the way up.
class NsScope final {
public:
    std::size_t Mark() const { return bindings_.size(); }
    void Push(pugi::xml_node element);
    void Pop(std::size_t mark) { bindings_.resize(mark); }

    QName Element(pugi::xml_node element) const;
    QName Attribute(pugi::xml_attribute attribute) const;

private:
    struct Binding {
        const char* prefix;
        std::size_t length;
        Ns ns;
    };
    Ns Lookup(const char* prefix, std::size_t length) const;
    std::vector<Binding> bindings_;
};

// One parsed XML file. The source bytes are parsed in place, so they live
// beside the document.
struct XmlPart {
    std::string source;
    pugi::xml_document document;
};

// Brings the source to valid UTF-8: decodes UTF-16 (with or without a byte
// order mark) and a declared ISO-8859-1 or windows-1252, drops a UTF-8 byte
// order mark, and replaces invalid UTF-8 with U+FFFD. Then rewrites each HTML
// 4.01 named character reference, such as &nbsp;, as a numeric one, outside
// comments, CDATA sections, processing instructions and the DOCTYPE.
void PrepareXmlSource(std::string& source);

// Parses a book's XML. A DOCTYPE is accepted but never followed: no external
// DTD is loaded and no entity the book declares is expanded (its references
// stay as text). Element depth is bounded and duplicate attributes are
// refused.
bool ParseXmlPart(XmlPart& part, const Limits& limits, Failure& failure);

// Parses a chapter the same way, but keeps what was read before an error, so
// a broken chapter can still show its first part. Returns false only when
// not even a root element was read. *complete is false when anything was
// wrong: an error, nesting deeper than the limit, or a repeated attribute.
bool ParseXmlPartial(XmlPart& part, const Limits& limits, bool* complete);

// The value of the first attribute in `ns` with local name `local`.
pugi::xml_attribute FindAttribute(const NsScope& scope, pugi::xml_node element, Ns ns,
                                  const char* local);

// The text of an element and its descendants, whitespace collapsed to single
// spaces and trimmed, at most `limit` bytes (cut at a character boundary).
std::string CollapsedText(pugi::xml_node element, std::size_t limit);

void AppendUtf8(std::string& output, std::uint32_t codePoint);

}  // namespace leanbook::core::detail
