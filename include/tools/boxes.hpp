#pragma once

/* mailbox, bulletin board, donation box */
namespace boxes
{
    extern bool is_box(u_char type);
    extern void load(); // @note panggil setelah database tersambung
    extern bool empty(const std::string &world, int tile);
    extern void clear_world(const std::string &world);
    extern void swap_world(const std::string &a, const std::string &b);
    extern void forget(const std::string &world, int tile); // @note blok dipecahkan
    extern void open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item);
    extern void offer(ENetEvent &event, ::world &world, const ::pos &pos, int item_id); // @note tap donation box sambil pegang item
    extern void dialog(ENetEvent &event, const ::hPipe &hPipe);
}
