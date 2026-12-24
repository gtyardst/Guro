#include "pch.hpp"

#include <map>
#include <unordered_set>

#include "ban.hpp"

namespace
{
    std::unordered_set<std::string> banned_ips{};
    std::map<std::pair<std::string, int>, std::time_t> world_bans{}; // @note {world, uid} -> waktu habis
}

std::string ban::ip_of(const ENetPeer *peer)
{
    const auto &v4 = peer->address.host.v4; // @note server IPv4; tanpa port
    return std::format("{}.{}.{}.{}", v4[0], v4[1], v4[2], v4[3]);
}

void ban::load_ips()
{
    if (mysql_query(db.mysql, "SELECT ip FROM banned_ip")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        if (row[0] != nullptr) banned_ips.emplace(row[0]);

    mysql_free_result(res);
}

bool ban::is_ip_banned(const std::string &ip) { return banned_ips.contains(ip); }

void ban::add_ip(const std::string &ip)
{
    banned_ips.emplace(ip);

    ::hStmt hStmt{ "INSERT IGNORE INTO banned_ip (ip) VALUES (?)" };
    MYSQL_BIND params[1] = { make_bind_in(ip) };
    hStmt.bind_param(params);
    hStmt.execute();
}

bool ban::remove_ip(const std::string &ip)
{
    if (banned_ips.erase(ip) == 0) return false;

    ::hStmt hStmt{ "DELETE FROM banned_ip WHERE ip = ?" };
    MYSQL_BIND params[1] = { make_bind_in(ip) };
    hStmt.bind_param(params);
    hStmt.execute();
    return true;
}

void ban::add_world(const std::string &world, int user_id)
{
    world_bans[{world, user_id}] = std::time(nullptr) + 60 * 60;
}

bool ban::is_world_banned(const std::string &world, int user_id)
{
    auto it = world_bans.find({world, user_id});
    if (it == world_bans.end()) return false;
    if (std::time(nullptr) < it->second) return true;

    world_bans.erase(it);
    return false;
}

void ban::clear_world(const std::string &world)
{
    std::erase_if(world_bans, [&world](const auto &entry) { return entry.first.first == world; });
}
