#include "Xml.h"

#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace mateo::xml
{

std::string Element::localName (const std::string& n)
{
    const auto p = n.find (':');
    return p == std::string::npos ? n : n.substr (p + 1);
}

const std::string* Element::attribute (const std::string& n) const
{
    for (const auto& a : attributes)
        if (a.first == n || localName (a.first) == n) return &a.second;
    return nullptr;
}

std::string Element::attr (const std::string& n, const std::string& fallback) const
{
    const auto* a = attribute (n);
    return a != nullptr ? *a : fallback;
}

const Element* Element::child (const std::string& n) const
{
    for (const auto& c : children)
        if (localName (c->name) == n) return c.get();
    return nullptr;
}

std::vector<const Element*> Element::childrenNamed (const std::string& n) const
{
    std::vector<const Element*> out;
    for (const auto& c : children)
        if (localName (c->name) == n) out.push_back (c.get());
    return out;
}

std::string Element::childText (const std::string& n, const std::string& fallback) const
{
    const auto* c = child (n);
    return c != nullptr ? trim (c->text) : fallback;
}

void Element::findAll (const std::string& n, std::vector<const Element*>& out) const
{
    if (localName (name) == n) out.push_back (this);
    for (const auto& c : children) c->findAll (n, out);
}

Element& Element::add (const std::string& childName)
{
    children.push_back (std::make_unique<Element>());
    children.back()->name = childName;
    return *children.back();
}

Element& Element::set (const std::string& attrName, const std::string& value)
{
    for (auto& a : attributes)
        if (a.first == attrName) { a.second = value; return *this; }
    attributes.emplace_back (attrName, value);
    return *this;
}

std::string trim (const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r')) --b;
    return s.substr (a, b - a);
}

namespace
{
    void appendUtf8 (std::string& out, uint32_t cp)
    {
        if (cp < 0x80) out += static_cast<char> (cp);
        else if (cp < 0x800) { out += static_cast<char> (0xC0 | (cp >> 6)); out += static_cast<char> (0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += static_cast<char> (0xE0 | (cp >> 12)); out += static_cast<char> (0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char> (0x80 | (cp & 0x3F)); }
        else { out += static_cast<char> (0xF0 | (cp >> 18)); out += static_cast<char> (0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char> (0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char> (0x80 | (cp & 0x3F)); }
    }

    struct Parser
    {
        const std::string& s;
        size_t i = 0;
        std::string error;

        explicit Parser (const std::string& t) : s (t) {}

        int line() const
        {
            int l = 1;
            for (size_t k = 0; k < i && k < s.size(); ++k) if (s[k] == '\n') ++l;
            return l;
        }
        bool fail (const std::string& m) { if (error.empty()) error = m + " (linia " + std::to_string (line()) + ")"; return false; }
        bool at (const char* t) const { return s.compare (i, std::char_traits<char>::length (t), t) == 0; }
        void skipSpace() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
        bool skipPast (const char* t)
        {
            const auto p = s.find (t, i);
            if (p == std::string::npos) return fail (std::string ("brak \"") + t + "\"");
            i = p + std::char_traits<char>::length (t);
            return true;
        }
        static bool nameChar (char c) { return std::isalnum (static_cast<unsigned char> (c)) || c == '_' || c == ':' || c == '-' || c == '.' || (static_cast<unsigned char> (c) >= 0x80); }

        bool unescape (const std::string& raw, std::string& out)
        {
            out.clear();
            out.reserve (raw.size());
            for (size_t k = 0; k < raw.size(); ++k)
            {
                if (raw[k] != '&') { out += raw[k]; continue; }
                const auto e = raw.find (';', k);
                if (e == std::string::npos) return fail ("niezamknięta encja");
                const auto ent = raw.substr (k + 1, e - k - 1);
                if (ent == "lt") out += '<';
                else if (ent == "gt") out += '>';
                else if (ent == "amp") out += '&';
                else if (ent == "quot") out += '"';
                else if (ent == "apos") out += '\'';
                else if (! ent.empty() && ent[0] == '#')
                {
                    const bool hex = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X');
                    char* end = nullptr;
                    const auto cp = std::strtoul (ent.c_str() + (hex ? 2 : 1), &end, hex ? 16 : 10);
                    if (end == nullptr || *end != 0 || cp > 0x10FFFF) return fail ("błędne odwołanie znakowe &" + ent + ";");
                    appendUtf8 (out, static_cast<uint32_t> (cp));
                }
                else return fail ("nieznana encja &" + ent + ";");
                k = e;
            }
            return true;
        }

        // skips declarations, comments, processing instructions and DOCTYPE between elements
        bool skipMisc()
        {
            for (;;)
            {
                skipSpace();
                if (at ("<?")) { if (! skipPast ("?>")) return false; }
                else if (at ("<!--")) { if (! skipPast ("-->")) return false; }
                else if (at ("<!DOCTYPE")) { if (! skipPast (">")) return false; }
                else return true;
            }
        }

        bool element (Element& e, int depth)
        {
            if (depth > 200) return fail ("zbyt głębokie zagnieżdżenie");
            if (i >= s.size() || s[i] != '<') return fail ("oczekiwano elementu");
            ++i;
            const size_t n0 = i;
            while (i < s.size() && nameChar (s[i])) ++i;
            if (i == n0) return fail ("pusta nazwa elementu");
            e.name = s.substr (n0, i - n0);
            for (;;)
            {
                skipSpace();
                if (i >= s.size()) return fail ("niezamknięty element <" + e.name + ">");
                if (at ("/>")) { i += 2; return true; }
                if (s[i] == '>') { ++i; break; }
                const size_t a0 = i;
                while (i < s.size() && nameChar (s[i])) ++i;
                if (i == a0) return fail ("błędny atrybut w <" + e.name + ">");
                const auto an = s.substr (a0, i - a0);
                skipSpace();
                if (i >= s.size() || s[i] != '=') return fail ("brak '=' po atrybucie " + an);
                ++i;
                skipSpace();
                if (i >= s.size() || (s[i] != '"' && s[i] != '\'')) return fail ("brak cudzysłowu w atrybucie " + an);
                const char q = s[i++];
                const auto v0 = i;
                const auto v1 = s.find (q, i);
                if (v1 == std::string::npos) return fail ("niezamknięty atrybut " + an);
                std::string v;
                if (! unescape (s.substr (v0, v1 - v0), v)) return false;
                e.attributes.emplace_back (an, v);
                i = v1 + 1;
            }
            // content
            for (;;)
            {
                if (i >= s.size()) return fail ("brak zamknięcia </" + e.name + ">");
                if (at ("</"))
                {
                    i += 2;
                    const size_t n1 = i;
                    while (i < s.size() && nameChar (s[i])) ++i;
                    if (s.compare (n1, i - n1, e.name) != 0 || i - n1 != e.name.size()) return fail ("zamknięcie nie pasuje do <" + e.name + ">");
                    skipSpace();
                    if (i >= s.size() || s[i] != '>') return fail ("błędne zamknięcie </" + e.name + ">");
                    ++i;
                    return true;
                }
                if (at ("<!--")) { if (! skipPast ("-->")) return false; continue; }
                if (at ("<![CDATA["))
                {
                    i += 9;
                    const auto p = s.find ("]]>", i);
                    if (p == std::string::npos) return fail ("niezamknięte CDATA");
                    e.text += s.substr (i, p - i);
                    i = p + 3;
                    continue;
                }
                if (at ("<?")) { if (! skipPast ("?>")) return false; continue; }
                if (s[i] == '<')
                {
                    e.children.push_back (std::make_unique<Element>());
                    if (! element (*e.children.back(), depth + 1)) return false;
                    continue;
                }
                const auto p = s.find ('<', i);
                const auto raw = s.substr (i, (p == std::string::npos ? s.size() : p) - i);
                std::string t;
                if (! unescape (raw, t)) return false;
                e.text += t;
                i = p == std::string::npos ? s.size() : p;
            }
        }
    };

    void writeElement (const Element& e, std::string& out, int indent)
    {
        out.append (static_cast<size_t> (indent * 2), ' ');
        out += "<" + e.name;
        for (const auto& a : e.attributes) out += " " + a.first + "=\"" + escape (a.second) + "\"";
        const auto t = trim (e.text);
        if (e.children.empty() && t.empty()) { out += "/>\n"; return; }
        out += ">";
        if (e.children.empty()) { out += escape (t) + "</" + e.name + ">\n"; return; }
        out += "\n";
        if (! t.empty()) { out.append (static_cast<size_t> ((indent + 1) * 2), ' '); out += escape (t) + "\n"; }
        for (const auto& c : e.children) writeElement (*c, out, indent + 1);
        out.append (static_cast<size_t> (indent * 2), ' ');
        out += "</" + e.name + ">\n";
    }
}

std::string escape (const std::string& s)
{
    std::string out;
    out.reserve (s.size());
    for (char c : s)
    {
        switch (c)
        {
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out += c;
        }
    }
    return out;
}

ParseResult parse (const std::string& text)
{
    ParseResult r;
    Parser p (text);
    // a byte-order mark and trailing zero padding (axml chunks are often padded) are allowed
    if (p.at ("\xEF\xBB\xBF")) p.i = 3;
    if (! p.skipMisc()) { r.error = p.error; return r; }
    auto root = std::make_unique<Element>();
    if (! p.element (*root, 0)) { r.error = p.error; return r; }
    if (! p.skipMisc()) { r.error = p.error; return r; }
    while (p.i < text.size() && (text[p.i] == 0 || text[p.i] == ' ' || text[p.i] == '\n' || text[p.i] == '\r' || text[p.i] == '\t')) ++p.i;
    if (p.i < text.size()) { r.error = "dane po elemencie głównym (linia " + std::to_string (p.line()) + ")"; return r; }
    r.root = std::move (root);
    return r;
}

std::string write (const Element& root, bool declaration)
{
    std::string out;
    if (declaration) out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    writeElement (root, out, 0);
    return out;
}

} // namespace mateo::xml
