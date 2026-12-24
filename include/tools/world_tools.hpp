#pragma once

/* pindah World Lock dan tukar nama world (Change of Address) */
namespace world_tools
{
    extern bool move_world_lock(ENetEvent &event, ::world &world);
    extern void swap_dialog_open(ENetEvent &event);
    extern void swap_dialog(ENetEvent &event, const ::hPipe &hPipe);
}
