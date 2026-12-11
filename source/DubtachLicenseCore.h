// DubtachLicenseCore.h - checks a Dubtach DSP license code, offline, with the PUBLIC key only.
//
// Plain C++17, no other libraries (not even JUCE), so it works in any plugin and can be unit-tested anywhere.
// Code format:  <PREFIX><VERSION>|<base64 payload>|<base64 signature>
//   payload   = PRODUCTID|VERSION|TYPE|licensee
//   signature = RSA PKCS#1 v1.5 with SHA-256 over the payload bytes
// See PLUGIN_LICENSING.md. Test it against test_vectors.json before shipping (see test_core.cpp).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dubtach
{

// ---------------------------------------------------------------------------------------------------------------
// Public types
// ---------------------------------------------------------------------------------------------------------------
enum class LicenseStatus
{
    Valid,
    NotACode,          // not three parts separated by |
    Damaged,           // not valid base64 / unreadable
    BadSignature,      // wrong key, or the code was edited
    UnreadableContents,// signed, but the inside is not in the expected format
    WrongProduct,      // genuine code, but for another plugin
    WrongVersion,      // genuine code, but another license version
    WrongType,         // genuine code, but another license type
    BadKey             // the public key built into the plugin is unusable (a programming error)
};

struct LicenseInfo
{
    std::string product;   // e.g. HOMEVERB
    int         version = 0;
    std::string type;      // e.g. FULL
    std::string licensee;  // the member's email, shown in the plugin ("Licensed to ...")
};

struct LicenseCheck
{
    LicenseStatus status = LicenseStatus::NotACode;
    LicenseInfo   info;    // filled in whenever the signature was valid
    bool valid() const { return status == LicenseStatus::Valid; }
};

struct Expected
{
    std::string product;          // this plugin's own product ID. REQUIRED: this is what stops one plugin's code unlocking another
    int         version = 1;
    std::string type    = "FULL";
    std::string head;             // optional: the exact text before the first "|" (e.g. "HD2"). Empty = don't check the letters
};

// A short, plain-language message for each status, ready to show in the Activate window.
inline const char* describe (LicenseStatus s)
{
    switch (s)
    {
        case LicenseStatus::Valid:              return "License activated.";
        case LicenseStatus::NotACode:           return "That doesn't look like a license code. Please copy the whole code from My Studio.";
        case LicenseStatus::Damaged:            return "The code looks damaged. Please copy it again.";
        case LicenseStatus::BadSignature:       return "This code isn't valid. Please check it was copied exactly.";
        case LicenseStatus::UnreadableContents: return "This code isn't valid for this version of the plugin.";
        case LicenseStatus::WrongProduct:       return "This code is for a different plugin.";
        case LicenseStatus::WrongVersion:       return "This code is for a different version of the plugin.";
        case LicenseStatus::WrongType:          return "This code is for a different kind of license.";
        case LicenseStatus::BadKey:             return "The plugin's license key is not set up correctly.";
    }
    return "";
}

namespace detail
{
    using Limbs = std::vector<uint32_t>; // little-endian 32-bit limbs, no leading (high) zero limbs

    // ---- SHA-256 -------------------------------------------------------------------------------------------
    inline void sha256 (const uint8_t* data, size_t len, uint8_t out[32])
    {
        static const uint32_t K[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
            0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
            0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
            0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
        uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
        std::vector<uint8_t> msg (data, data + len);
        msg.push_back (0x80);
        while (msg.size() % 64 != 56) msg.push_back (0);
        const uint64_t bits = (uint64_t) len * 8;
        for (int i = 7; i >= 0; --i) msg.push_back ((uint8_t) (bits >> (8 * i)));
        auto rotr = [] (uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
        for (size_t off = 0; off < msg.size(); off += 64)
        {
            uint32_t w[64];
            for (size_t i = 0; i < 16; ++i)
                w[i] = ((uint32_t) msg[off + 4 * i] << 24) | ((uint32_t) msg[off + 4 * i + 1] << 16) | ((uint32_t) msg[off + 4 * i + 2] << 8) | (uint32_t) msg[off + 4 * i + 3];
            for (int i = 16; i < 64; ++i)
            {
                const uint32_t s0 = rotr (w[i - 15], 7) ^ rotr (w[i - 15], 18) ^ (w[i - 15] >> 3);
                const uint32_t s1 = rotr (w[i - 2], 17) ^ rotr (w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i)
            {
                const uint32_t S1 = rotr (e, 6) ^ rotr (e, 11) ^ rotr (e, 25), ch = (e & f) ^ (~e & g);
                const uint32_t t1 = hh + S1 + ch + K[i] + w[i];
                const uint32_t S0 = rotr (a, 2) ^ rotr (a, 13) ^ rotr (a, 22), maj = (a & b) ^ (a & c) ^ (b & c);
                const uint32_t t2 = S0 + maj;
                hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
        for (int i = 0; i < 8; ++i) for (int j = 0; j < 4; ++j) out[4 * i + j] = (uint8_t) (h[i] >> (24 - 8 * j));
    }

    // ---- Base64 (strict) -----------------------------------------------------------------------------------
    inline bool base64Decode (const std::string& in, std::vector<uint8_t>& out)
    {
        out.clear();
        if (in.empty() || in.size() % 4 != 0) return false;
        auto val = [] (char c) -> int {
            if (c >= 'A' && c <= 'Z') return c - 'A';
            if (c >= 'a' && c <= 'z') return c - 'a' + 26;
            if (c >= '0' && c <= '9') return c - '0' + 52;
            if (c == '+') return 62;
            if (c == '/') return 63;
            return -1; };
        for (size_t i = 0; i < in.size(); i += 4)
        {
            int v[4]; int pad = 0;
            for (size_t j = 0; j < 4; ++j)
            {
                const char c = in[i + j];
                if (c == '=') { if (i + 4 != in.size() || j < 2) return false; v[j] = 0; ++pad; }
                else { if (pad) return false; v[j] = val (c); if (v[j] < 0) return false; }
            }
            const uint32_t n = ((uint32_t) v[0] << 18) | ((uint32_t) v[1] << 12) | ((uint32_t) v[2] << 6) | (uint32_t) v[3];
            out.push_back ((uint8_t) (n >> 16));
            if (pad < 2) out.push_back ((uint8_t) (n >> 8));
            if (pad < 1) out.push_back ((uint8_t) n);
        }
        return true;
    }

    // ---- Big numbers (just enough for RSA verification) ---------------------------------------------------
    inline void trim (Limbs& a) { while (! a.empty() && a.back() == 0) a.pop_back(); }

    inline Limbs fromBytesBE (const uint8_t* p, size_t n)
    {
        Limbs r ((n + 3) / 4, 0);
        for (size_t i = 0; i < n; ++i) r[i / 4] |= (uint32_t) p[n - 1 - i] << (8 * (i % 4));
        trim (r);
        return r;
    }

    inline std::vector<uint8_t> toBytesBE (const Limbs& a, size_t len)
    {
        std::vector<uint8_t> out (len, 0);
        for (size_t i = 0; i < len; ++i)
        {
            const size_t limb = i / 4;
            if (limb < a.size()) out[len - 1 - i] = (uint8_t) (a[limb] >> (8 * (i % 4)));
        }
        return out;
    }

    inline int cmp (const Limbs& a, const Limbs& b)
    {
        if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
        for (size_t i = a.size(); i-- > 0;) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
        return 0;
    }

    inline void subInPlace (Limbs& a, const Limbs& b) // requires a >= b
    {
        int64_t borrow = 0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            int64_t cur = (int64_t) a[i] - (int64_t) (i < b.size() ? b[i] : 0) - borrow;
            if (cur < 0) { cur += (int64_t) 1 << 32; borrow = 1; } else borrow = 0;
            a[i] = (uint32_t) cur;
        }
        trim (a);
    }

    inline void shiftLeftAddBit (Limbs& r, uint32_t bit)
    {
        uint32_t carry = bit;
        for (auto& limb : r) { const uint32_t next = limb >> 31; limb = (limb << 1) | carry; carry = next; }
        if (carry) r.push_back (carry);
    }

    inline Limbs mul (const Limbs& a, const Limbs& b)
    {
        Limbs r (a.size() + b.size(), 0);
        for (size_t i = 0; i < a.size(); ++i)
        {
            uint64_t carry = 0;
            for (size_t j = 0; j < b.size(); ++j)
            {
                const uint64_t cur = (uint64_t) r[i + j] + (uint64_t) a[i] * b[j] + carry;
                r[i + j] = (uint32_t) cur; carry = cur >> 32;
            }
            r[i + b.size()] += (uint32_t) carry;
        }
        trim (r);
        return r;
    }

    inline Limbs mulmod (const Limbs& a, const Limbs& b, const Limbs& n) // simple and plenty fast for one signature check
    {
        const Limbs p = mul (a, b);
        Limbs r;
        for (size_t i = p.size(); i-- > 0;)
            for (int bit = 31; bit >= 0; --bit)
            {
                if (r.empty() && ((p[i] >> bit) & 1u) == 0) continue;
                shiftLeftAddBit (r, (p[i] >> bit) & 1u);
                if (cmp (r, n) >= 0) subInPlace (r, n);
            }
        return r;
    }

    inline Limbs modexp (const Limbs& base, uint64_t e, const Limbs& n)
    {
        Limbs result { 1 };
        int top = 63; while (top >= 0 && ((e >> top) & 1u) == 0) --top;
        for (int i = top; i >= 0; --i)
        {
            result = mulmod (result, result, n);
            if ((e >> i) & 1u) result = mulmod (result, base, n);
        }
        return result;
    }

    inline int hexVal (char c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; if (c >= 'A' && c <= 'F') return c - 'A' + 10; return -1; }

    inline bool hexToBytes (const std::string& hex, std::vector<uint8_t>& out)
    {
        std::string h = hex; if (h.size() % 2) h.insert (h.begin(), '0');
        out.clear();
        for (size_t i = 0; i < h.size(); i += 2) { const int a = hexVal (h[i]), b = hexVal (h[i + 1]); if (a < 0 || b < 0) return false; out.push_back ((uint8_t) (a * 16 + b)); }
        return ! h.empty();
    }
} // namespace detail

// ---------------------------------------------------------------------------------------------------------------
// The public key, in the form the website's key script prints and JUCE's RSAKey uses: "<exponent hex>,<modulus hex>"
// ---------------------------------------------------------------------------------------------------------------
class PublicKey
{
public:
    PublicKey() = default;
    explicit PublicKey (const std::string& juceStyleKey) { valid_ = parse (juceStyleKey); }

    bool isValid() const { return valid_; }

private:
    friend LicenseCheck verifyLicense (const std::string&, const PublicKey&, const Expected&);

    bool parse (const std::string& s)
    {
        const auto comma = s.find (',');
        if (comma == std::string::npos) return false;
        std::string e = s.substr (0, comma), m = s.substr (comma + 1);
        auto strip = [] (std::string& x) { x.erase (std::remove_if (x.begin(), x.end(), [] (unsigned char c) { return std::isspace (c) != 0; }), x.end()); };
        strip (e); strip (m);
        if (e.empty() || e.size() > 16 || m.empty()) return false;
        exponent_ = 0;
        for (char c : e) { const int v = detail::hexVal (c); if (v < 0) return false; exponent_ = (exponent_ << 4) | (uint64_t) v; }
        std::vector<uint8_t> bytes;
        if (! detail::hexToBytes (m, bytes)) return false;
        size_t skip = 0; while (skip < bytes.size() && bytes[skip] == 0) ++skip;
        bytes.erase (bytes.begin(), bytes.begin() + (long) skip);
        modulusBytes_ = bytes.size();
        modulus_ = detail::fromBytesBE (bytes.data(), bytes.size());
        // Sanity: a real RSA key is at least 1024 bits, odd, with a sensible public exponent.
        return modulusBytes_ >= 128 && ! modulus_.empty() && (modulus_[0] & 1u) && exponent_ >= 3;
    }

    detail::Limbs modulus_;
    size_t        modulusBytes_ = 0;
    uint64_t      exponent_ = 0;
    bool          valid_ = false;
};

// ---------------------------------------------------------------------------------------------------------------
// The check. `expected.product` must be this plugin's own product ID.
// ---------------------------------------------------------------------------------------------------------------
inline LicenseCheck verifyLicense (const std::string& rawCode, const PublicKey& key, const Expected& expected)
{
    LicenseCheck result;
    if (! key.isValid() || expected.product.empty()) { result.status = LicenseStatus::BadKey; return result; }

    // Trim whitespace/newlines that come along when a code is pasted.
    size_t b = 0, e = rawCode.size();
    while (b < e && std::isspace ((unsigned char) rawCode[b])) ++b;
    while (e > b && std::isspace ((unsigned char) rawCode[e - 1])) --e;
    const std::string code = rawCode.substr (b, e - b);

    // 1. Three parts separated by |
    const auto p1 = code.find ('|');
    const auto p2 = p1 == std::string::npos ? std::string::npos : code.find ('|', p1 + 1);
    if (p1 == std::string::npos || p2 == std::string::npos || code.find ('|', p2 + 1) != std::string::npos) { result.status = LicenseStatus::NotACode; return result; }
    const std::string head = code.substr (0, p1), payloadB64 = code.substr (p1 + 1, p2 - p1 - 1), sigB64 = code.substr (p2 + 1);

    // 2. Base64
    std::vector<uint8_t> payload, signature;
    if (! detail::base64Decode (payloadB64, payload) || ! detail::base64Decode (sigB64, signature)) { result.status = LicenseStatus::Damaged; return result; }

    // 3. Signature: signature^e mod n must equal 00 01 FF..FF 00 <SHA-256 DigestInfo> <hash of payload>
    const size_t k = key.modulusBytes_;
    if (signature.size() != k) { result.status = LicenseStatus::BadSignature; return result; }
    const detail::Limbs sig = detail::fromBytesBE (signature.data(), signature.size());
    if (detail::cmp (sig, key.modulus_) >= 0) { result.status = LicenseStatus::BadSignature; return result; }
    const std::vector<uint8_t> recovered = detail::toBytesBE (detail::modexp (sig, key.exponent_, key.modulus_), k);

    static const uint8_t digestInfo[19] = { 0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20 };
    uint8_t hash[32]; detail::sha256 (payload.data(), payload.size(), hash);
    std::vector<uint8_t> want (k, 0xff);
    want[0] = 0x00; want[1] = 0x01;
    const size_t tail = sizeof (digestInfo) + 32;
    want[k - tail - 1] = 0x00;
    std::memcpy (&want[k - tail], digestInfo, sizeof (digestInfo));
    std::memcpy (&want[k - 32], hash, 32);
    unsigned diff = 0; for (size_t i = 0; i < k; ++i) diff |= (unsigned) (recovered[i] ^ want[i]);
    if (diff != 0) { result.status = LicenseStatus::BadSignature; return result; }

    // 4. Payload: PRODUCT|VERSION|TYPE|licensee   (the licensee may contain anything, so split into at most 4)
    const std::string text (payload.begin(), payload.end());
    const auto q1 = text.find ('|');
    const auto q2 = q1 == std::string::npos ? std::string::npos : text.find ('|', q1 + 1);
    const auto q3 = q2 == std::string::npos ? std::string::npos : text.find ('|', q2 + 1);
    if (q3 == std::string::npos) { result.status = LicenseStatus::UnreadableContents; return result; }
    result.info.product  = text.substr (0, q1);
    const std::string ver = text.substr (q1 + 1, q2 - q1 - 1);
    result.info.type     = text.substr (q2 + 1, q3 - q2 - 1);
    result.info.licensee = text.substr (q3 + 1);
    if (ver.empty() || ver.size() > 3 || ! std::all_of (ver.begin(), ver.end(), [] (unsigned char c) { return std::isdigit (c) != 0; })) { result.status = LicenseStatus::UnreadableContents; return result; }
    result.info.version = std::atoi (ver.c_str());
    if (result.info.version < 1) { result.status = LicenseStatus::UnreadableContents; return result; }

    // 5. It's a genuine code. Is it for THIS plugin?
    if (result.info.product != expected.product)  { result.status = LicenseStatus::WrongProduct; return result; }
    if (result.info.version != expected.version)  { result.status = LicenseStatus::WrongVersion; return result; }
    if (result.info.type    != expected.type)     { result.status = LicenseStatus::WrongType;    return result; }
    const std::string verText = std::to_string (result.info.version);
    if (head.size() < verText.size() || head.compare (head.size() - verText.size(), verText.size(), verText) != 0) { result.status = LicenseStatus::UnreadableContents; return result; }

    // Optional strict check of the code's first part. Done last so the more helpful messages above win
    // (for example an old version-1 code says "different version", not "not a code").
    if (! expected.head.empty() && head != expected.head) { result.status = LicenseStatus::NotACode; return result; }

    result.status = LicenseStatus::Valid;
    return result;
}

} // namespace dubtach
