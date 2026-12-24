#include "pch.hpp"
#include "tools/whitelist.hpp"
#include "tools/ban.hpp"
#include "tools/login_ticket.hpp"
#include "https/server_data.hpp"

#include "protocol.hpp"

void action::protocol(ENetEvent& event, const std::string& header)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    bool is_reg = false;
    try
    {
        std::vector<std::string> pipes = readch(header, '|');
        if (pipes.size() < 4ull) throw std::runtime_error("");

        if (pipes[2ull] == "ltoken")
        {
            const std::string &decoded = base64_decode(pipes[3ull]);
            if (decoded.empty()) throw std::runtime_error("");

            if (std::size_t pos = decoded.find("growId="); pos != std::string::npos)
            {
                pos += sizeof("growId=") - 1;
                pPeer->growid = decoded.substr(pos, decoded.find('&', pos) - pos);
            }
            if (std::size_t pos = decoded.find("password="); pos != std::string::npos)
            {
                pos += sizeof("password=") - 1;
                pPeer->password = decoded.substr(pos, decoded.find('&', pos) - pos);
            }
            if (std::size_t pos = decoded.find("reg="); pos != std::string::npos)
            {
                pos += sizeof("reg=") - 1;
                std::string reg_str = decoded.substr(pos, decoded.find('&', pos) - pos);
                is_reg = (reg_str == "1");
            }
        } // @note delete decoded
        if (pPeer->growid.empty() || pPeer->password.empty()) throw std::runtime_error("");
    }
    catch (...) {
        send_gameMessage(event.peer, {.message = "action|logon_fail\n"}); // @note triggers action|quit on client.
        
        return; // @note stop processing invalid protocol data
    }
    if (ban::is_ip_banned(ban::ip_of(event.peer)) || !is_whitelisted(pPeer->growid))
    {
        send_gameMessage(event.peer, {.message = "action|logon_fail\n"});
        return;
    }
    bool loaded = false;
    if (is_reg)
    {
        loaded = pPeer->create_account(pPeer->growid, pPeer->password);
    }
    else {
        loaded = pPeer->load(pPeer->growid, pPeer->password);
    }
    if (!loaded)
    {
        send_gameMessage(event.peer, {.message = "action|logon_fail\n"}); // @note triggers action|quit on client.
        return;
    }

    send_varlist(event.peer, {
        "OnSendToServer", 
        (signed)gServer_data.port, 
        login_ticket::issue(pPeer->user_id, ban::ip_of(event.peer)), 
        pPeer->user_id, 
        std::format("{}|0|0", gServer_data.server), // @todo UUIDToken
        1, 
        pPeer->growid.c_str()
    }); // @note PACKET_DISCONNECT from client.
}