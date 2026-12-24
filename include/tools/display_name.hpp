#pragma once

/* nama yang tampil di game. Developer/Moderator selalu pakai tag; player pakai warna `color` (w/2/^) */
extern std::string display_name(const ::peer &peer, char color = 'w');

extern bool has_title_125(const ::peer &peer);
extern std::string title_name(const ::peer &peer, std::size_t step);
