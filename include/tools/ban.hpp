#pragma once

namespace ban
{
    extern std::string ip_of(const ENetPeer *peer);

    extern void load_ips(); // @note panggil setelah database tersambung
    extern bool is_ip_banned(const std::string &ip);
    extern void add_ip(const std::string &ip);
    extern bool remove_ip(const std::string &ip);

    extern void add_world(const std::string &world, int user_id); // @note 1 jam, hilang kalau server restart
    extern void clear_world(const std::string &world);
    extern bool is_world_banned(const std::string &world, int user_id);
}
