#include "pch.hpp"

#include "display_name.hpp"

std::string display_name(const ::peer &peer, char color)
{
    if (peer.role == role::DEVELOPER) return std::format("`6@{}``", peer.growid); // @note developer
    if (peer.role == role::MODERATOR) return std::format("`#@{}``", peer.growid); // @note moderator
    return std::format("`{}{}``", color, peer.growid);
}
