#pragma once

/* alat farming: MAGPLANT 5000, Gaia's Beacon, Unstable Tesseract, Growscan. isinya di tabel machine */
namespace machines
{
    extern bool is_sucker(const ::item &item);
    extern bool is_growscan(const ::item &item);
    extern bool is_remote(const ::item &item);
    extern bool is_auto(const ::item &item); // @note Heart of Gaia, Tesseract Manipulator

    extern void tick(); // @note jalankan mesin otomatis, dipanggil dari loop utama

    extern void load(); // @note panggil setelah database tersambung
    extern bool empty(const std::string &world, int tile);
    extern void erase(const std::string &world, int tile);
    extern void clear_world(const std::string &world);
    extern void swap_world(const std::string &a, const std::string &b);

    extern void write_extra(const ::item &box, const std::string &world, int tile, ::blob &blob); // @note data peta

    /* drop dari pecah/panen. @return jumlah yang tidak tertampung mesin */
    extern short collect(ENetEvent &event, ::world &world, ::slot slot);

    extern void open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item);
    extern void dialog(ENetEvent &event, const ::hPipe &hPipe);

    extern int remote_item(const ::world &world, int tile); // @note item yang bisa dipasang lewat remote, 0 = kosong
    extern int stored(const ::world &world, int tile);
    extern void take(ENetEvent &event, ::world &world, int tile, int count);
}
