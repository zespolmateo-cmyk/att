// Mateo Infinity Pro - a small XML reader and writer (etap M11)
// Enough for the audio definition model of ITU-R BS.2076 inside a BW64 'axml' chunk: elements, attributes,
// text, the five predefined entities and numeric character references, comments, CDATA, the XML declaration
// and processing instructions (skipped), DOCTYPE (skipped). Namespaces are kept in the names; find() and
// child() compare the local part (after ':'), so <ebuCoreMain> and <ebucore:ebuCoreMain> both match.
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace mateo::xml
{

struct Element
{
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::string text;                                  // the text directly inside (concatenated, unescaped)
    std::vector<std::unique_ptr<Element>> children;

    static std::string localName (const std::string& n);
    const std::string* attribute (const std::string& n) const;   // by local name
    std::string attr (const std::string& n, const std::string& fallback = {}) const;
    const Element* child (const std::string& n) const;           // first child of that local name
    std::vector<const Element*> childrenNamed (const std::string& n) const;
    std::string childText (const std::string& n, const std::string& fallback = {}) const;   // trimmed
    // depth-first: every element of that local name below (and including) this one
    void findAll (const std::string& n, std::vector<const Element*>& out) const;

    Element& add (const std::string& childName);
    Element& set (const std::string& attrName, const std::string& value);
};

struct ParseResult
{
    std::unique_ptr<Element> root;
    std::string error;                                  // empty when ok; with the line number
};

ParseResult parse (const std::string& text);
std::string write (const Element& root, bool declaration = true);
std::string escape (const std::string& s);
std::string trim (const std::string& s);

} // namespace mateo::xml
