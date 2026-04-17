#pragma once

#include "KioskContext.h"

void draw_user_card(SDLRenderer& r, int cx, int cy, bool sel, const UserEntry& e);
void draw_new_user_card(SDLRenderer& r, int cx, int cy, bool sel);
void draw_key(SDLRenderer& r, int kx, int ky, int kw, int kh,
              const std::string& label, bool sel);
void draw_action_btn(SDLRenderer& r, int bx, int by, int bw, int bh,
                     const std::string& label, bool sel,
                     SDL_Color sel_fill, SDL_Color dim_bdr);

void render_attract(SDLRenderer& renderer);
void render_user_list(SDLRenderer& renderer);
void render_osk(SDLRenderer& renderer);
void render_instructions(SDLRenderer& renderer);
void render_thank_you(SDLRenderer& renderer);
