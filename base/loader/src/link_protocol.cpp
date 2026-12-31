#include "ol_loader/link_protocol.hpp"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>

#include <stdlib.h>

namespace ol::loader::link {

namespace {

class Sip {
  public:
    explicit Sip(const Key &key)
        : a_(key.first ^ 0x736f6d6570736575ULL), b_(key.second ^ 0x646f72616e646f6dULL),
          c_(key.first ^ 0x6c7967656e657261ULL), d_(key.second ^ 0x7465646279746573ULL) {}

    void add(uint64_t word) {
        d_ ^= word;
        mix(2);
        a_ ^= word;
    }

    uint64_t finish() {
        c_ ^= 0xff;
        mix(4);
        return a_ ^ b_ ^ c_ ^ d_;
    }

  private:
    void mix(int rounds) {
        for (int i = 0; i < rounds; i++) {
            a_ += b_;
            c_ += d_;
            b_ = std::rotl(b_, 13) ^ a_;
            d_ = std::rotl(d_, 16) ^ c_;
            a_ = std::rotl(a_, 32);
            c_ += b_;
            a_ += d_;
            b_ = std::rotl(b_, 17) ^ c_;
            d_ = std::rotl(d_, 21) ^ a_;
            c_ = std::rotl(c_, 32);
        }
    }

    uint64_t a_;
    uint64_t b_;
    uint64_t c_;
    uint64_t d_;
};

/* Two more numbers from a key, for something of its own. */
Key derive(const Key &key, std::string_view purpose, std::span<const uint8_t> bytes) {
    std::vector<uint8_t> text(1);
    text.insert(text.end(), purpose.begin(), purpose.end());
    text.insert(text.end(), bytes.begin(), bytes.end());
    Key made;
    made.first = sipHash(key, text);
    text[0] = 1;
    made.second = sipHash(key, text);
    return made;
}

} // namespace

uint64_t sipHash(const Key &key, std::span<const uint8_t> bytes) {
    Sip sip(key);
    const size_t length = bytes.size();
    while (bytes.size() >= sizeof(uint64_t)) {
        uint64_t word = 0;
        std::memcpy(&word, bytes.data(), sizeof word);
        sip.add(word);
        bytes = bytes.subspan(sizeof word);
    }
    uint64_t last = static_cast<uint64_t>(length) << 56U;
    for (size_t i = 0; i < bytes.size(); i++) {
        last |= static_cast<uint64_t>(bytes[i]) << (8 * i);
    }
    sip.add(last);
    return sip.finish();
}

std::string makeCode() {
    static_assert(codeLetters.size() == 32);
    std::string code(codeLength, ' ');
    std::ranges::generate(code, [] { return codeLetters[arc4random() % codeLetters.size()]; });
    return code;
}

std::optional<std::string> readCode(std::string_view typed) {
    std::string code;
    for (const char letter : typed) {
        if (letter == ' ' || letter == '-') {
            continue;
        }
        const char big = letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
        if (codeLetters.find(big) == std::string_view::npos) {
            return std::nullopt;
        }
        code.push_back(big);
    }
    return code.size() == codeLength ? std::optional(code) : std::nullopt;
}

Key keyOf(std::string_view code) {
    return derive({}, "leonida-duo code", {reinterpret_cast<const uint8_t *>(code.data()), code.size()});
}

Key keyOf(const Key &code, uint64_t guest, uint64_t host) {
    const std::array<uint64_t, 2> numbers = {guest, host};
    return derive(code, "leonida-duo session", {reinterpret_cast<const uint8_t *>(numbers.data()), sizeof numbers});
}

std::vector<uint8_t> write(const Key &key, Header header, std::span<const uint8_t> content) {
    content = content.first(std::min(content.size(), mostContent));
    header.size = static_cast<uint16_t>(content.size());
    std::vector<uint8_t> bytes(sizeof header + content.size() + sizeof(uint64_t));
    std::memcpy(bytes.data(), &header, sizeof header);
    std::ranges::copy(content, bytes.begin() + sizeof header);
    const size_t signedSize = sizeof header + content.size();
    const uint64_t signature = sipHash(key, std::span(bytes).first(signedSize));
    std::memcpy(bytes.data() + signedSize, &signature, sizeof signature);
    return bytes;
}

std::optional<Header> peek(std::span<const uint8_t> bytes) {
    Header header;
    if (bytes.size() < sizeof header + sizeof(uint64_t)) {
        return std::nullopt;
    }
    std::memcpy(&header, bytes.data(), sizeof header);
    const bool isRight = header.magic == magic && header.size <= mostContent &&
                         bytes.size() == sizeof header + header.size + sizeof(uint64_t);
    return isRight ? std::optional(header) : std::nullopt;
}

std::optional<Packet> read(const Key &key, std::span<const uint8_t> bytes) {
    const std::optional<Header> header = peek(bytes);
    if (!header) {
        return std::nullopt;
    }
    const size_t signedSize = sizeof *header + header->size;
    uint64_t signature = 0;
    std::memcpy(&signature, bytes.data() + signedSize, sizeof signature);
    if (signature != sipHash(key, bytes.first(signedSize))) {
        return std::nullopt;
    }
    return Packet{.header = *header, .content = bytes.subspan(sizeof *header, header->size)};
}

} // namespace ol::loader::link
