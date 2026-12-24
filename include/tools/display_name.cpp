#include "pch.hpp"

#include "display_name.hpp"

bool has_title_125(const ::peer &peer) { return peer.title_125 && peer.level[0] >= 125; }

/* nama biru dengan kilau yang berjalan dari huruf ke huruf */
std::string title_name(const ::peer &peer, std::size_t step)
{
    constexpr char BASE = '3', SHINE = '1'; // @note kode warna, ganti di sini
    const std::string name = (peer.role == role::PLAYER) ? peer.growid : "@" + peer.growid;
    if (name.empty()) return name;
    const std::size_t at = step % name.size();
    return std::format("`{}{}`{}{}`{}{}``", BASE, name.substr(0, at), SHINE, name[at], BASE, name.substr(at + 1));
}

std::string display_name(const ::peer &peer, char color)
{
    if (has_title_125(peer)) return std::format("`3{}{}``", peer.role == role::PLAYER ? "" : "@", peer.growid);
    if (peer.role == role::DEVELOPER) return std::format("`6@{}``", peer.growid); // @note developer
    if (peer.role == role::MODERATOR) return std::format("`#@{}``", peer.growid); // @note moderator
    return std::format("`{}{}``", color, peer.growid);
}
