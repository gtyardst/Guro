#pragma once

extern int recycle_max(const ::item &item);
extern int recycle_gems(const ::item &item);

extern void trash_item(ENetEvent& event, const ::hPipe &hPipe);
