#include "pch.hpp"

#include "tools/string.hpp"
#include "tools/ban.hpp"

#include "extra.hpp"
#include "banip.hpp"

namespace
{
    void log(ENetPeer *peer, const std::string &text)
    {
        send_gameMessage(peer, {.message = "action|log\nmsg|" + text});
    }

    std::string lower(std::string s)
    {
        for (char &c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }

    bool is_ipv4(const std::string &s)
    {
        unsigned a, b, c, d; char extra;
        return std::sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 && a < 256 && b < 256 && c < 256 && d < 256;
    }
}

void banip(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role < role::MODERATOR) return log(event.peer, "`4You don't have permission to use this command.``");

    std::vector<std::string> args = readch(std::string(text), ' ');
    if (args.size() < 2ull) return log(event.peer, "Usage: /banip <GrowID> [reason]");

    std::string ip = is_ipv4(args[1ull]) ? args[1ull] : "";
    if (ip.empty())
    {
        const std::string wanted = lower(args[1ull]);
        peers("", PeerSearch::EVERYONE, [&ip, &wanted](ENetPeer *peer)
        {
            const ::peer *pOthers = static_cast<::peer*>(peer->data);
            if (pOthers != nullptr && lower(pOthers->growid) == wanted) ip = ban::ip_of(peer);
        });
    }
    if (ip.empty()) return log(event.peer, "Player tidak online.");

    if (ip.starts_with("127.") || ip == ban::ip_of(event.peer))
        return log(event.peer, "`4Ditolak:`` itu IP localhost atau IP kamu sendiri.");

    /* jangan sampai IP staff yang setara / lebih tinggi ikut kena */
    bool protected_ip = false;
    std::vector<ENetPeer*> targets{};
    peers("", PeerSearch::EVERYONE, [&](ENetPeer *peer)
    {
        const ::peer *pOthers = static_cast<::peer*>(peer->data);
        if (pOthers == nullptr || ban::ip_of(peer) != ip) return;
        if (pOthers->role >= pPeer->role) protected_ip = true;
        targets.emplace_back(peer);
    });
    if (protected_ip) return log(event.peer, "`4Ditolak:`` ada staff dengan role setara/lebih tinggi di IP itu.");

    ban::add_ip(ip);
    records::punishment(args[1ull], pPeer->growid, "ip ban", records::rest(text, 2));
    for (ENetPeer *peer : targets)
    {
        log(peer, "`4Your IP has been banned from this server.``");
        enet_peer_disconnect_later(peer, 0);
    }
    log(event.peer, std::format("IP `w{}`` di-ban. {} player diputus.", ip, targets.size()));
}

void unbanip(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role < role::MODERATOR) return log(event.peer, "`4You don't have permission to use this command.``");

    std::vector<std::string> args = readch(std::string(text), ' ');
    if (args.size() < 2ull) return log(event.peer, "Usage: /unbanip <IP Player>");

    log(event.peer, ban::remove_ip(args[1ull]) ? "IP sudah di-unban." : "IP itu tidak ada di daftar ban.");
}
