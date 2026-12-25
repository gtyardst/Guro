#include "pch.hpp"

#include "display_name.hpp"

bool has_title_125(const ::peer &peer) { return peer.title_125 && peer.level[0] >= 125; }

/* nama biru dengan kilau yang berjalan dari huruf ke huruf */
std::string title_name(const ::peer &peer, std::size_t step)
{
    constexpr char BASE = '3', SHINE = '1'; // @note kode warna, ganti di sini
    const std::string &base = peer.nick.empty() ? peer.growid : peer.nick;
    const std::string name = (peer.role == role::PLAYER) ? base : "@" + base;
    if (name.empty()) return name;
    const std::size_t at = step % name.size();
    return std::format("`{}{}`{}{}`{}{}``", BASE, name.substr(0, at), SHINE, name[at], BASE, name.substr(at + 1));
}

std::string display_name(const ::peer &peer, char color)
{
    const std::string &name = peer.nick.empty() ? peer.growid : peer.nick;
    if (has_title_125(peer)) return std::format("`3{}{}``", peer.role == role::PLAYER ? "" : "@", name);
    if (peer.role == role::DEVELOPER) return std::format("`6@{}``", name); // @note developer
    if (peer.role == role::MODERATOR) return std::format("`#@{}``", name); // @note moderator
    return std::format("`{}{}``", color, name);
}
