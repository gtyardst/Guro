#include <cstdlib>
#include <format>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include "password.hpp"

namespace
{
    constexpr int ITERATIONS = 100'000;
    constexpr int SALT_SIZE = 16, KEY_SIZE = 32;
    const std::string PREFIX = "pbkdf2$";

    std::string to_hex(const unsigned char *data, int size)
    {
        std::string out;
        for (int i = 0; i < size; ++i) out += std::format("{:02x}", data[i]);
        return out;
    }

    bool is_hex(const std::string &text)
    {
        return !text.empty() && text.find_first_not_of("0123456789abcdef") == std::string::npos;
    }

    struct parts { int iterations{}; std::string salt{}, key{}; };

    bool parse(const std::string &stored, parts &out)
    {
        if (!stored.starts_with(PREFIX)) return false;
        const std::size_t first = stored.find('$', PREFIX.size());
        if (first == std::string::npos) return false;
        const std::size_t second = stored.find('$', first + 1);
        if (second == std::string::npos) return false;

        out.iterations = std::atoi(stored.substr(PREFIX.size(), first - PREFIX.size()).c_str());
        const std::string salt_hex = stored.substr(first + 1, second - first - 1);
        out.key = stored.substr(second + 1);
        if (out.iterations <= 0 || out.iterations > 10'000'000) return false;
        if (salt_hex.size() != SALT_SIZE * 2 || !is_hex(salt_hex)) return false;
        if (out.key.size() != KEY_SIZE * 2 || !is_hex(out.key)) return false;

        out.salt.clear();
        for (std::size_t i = 0; i < salt_hex.size(); i += 2)
            out.salt += static_cast<char>(std::strtol(salt_hex.substr(i, 2).c_str(), nullptr, 16));
        return true;
    }

    std::string derive(const std::string &plain, const std::string &salt, int iterations)
    {
        unsigned char key[KEY_SIZE]{};
        if (PKCS5_PBKDF2_HMAC(plain.data(), static_cast<int>(plain.size()),
                reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
                iterations, EVP_sha256(), KEY_SIZE, key) != 1) return {};
        return to_hex(key, KEY_SIZE);
    }
}

std::string password::hash(const std::string &plain)
{
    unsigned char salt[SALT_SIZE]{};
    if (RAND_bytes(salt, SALT_SIZE) != 1) return {};

    const std::string key = derive(plain, std::string(reinterpret_cast<const char*>(salt), SALT_SIZE), ITERATIONS);
    if (key.empty()) return {};
    return std::format("{}{}${}${}", PREFIX, ITERATIONS, to_hex(salt, SALT_SIZE), key);
}

bool password::is_hash(const std::string &stored)
{
    parts p{};
    return parse(stored, p);
}

bool password::verify(const std::string &plain, const std::string &stored)
{
    if (plain.empty() || stored.empty()) return false;

    parts p{};
    if (!parse(stored, p)) return plain == stored; // @note akun lama, belum di-hash

    const std::string key = derive(plain, p.salt, p.iterations);
    return key.size() == p.key.size() && CRYPTO_memcmp(key.data(), p.key.data(), key.size()) == 0;
}
