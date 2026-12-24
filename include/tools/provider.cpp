#include "pch.hpp"

#include <map>

#include "tools/time.hpp"

#include "provider.hpp"

namespace
{
    std::map<std::pair<std::string, int>, long long> started{}; // @note {world, tile} -> waktu mulai

    int cooldown(int item_tick) { return std::max(item_tick / 2, 1); } // @note 2x lebih cepat
}

void provider::load()
{
    if (mysql_query(db.mysql, "SELECT world, tile, tick FROM provider_time")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        started[{row[0], std::atoi(row[1])}] = std::atoll(row[2]);

    mysql_free_result(res);
}

bool provider::ready(const std::string &world, int tile, int item_tick)
{
    const auto it = started.find({world, tile});
    return it == started.end() || static_cast<long long>(ticks()) - it->second >= cooldown(item_tick);
}

u_int provider::time_passed(const std::string &world, int tile, int item_tick)
{
    if (ready(world, tile, item_tick)) return static_cast<u_int>(std::max(item_tick, 0));
    /* client menghitung mundur dari waktu asli, jadi ditambah separuh yang dipotong */
    const long long elapsed = static_cast<long long>(ticks()) - started[{world, tile}];
    return static_cast<u_int>(elapsed + item_tick - cooldown(item_tick));
}

void provider::restart(const std::string &world, int tile)
{
    const long long now = ticks();
    started[{world, tile}] = now;

    ::hStmt hStmt{ "REPLACE INTO provider_time (world, tile, tick) VALUES (?, ?, ?)" };
    MYSQL_BIND params[3] = { make_bind_in(world), make_bind_in(tile), make_bind_in(now) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void provider::erase(const std::string &world, int tile)
{
    if (started.erase({world, tile}) == 0) return;

    ::hStmt hStmt{ "DELETE FROM provider_time WHERE world = ? AND tile = ?" };
    MYSQL_BIND params[2] = { make_bind_in(world), make_bind_in(tile) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void provider::clear_world(const std::string &world)
{
    std::erase_if(started, [&world](const auto &entry) { return entry.first.first == world; });

    ::hStmt hStmt{ "DELETE FROM provider_time WHERE world = ?" };
    MYSQL_BIND params[1] = { make_bind_in(world) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void provider::swap_world(const std::string &a, const std::string &b)
{
    {
        decltype(started) moved{};
        for (auto &[key, value] : started)
            moved[{key.first == a ? b : key.first == b ? a : key.first, key.second}] = value;
        started.swap(moved);
    }
}
