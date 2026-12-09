// test_otter_utf8.cpp - the slimmed utf8proc (src/otter/utf8proc_lite.cpp) that the vendored OtterUI runtime decodes / encodes its strings with.
// The lite file is a verbatim extract of utf8proc 1.1.5's iterate / encode_char; this checks them against an independent UTF-8 coder over the
// whole Unicode range, on the malformed forms, and through the runtime's own string class.  Returns 0 when everything holds.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "Common/UTF8String.h"
#include "utf8proc/utf8proc.h"

namespace {
int failures = 0;
#define CHECK(c)                                                           \
    do {                                                                   \
        if (!(c)) {                                                        \
            if (++failures <= 20) std::printf("FAIL line %d: %s\n", __LINE__, #c); \
        }                                                                  \
    } while (0)

// RFC 3629, written independently of utf8proc
std::vector<uint8_t> refEncode(uint32_t cp) {
    std::vector<uint8_t> b;
    if (cp < 0x80) b = {static_cast<uint8_t>(cp)};
    else if (cp < 0x800) b = {static_cast<uint8_t>(0xC0 | (cp >> 6)), static_cast<uint8_t>(0x80 | (cp & 0x3F))};
    else if (cp < 0x10000)
        b = {static_cast<uint8_t>(0xE0 | (cp >> 12)), static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F)), static_cast<uint8_t>(0x80 | (cp & 0x3F))};
    else
        b = {static_cast<uint8_t>(0xF0 | (cp >> 18)), static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3F)), static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F)),
             static_cast<uint8_t>(0x80 | (cp & 0x3F))};
    return b;
}

bool bad(const std::vector<uint8_t>& s) {
    int32_t cp = 0;
    return utf8proc_iterate(s.data(), static_cast<ssize_t>(s.size()), &cp) < 0;
}
}  // namespace

int main() {
    // every code point utf8proc considers valid: it encodes like RFC 3629 and decodes back, with a known and with an unknown length
    long valid = 0;
    for (uint32_t cp = 0; cp < 0x110000; ++cp) {
        const bool ok = utf8proc_codepoint_valid(static_cast<int32_t>(cp));
        const bool expectOk = !((cp >= 0xD800 && cp < 0xE000) || (cp >= 0xFDD0 && cp < 0xFDF0) || (cp & 0xFFFF) >= 0xFFFE);
        CHECK(ok == expectOk);
        if (!ok) continue;
        ++valid;
        const std::vector<uint8_t> ref = refEncode(cp);
        uint8_t buf[8] = {0};
        CHECK(utf8proc_encode_char(static_cast<int32_t>(cp), buf) == static_cast<ssize_t>(ref.size()));
        CHECK(std::vector<uint8_t>(buf, buf + ref.size()) == ref);
        CHECK(utf8proc_encode_char(static_cast<int32_t>(cp), nullptr) == static_cast<ssize_t>(ref.size()));   // size query
        int32_t back = -2;
        CHECK(utf8proc_iterate(ref.data(), static_cast<ssize_t>(ref.size()), &back) == static_cast<ssize_t>(ref.size()) && back == static_cast<int32_t>(cp));
        uint8_t zt[8] = {0};   // NUL-terminated, length -1 (how UTF8String.cpp calls it)
        for (size_t i = 0; i < ref.size(); ++i) zt[i] = ref[i];
        back = -2;
        CHECK(utf8proc_iterate(zt, -1, &back) == static_cast<ssize_t>(ref.size()) && back == static_cast<int32_t>(cp));
    }
    CHECK(valid == 0x110000 - 2048 - 32 - 34);   // surrogates, FDD0..FDEF, and U+xxFFFE / U+xxFFFF of the 17 planes

    // malformed input is refused
    CHECK(bad({0x80}));                    // lone continuation byte
    CHECK(bad({0xC0, 0x80}));              // overlong NUL
    CHECK(bad({0xC1, 0xBF}));              // overlong
    CHECK(bad({0xE0, 0x80, 0x80}));        // overlong
    CHECK(bad({0xE0, 0x9F, 0xBF}));        // overlong
    CHECK(bad({0xF0, 0x80, 0x80, 0x80}));  // overlong
    CHECK(bad({0xED, 0xA0, 0x80}));        // surrogate D800
    CHECK(bad({0xF4, 0x90, 0x80, 0x80}));  // past U+10FFFF
    CHECK(bad({0xF8, 0x88, 0x80, 0x80}));  // 5-byte lead
    CHECK(bad({0xC3}));                    // truncated (length known)
    CHECK(bad({0xE2, 0x82}));              // truncated
    CHECK(bad({0xE2, 0x41, 0x41}));        // broken continuation
    CHECK(bad({0xEF, 0xBF, 0xBF}));        // U+FFFF
    {
        int32_t cp = 5;
        CHECK(utf8proc_iterate(reinterpret_cast<const uint8_t*>(""), 0, &cp) == 0 && cp == -1);   // empty
    }

    // the runtime's own string class: UTF-8 in, code points out, and back
    {
        const char* text = "Skull\xC3\xA9 \xE3\x82\xB9\xE3\x82\xAB \xF0\x9F\x92\x80 {lp}";
        Otter::UTF8String s(text);
        Otter::Array<uint32> cps;
        CHECK(s.GetUnicodeChars(cps));
        const std::vector<uint32_t> want = {'S', 'k', 'u', 'l', 'l', 0xE9, ' ', 0x30B9, 0x30AB, ' ', 0x1F480, ' ', '{', 'l', 'p', '}'};
        CHECK(cps.size() >= want.size());
        for (size_t i = 0; i < want.size() && i < cps.size(); ++i) CHECK(cps[static_cast<unsigned>(i)] == want[i]);
        std::string back;   // and back through utf8proc_encode_char
        for (size_t i = 0; i < want.size() && i < cps.size(); ++i) {
            uint8_t b[4];
            const ssize_t n = utf8proc_encode_char(static_cast<int32_t>(cps[static_cast<unsigned>(i)]), b);
            back.append(reinterpret_cast<const char*>(b), static_cast<size_t>(n));
        }
        CHECK(back == text);
    }

    if (failures) {
        std::printf("otter utf8: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("otter utf8: ok (%ld valid code points round-tripped)\n", valid);
    return 0;
}
