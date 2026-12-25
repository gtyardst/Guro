#include "pch.hpp"

#include "action/quit_to_exit.hpp"
#include "action/join_request.hpp"
#include "database/world.hpp"
#include "tools/boxes.hpp"
#include "tools/provider.hpp"
#include "tools/machines.hpp"
#include "tools/vending.hpp"
#include "tools/create_dialog.hpp"

#include "resetworld.hpp"

void resetworld(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->role == PLAYER)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|`4You don't have permission to use this command.``"});
        return;
    }
    if (pPeer->netid == 0) return;

    send_varlist(event.peer, {
        "OnDialogRequest",
        ::create_dialog()
            .set_default_color("`o")
            .add_label_with_icon("big", "`4Reset World``", 18)
            .add_textbox(std::format("Semua blok, lock, isi mesin, dan vending di `w{}`` akan `4dihapus permanen``.", pPeer->recent_worlds.back()))
            .embed_data("world", pPeer->recent_worlds.back())
            .add_button("reset_yes", "`4Ya, hapus world ini``")
            .end_dialog("resetworld", "Batal", "")
    });
}

void resetworld_confirm(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->role == PLAYER || pPeer->netid == 0) return; // @note dicek ulang, paket dialog bisa dipalsukan
    if (hPipe["buttonClicked"] != "reset_yes") return;

    const std::string name = pPeer->recent_worlds.back();
    if (hPipe["world"] != name)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|`4Kamu sudah pindah world, reset dibatalkan.``"});
        return;
    }
    auto world = std::ranges::find(worlds, name, &::world::name);
    if (world == worlds.end()) return;

    /* kembalikan ke kondisi world baru */
    world->owner = 0;
    world->access.clear();
    world->access_offers.clear();
    world->is_public = false;
    world->lock_state = 0;
    world->minimum_entry_level = 1;
    world->tempo = 100;
    world->world_timer = 0;
    world->weather_id = 0;
    world->weather = {};
    world->nuked = false;
    world->tile_locks.clear();
    world->tile_lock_map.clear();
    world->last_object_uid = 0;
    world->objects.clear();
    world->doors.clear();
    world->random_blocks.clear();
    world->signs.clear();
    world->trees.clear();
    generate_world(*world);
    boxes::clear_world(name);
    provider::clear_world(name);
    machines::clear_world(name);
    vending::clear_world(name);
    world->save();

    /* kirim ulang peta: semua orang keluar lalu masuk lagi (bukan 6000 update blok) */
    std::vector<ENetPeer*> inside{};
    peers(name, PeerSearch::WORLD, [&inside](ENetPeer *peer) { inside.emplace_back(peer); });

    for (ENetPeer *peer : inside)
    {
        ENetEvent target{};
        target.peer = peer;
        action::quit_to_exit(target, "", true);
    }
    for (ENetPeer *peer : inside)
    {
        ENetEvent target{};
        target.peer = peer;
        action::join_request(target, "", name);
    }

    send_gameMessage(event.peer, {.message = "action|log\nmsg|`2World has been reset.``"});
}
