#pragma once

#include <string>

/* password disimpan sebagai pbkdf2$<iterasi>$<salt>$<hash>, bukan teks asli */
namespace password
{
    extern std::string hash(const std::string &plain); // @note kosong kalau OpenSSL gagal
    extern bool is_hash(const std::string &stored);
    extern bool verify(const std::string &plain, const std::string &stored); // @note juga menerima password lama (teks asli)
}
