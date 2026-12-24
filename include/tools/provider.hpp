#pragma once

/* waktu tunggu provider (ATM, ayam, sapi, dll), disimpan di tabel provider_time */
namespace provider
{
    extern void load(); // @note panggil setelah database tersambung
    extern bool ready(const std::string &world, int tile, int item_tick);
    extern u_int time_passed(const std::string &world, int tile, int item_tick); // @note untuk timer di client
    extern void restart(const std::string &world, int tile);
    extern void erase(const std::string &world, int tile);
    extern void clear_world(const std::string &world);
    extern void swap_world(const std::string &a, const std::string &b);
}
