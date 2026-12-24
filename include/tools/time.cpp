#include "pch.hpp"

#include <ctime>

#include "time.hpp"

u_int ticks()
{
    return static_cast<u_int>(std::time(nullptr)); // @note waktu asli (detik), tetap benar setelah restart
}
