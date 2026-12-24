#pragma once

/* Vending Machine: isi, harga (World Lock), pembelian. disimpan di tabel vending */
namespace vending
{
    extern void load();
    extern bool empty(const std::string &world, int tile); // @note tidak ada stok dan tidak ada hasil penjualan
    extern void erase(const std::string &world, int tile);
    extern void clear_world(const std::string &world);
    extern void swap_world(const std::string &a, const std::string &b);
    extern void write_extra(const std::string &world, int tile, ::blob &blob);
    extern void open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item);
    extern void dialog(ENetEvent &event, const ::hPipe &hPipe);
}
