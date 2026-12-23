#include "Bw64.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace mateo::bw64
{

namespace
{
    uint16_t le16 (const unsigned char* p) { return static_cast<uint16_t> (p[0] | (p[1] << 8)); }
    uint32_t le32 (const unsigned char* p) { return static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8) | (static_cast<uint32_t> (p[2]) << 16) | (static_cast<uint32_t> (p[3]) << 24); }
    uint64_t le64 (const unsigned char* p) { return static_cast<uint64_t> (le32 (p)) | (static_cast<uint64_t> (le32 (p + 4)) << 32); }

    std::filesystem::path fsPath (const std::string& utf8)
    {
#if defined(__cpp_char8_t)
        return std::filesystem::path (std::u8string (utf8.begin(), utf8.end()));
#else
        return std::filesystem::u8path (utf8);
#endif
    }

    std::string field (const unsigned char* p, size_t n)
    {
        std::string s (reinterpret_cast<const char*> (p), n);
        while (! s.empty() && (s.back() == 0 || s.back() == ' ')) s.pop_back();
        return s;
    }

    void put16 (std::string& b, uint32_t v) { b += static_cast<char> (v & 0xFF); b += static_cast<char> ((v >> 8) & 0xFF); }
    void put32 (std::string& b, uint32_t v) { put16 (b, v & 0xFFFF); put16 (b, v >> 16); }
    void put64 (std::string& b, uint64_t v) { put32 (b, static_cast<uint32_t> (v & 0xFFFFFFFFu)); put32 (b, static_cast<uint32_t> (v >> 32)); }
    void putField (std::string& b, const std::string& s, size_t n) { std::string t = s.substr (0, n); t.resize (n, '\0'); b += t; }
}

bool Reader::open (const std::string& path, Info& info)
{
    close();
    info = Info {};
    auto fail = [&info] (const std::string& m) { info.ok = false; info.error = m; return false; };
    auto f = std::make_unique<std::ifstream> (fsPath (path), std::ios::binary);
    if (! f->good()) return fail ("Nie można otworzyć pliku.");
    unsigned char h[12];
    if (! f->read (reinterpret_cast<char*> (h), 12)) return fail ("Plik jest za krótki.");
    const std::string id (reinterpret_cast<const char*> (h), 4), wave (reinterpret_cast<const char*> (h + 8), 4);
    if ((id != "RIFF" && id != "RF64" && id != "BW64") || wave != "WAVE") return fail ("To nie jest plik WAV / BW64.");
    info.container = id;
    const bool big = id != "RIFF";
    uint64_t dataSize64 = 0;
    std::vector<std::pair<std::string, uint64_t>> table;
    bool haveFmt = false, haveData = false;
    f->seekg (0, std::ios::end);
    const auto fileSize = static_cast<uint64_t> (f->tellg());
    uint64_t pos = 12;
    while (pos + 8 <= fileSize)
    {
        f->seekg (static_cast<std::streamoff> (pos));
        unsigned char ch[8];
        if (! f->read (reinterpret_cast<char*> (ch), 8)) break;
        const std::string cid (reinterpret_cast<const char*> (ch), 4);
        uint64_t size = le32 (ch + 4);
        info.chunks.push_back (cid);
        if (big && size == 0xFFFFFFFFu)
        {
            if (cid == "data") size = dataSize64;
            else
                for (const auto& t : table) if (t.first == cid) size = t.second;
        }
        const uint64_t body = pos + 8;
        if (cid == "ds64")
        {
            std::vector<unsigned char> d (static_cast<size_t> (std::min<uint64_t> (size, 4096)));
            if (d.size() < 28 || ! f->read (reinterpret_cast<char*> (d.data()), static_cast<std::streamsize> (d.size()))) return fail ("Uszkodzony blok ds64.");
            dataSize64 = le64 (d.data() + 8);
            const auto n = le32 (d.data() + 24);
            for (uint32_t k = 0; k < n && 28 + (k + 1) * 12 <= d.size(); ++k)
                table.emplace_back (std::string (reinterpret_cast<const char*> (d.data() + 28 + k * 12), 4), le64 (d.data() + 28 + k * 12 + 4));
        }
        else if (cid == "fmt ")
        {
            unsigned char d[40] {};
            if (size < 16 || ! f->read (reinterpret_cast<char*> (d), static_cast<std::streamsize> (std::min<uint64_t> (size, 40)))) return fail ("Uszkodzony blok fmt.");
            uint16_t tag = le16 (d);
            info.channels = le16 (d + 2);
            info.fs = static_cast<double> (le32 (d + 4));
            info.blockAlign = le16 (d + 12);
            info.bits = le16 (d + 14);
            if (tag == 0xFFFE && size >= 40) tag = le16 (d + 24);       // the sub-format GUID starts with the tag
            if (tag != 1 && tag != 3) return fail ("Nieobsługiwany format próbek (kod " + std::to_string (tag) + ").");
            info.isFloat = tag == 3;
            if (info.isFloat ? (info.bits != 32 && info.bits != 64) : (info.bits != 16 && info.bits != 24 && info.bits != 32))
                return fail ("Nieobsługiwana rozdzielczość: " + std::to_string (info.bits) + " bit.");
            if (info.channels < 1 || info.blockAlign != info.channels * info.bits / 8 || info.fs < 8000.0) return fail ("Błędny nagłówek fmt.");
            haveFmt = true;
        }
        else if (cid == "data")
        {
            info.dataOffset = body;
            info.dataBytes = std::min (size, fileSize - body);
            haveData = true;
        }
        else if (cid == "axml")
        {
            if (size > (256u << 20)) return fail ("Blok axml za duży.");
            std::string x (static_cast<size_t> (size), '\0');
            if (! f->read (&x[0], static_cast<std::streamsize> (size))) return fail ("Uszkodzony blok axml.");
            const auto z = x.find ('\0');
            if (z != std::string::npos) x.resize (z);
            info.axml = std::move (x);
        }
        else if (cid == "chna")
        {
            std::vector<unsigned char> d (static_cast<size_t> (std::min<uint64_t> (size, 4u << 20)));
            if (d.size() < 4 || ! f->read (reinterpret_cast<char*> (d.data()), static_cast<std::streamsize> (d.size()))) return fail ("Uszkodzony blok chna.");
            const int uids = le16 (d.data() + 2);
            for (int k = 0; k < uids && 4 + static_cast<size_t> (k + 1) * 40 <= d.size(); ++k)
            {
                const unsigned char* e = d.data() + 4 + k * 40;
                ChnaEntry c;
                c.track = le16 (e);
                c.trackUid = field (e + 2, 12);
                c.trackFormat = field (e + 14, 14);
                c.packFormat = field (e + 28, 11);
                if (c.track > 0) info.chna.push_back (c);
            }
        }
        pos = body + size + (size & 1);
    }
    if (! haveFmt) return fail ("Brak bloku fmt.");
    if (! haveData) return fail ("Brak bloku data.");
    info.frames = info.blockAlign > 0 ? info.dataBytes / static_cast<uint64_t> (info.blockAlign) : 0;
    info.ok = true;
    in = std::move (f);
    inf = info;
    return true;
}

void Reader::close()
{
    in.reset();
    inf = Info {};
}

bool Reader::read (uint64_t start, int n, const std::vector<int>& tracks, float* const* out)
{
    if (in == nullptr || n <= 0) return false;
    for (size_t k = 0; k < tracks.size(); ++k) std::fill (out[k], out[k] + n, 0.0f);
    if (start >= inf.frames) return true;
    const int have = static_cast<int> (std::min<uint64_t> (static_cast<uint64_t> (n), inf.frames - start));
    raw.resize (static_cast<size_t> (have) * static_cast<size_t> (inf.blockAlign));
    in->clear();
    in->seekg (static_cast<std::streamoff> (inf.dataOffset + start * static_cast<uint64_t> (inf.blockAlign)));
    if (! in->read (reinterpret_cast<char*> (raw.data()), static_cast<std::streamsize> (raw.size()))) return false;
    const int bytes = inf.bits / 8;
    for (size_t k = 0; k < tracks.size(); ++k)
    {
        const int t = tracks[k];
        if (t < 0 || t >= inf.channels) continue;
        float* o = out[k];
        const unsigned char* p = raw.data() + t * bytes;
        for (int i = 0; i < have; ++i, p += inf.blockAlign)
        {
            float v = 0.0f;
            if (inf.isFloat)
            {
                if (bytes == 4) { uint32_t u = le32 (p); std::memcpy (&v, &u, 4); }
                else { uint64_t u = le64 (p); double d; std::memcpy (&d, &u, 8); v = static_cast<float> (d); }
            }
            else if (bytes == 2) v = static_cast<float> (static_cast<int16_t> (le16 (p))) / 32768.0f;
            else if (bytes == 3)
            {
                int32_t s = static_cast<int32_t> (static_cast<uint32_t> (p[0]) << 8 | static_cast<uint32_t> (p[1]) << 16 | static_cast<uint32_t> (p[2]) << 24);
                v = static_cast<float> (s >> 8) / 8388608.0f;
            }
            else v = static_cast<float> (static_cast<double> (static_cast<int32_t> (le32 (p))) / 2147483648.0);
            o[i] = v;
        }
    }
    return true;
}

bool write (const std::string& path, double fs, const std::vector<std::vector<float>>& ch, const std::string& axml,
            const std::vector<ChnaEntry>& chna, const WriteOptions& o, std::string& error)
{
    if (ch.empty() || fs < 8000.0 || (o.bits != 16 && o.bits != 24 && o.bits != 32)) { error = "Błędne dane do zapisu."; return false; }
    const auto frames = static_cast<uint64_t> (ch[0].size());
    for (const auto& c : ch) if (c.size() != frames) { error = "Ścieżki o różnej długości."; return false; }
    const int nch = static_cast<int> (ch.size()), bytes = o.bits / 8, align = nch * bytes;
    const uint64_t dataBytes = frames * static_cast<uint64_t> (align);
    std::ofstream f (fsPath (path), std::ios::binary | std::ios::trunc);
    if (! f.good()) { error = "Nie można zapisać pliku."; return false; }
    std::string head;
    // chunks before data: ds64 / JUNK, fmt, chna, axml
    std::string fmt;
    put16 (fmt, o.bits == 32 ? 3u : 1u);
    put16 (fmt, static_cast<uint32_t> (nch));
    put32 (fmt, static_cast<uint32_t> (std::lround (fs)));
    put32 (fmt, static_cast<uint32_t> (std::lround (fs)) * static_cast<uint32_t> (align));
    put16 (fmt, static_cast<uint32_t> (align));
    put16 (fmt, static_cast<uint32_t> (o.bits));
    std::string chnaBody;
    put16 (chnaBody, static_cast<uint32_t> (nch));
    put16 (chnaBody, static_cast<uint32_t> (chna.size()));
    for (const auto& c : chna)
    {
        put16 (chnaBody, static_cast<uint32_t> (c.track));
        putField (chnaBody, c.trackUid, 12);
        putField (chnaBody, c.trackFormat, 14);
        putField (chnaBody, c.packFormat, 11);
        chnaBody += '\0';
    }
    std::string ax = axml;
    if (ax.size() & 1) ax += '\0';
    const bool big = o.bw64 || dataBytes + 4096 + ax.size() > 0xFFFFFFF0ull;
    std::string chunks;
    auto chunk = [&chunks] (const char* id, const std::string& body, uint32_t sizeField)
    {
        chunks.append (id, 4);
        put32 (chunks, sizeField);
        chunks += body;
        if (body.size() & 1) chunks += '\0';
    };
    chunk ("fmt ", fmt, static_cast<uint32_t> (fmt.size()));
    if (! chna.empty()) chunk ("chna", chnaBody, static_cast<uint32_t> (chnaBody.size()));
    if (! ax.empty()) chunk ("axml", ax, static_cast<uint32_t> (ax.size()));
    const uint64_t riffSize = 4 + (8 + 28) + chunks.size() + 8 + dataBytes + (dataBytes & 1);
    head.append (big ? "BW64" : "RIFF", 4);
    put32 (head, big ? 0xFFFFFFFFu : static_cast<uint32_t> (riffSize));
    head.append ("WAVE", 4);
    std::string ds;
    put64 (ds, riffSize);
    put64 (ds, dataBytes);
    put64 (ds, frames);
    put32 (ds, 0);
    head.append (big ? "ds64" : "JUNK", 4);
    put32 (head, 28);
    head += big ? ds : std::string (28, '\0');
    head += chunks;
    head.append ("data", 4);
    put32 (head, big ? 0xFFFFFFFFu : static_cast<uint32_t> (dataBytes));
    f.write (head.data(), static_cast<std::streamsize> (head.size()));
    std::vector<char> buf;
    const uint64_t step = 4096;
    for (uint64_t s0 = 0; s0 < frames; s0 += step)
    {
        const auto n = static_cast<size_t> (std::min (step, frames - s0));
        buf.assign (n * static_cast<size_t> (align), 0);
        char* p = buf.data();
        for (size_t i = 0; i < n; ++i)
            for (int c = 0; c < nch; ++c)
            {
                const double v = std::clamp (static_cast<double> (ch[static_cast<size_t> (c)][s0 + i]), -1.0, 1.0);
                if (o.bits == 32) { float fv = static_cast<float> (v); std::memcpy (p, &fv, 4); p += 4; }
                else if (o.bits == 24)
                {
                    const auto s = static_cast<int32_t> (std::clamp (std::lround (v * 8388608.0), -8388608L, 8388607L));
                    *p++ = static_cast<char> (s & 0xFF); *p++ = static_cast<char> ((s >> 8) & 0xFF); *p++ = static_cast<char> ((s >> 16) & 0xFF);
                }
                else
                {
                    const auto s = static_cast<int32_t> (std::clamp (std::lround (v * 32768.0), -32768L, 32767L));
                    *p++ = static_cast<char> (s & 0xFF); *p++ = static_cast<char> ((s >> 8) & 0xFF);
                }
            }
        f.write (buf.data(), static_cast<std::streamsize> (buf.size()));
    }
    if (dataBytes & 1) f.put ('\0');
    if (! f.good()) { error = "Błąd zapisu pliku."; return false; }
    return true;
}

} // namespace mateo::bw64
