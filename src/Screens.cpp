#include "Screens.h"
#include "KioskContext.h"
#include "SDLRenderer.h"
#include <SDL2/SDL.h>
#include <cstdio>
#include <string>
#include <vector>
#include <unordered_map>
#include <cctype>
#include <cstring>

// ─────────────────────────────────────────────────────────────────────────────
// Card drawing
// ─────────────────────────────────────────────────────────────────────────────

void draw_user_card(SDLRenderer& r, int cx, int cy, bool sel, const UserEntry& e) {
    r.fill_rect(cx, cy, CARD_W, CARD_H, sel ? UI::CARD_SEL : UI::CARD);
    r.draw_rect_outline(cx, cy, CARD_W, CARD_H, sel ? UI::BDR_SEL : UI::BORDER);
    if (sel) r.fill_rect(cx, cy, 3, CARD_H, UI::GREEN);  // left accent bar

    // Avatar
    SDL_Color av  = get_avatar_color(e.name);
    SDL_Color avc = {(Uint8)(av.r/4), (Uint8)(av.g/4), (Uint8)(av.b/4), 255};
    int av_x = cx + 12, av_y = cy + (CARD_H - 46) / 2;
    r.fill_rect(av_x, av_y, 46, 46, av);
    std::string init = e.name.empty() ? "?" : std::string(1, (char)toupper(e.name[0]));
    r.draw_text(init, av_x + 23, av_y + 9, avc, /*centered=*/true);

    // Name + last seen
    int tx = cx + 68;
    std::string display_name = e.name.size() > 9 ? e.name.substr(0, 6) + "..." : e.name;
    r.draw_text      (display_name, tx, cy + 14, sel ? UI::GREEN_LT : UI::TEXT);
    r.draw_text_small(e.last_seen, tx, cy + 50, UI::TEXT_SEC);
}

void draw_new_user_card(SDLRenderer& r, int cx, int cy, bool sel) {
    r.fill_rect(cx, cy, CARD_W, CARD_H, sel ? SDL_Color{24,40,24,255} : UI::CARD_NEW);
    r.draw_rect_outline(cx, cy, CARD_W, CARD_H, sel ? UI::GREEN : UI::BDR_NEW);
    int mid = cx + CARD_W / 2;
    r.draw_text_large("+",            mid, cy + 8,  sel ? UI::GREEN_LT : UI::GREEN,    /*centered=*/true);
    r.draw_text_small("New Profile",  mid, cy + 60, sel ? UI::GREEN    : UI::TEXT_DIM, /*centered=*/true);
}

// ─────────────────────────────────────────────────────────────────────────────
// OSK drawing helpers
// ─────────────────────────────────────────────────────────────────────────────

void draw_key(SDLRenderer& r, int kx, int ky, int kw, int kh,
              const std::string& label, bool sel) {
    static std::unordered_map<std::string, SDL_Texture*> cache;
    std::string key = label + '\x01' + (sel ? '1' : '0');
    if (sel) {
        r.fill_rect(kx, ky, kw, kh, UI::KEY_SEL);
        r.fill_rect(kx, ky, kw, 1, UI::GREEN_LT);
        auto& tex = cache[key];
        if (!tex) tex = r.create_text_texture(r.get_font(), label, UI::ON_BRIGHT);
        r.draw_cached_text(tex, kx + kw/2, ky + (kh-24)/2, true);
    } else {
        r.fill_rect(kx, ky, kw, kh, UI::KEY_BG);
        r.draw_rect_outline(kx, ky, kw, kh, UI::BORDER);
        auto& tex = cache[key];
        if (!tex) tex = r.create_text_texture(r.get_font(), label, UI::TEXT_SEC);
        r.draw_cached_text(tex, kx + kw/2, ky + (kh-24)/2, true);
    }
}

void draw_action_btn(SDLRenderer& r, int bx, int by, int bw, int bh,
                     const std::string& label, bool sel,
                     SDL_Color sel_fill, SDL_Color dim_bdr) {
    static std::unordered_map<std::string, SDL_Texture*> cache;
    std::string key = label + '\x01' + (sel ? '1' : '0');
    if (sel) {
        r.fill_rect(bx, by, bw, bh, sel_fill);
        r.fill_rect(bx, by, bw, 1, UI::GREEN_LT);
        auto& tex = cache[key];
        if (!tex) tex = r.create_text_texture(r.get_font(), label, UI::ON_BRIGHT);
        r.draw_cached_text(tex, bx + bw/2, by + (bh-24)/2, true);
    } else {
        r.fill_rect(bx, by, bw, bh, UI::KEY_BG);
        r.draw_rect_outline(bx, by, bw, bh, dim_bdr);
        auto& tex = cache[key];
        if (!tex) tex = r.create_text_texture(r.get_font(), label, dim_bdr);
        r.draw_cached_text(tex, bx + bw/2, by + (bh-24)/2, true);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Screen renderers
// ─────────────────────────────────────────────────────────────────────────────

// ── Attract ──────────────────────────────────────────────────────────────────
void render_attract(SDLRenderer& renderer) {
    const int W = renderer.get_window_width();
    const int H = renderer.get_window_height();

    SDL_SetRenderDrawColor(renderer.get_renderer(), 0, 0, 0, 255);
    SDL_RenderClear(renderer.get_renderer());

    if (g_ctx.attract_texture)
        renderer.draw_image_rect(g_ctx.attract_texture, 0, 0, W, H);

    const char*  msg       = "PRESS ANY BUTTON TO BEGIN";
    const float  SPEED     = 0.072f;
    const float  PHASE     = 0.30f;
    const float  AMP       = 9.0f;
    const float  HUE_STEP  = 22.0f;
    const float  HUE_SPEED = 1.4f;
    const int    BASE_Y    = H - 52;

    int total_w = renderer.get_text_width(msg);
    int cur_x   = (W - total_w) / 2;
    float t     = (float)g_ctx.frame_counter;

    for (int i = 0; msg[i]; ++i) {
        std::string g(1, msg[i]);
        int  gw      = renderer.get_text_width(g);
        int  yoff    = (int)(AMP * sinf(t * SPEED + i * PHASE));
        float hue    = fmodf(t * HUE_SPEED + i * HUE_STEP, 360.0f);
        if (hue < 0) hue += 360.0f;

        SDL_Color col    = hsv_to_sdl(hue, 0.85f, 0.95f);
        SDL_Color shadow = {0, 0, 0, 170};

        renderer.draw_text(g, cur_x + 2, BASE_Y + yoff + 2, shadow);
        renderer.draw_text(g, cur_x,     BASE_Y + yoff,     col);
        cur_x += gw;
    }

    if (g_ctx.ui_anim_frame < ANIM_FRAMES) {
        Uint8 a = (Uint8)(255 - 255 * g_ctx.ui_anim_frame / ANIM_FRAMES);
        renderer.fill_rect(0, 0, W, H, {0, 0, 0, a});
        g_ctx.ui_anim_frame++;
    }

}

// ── User selection grid ───────────────────────────────────────────────────────
void render_user_list(SDLRenderer& renderer) {
    const int W = renderer.get_window_width();
    const int H = renderer.get_window_height();

    static SDL_Texture* hdr = renderer.create_text_texture(renderer.get_font(), "Select User", UI::TEXT);
    static SDL_Texture* hint = renderer.create_text_texture(renderer.get_font_small(),
        "A  Select    START  New Profile", UI::TEXT_DIM);

    const int total_cards = (int)g_ctx.name_entry_display.size() + 1;
    const int total_rows  = (total_cards + GRID_COLS - 1) / GRID_COLS;

    int sel_row    = g_ctx.name_entry_index / GRID_COLS;
    int scroll_row = std::max(0, std::min(sel_row - (VISIBLE_ROWS / 2),
                                          total_rows - VISIBLE_ROWS));

    SDL_SetRenderDrawColor(renderer.get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
    SDL_RenderClear(renderer.get_renderer());

    renderer.draw_cached_text(hdr, GRID_MARGIN, 6);

    for (int row = scroll_row; row < scroll_row + VISIBLE_ROWS && row < total_rows; row++) {
        for (int col = 0; col < GRID_COLS; col++) {
            int idx = row * GRID_COLS + col;
            if (idx >= total_cards) continue;

            int cx = GRID_MARGIN + col * (CARD_W + GRID_GAP);
            int cy = GRID_START_Y + (row - scroll_row) * (CARD_H + GRID_GAP);
            bool sel = (idx == g_ctx.name_entry_index);

            if (idx == (int)g_ctx.name_entry_display.size())
                draw_new_user_card(renderer, cx, cy, sel);
            else
                draw_user_card(renderer, cx, cy, sel, g_ctx.name_entry_display[idx]);
        }
    }

    int grid_bottom = GRID_START_Y + VISIBLE_ROWS * (CARD_H + GRID_GAP) - GRID_GAP;
    if (scroll_row > 0) {
        for (int i = 0; i < 18; i++)
            renderer.fill_rect(0, GRID_START_Y + i, W, 1,
                               {UI::BG.r, UI::BG.g, UI::BG.b, (Uint8)(140 - i*8)});
    }
    if (scroll_row + VISIBLE_ROWS < total_rows) {
        for (int i = 0; i < 18; i++)
            renderer.fill_rect(0, grid_bottom - 18 + i, W, 1,
                               {UI::BG.r, UI::BG.g, UI::BG.b, (Uint8)(i*8)});
    }

    renderer.fill_rect(0, grid_bottom + 2, W, 1, UI::BORDER);
    renderer.draw_cached_text(hint, W/2, grid_bottom + 6, /*centered=*/true);

    if (g_ctx.ui_anim_frame < ANIM_FRAMES) {
        Uint8 a = (Uint8)(255 - 255 * g_ctx.ui_anim_frame / ANIM_FRAMES);
        renderer.fill_rect(0, 0, W, H, {UI::BG.r, UI::BG.g, UI::BG.b, a});
        g_ctx.ui_anim_frame++;
    }

}


// ── OSK ───────────────────────────────────────────────────────────────────────
void render_osk(SDLRenderer& renderer) {
    const int W  = renderer.get_window_width();
    const int H  = renderer.get_window_height();
    const int cx = W / 2;

    static SDL_Texture* hdr = renderer.create_text_texture(renderer.get_font(), "Create New User", UI::TEXT);
    static SDL_Texture* name_lbl = renderer.create_text_texture(renderer.get_font_small(), "NAME", UI::TEXT_DIM);
    static SDL_Texture* hint = renderer.create_text_texture(renderer.get_font_small(),
        "D-PAD  Navigate    A  Select    B  Delete", UI::TEXT_DIM);

    SDL_SetRenderDrawColor(renderer.get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
    SDL_RenderClear(renderer.get_renderer());

    renderer.draw_cached_text(hdr, 12, 6);

    const int FX = 12, FY = 48, FW = W - 24, FH = 60;
    renderer.fill_rect(FX, FY, FW, FH, UI::CARD);
    renderer.draw_rect_outline(FX,     FY,     FW,     FH,     UI::GREEN);
    renderer.draw_rect_outline(FX + 1, FY + 1, FW - 2, FH - 2, {30, 55, 30, 60});
    renderer.draw_cached_text(name_lbl, FX + 10, FY + 6);
    bool cursor_on = (g_ctx.frame_counter % 50) < 30;
    renderer.draw_text(g_ctx.osk_buffer + (cursor_on ? "_" : " "), cx, FY + 18, UI::TEXT, true);

    const int KEY_W  = 58, KEY_H  = 52, KEY_GAP = 3;
    const int KB_X   = 16, KB_Y   = 122;

    for (int row = 0; row < OSK_KEYS_ROWS; row++) {
        int len = (int)strlen(OSK_KEYS[row]);
        for (int col = 0; col < len; col++) {
            int kx = KB_X + col * (KEY_W + KEY_GAP);
            int ky = KB_Y + row * (KEY_H + KEY_GAP);
            char ch = OSK_KEYS[row][col];
            draw_key(renderer, kx, ky, KEY_W, KEY_H,
                     ch == ' ' ? "SPC" : std::string(1, ch),
                     (row == g_ctx.osk_y && col == g_ctx.osk_x));
        }
    }

    const int ACT_Y  = KB_Y + 4 * (KEY_H + KEY_GAP) + 4;
    const int ACT_H  = 50;
    const int ACT_TW = 10 * KEY_W + 9 * KEY_GAP;
    const int ACT_BW = (ACT_TW - 2 * KEY_GAP) / 3;

    const int ax[3] = { KB_X, KB_X + ACT_BW + KEY_GAP, KB_X + 2*(ACT_BW+KEY_GAP) };
    const int aw[3] = { ACT_BW, ACT_BW, ACT_TW - 2*ACT_BW - 2*KEY_GAP };

    const char*  lbl[3]     = { "CANCEL", "DEL", "CREATE" };
    SDL_Color    sf[3]      = { UI::RED_SEL, UI::AMB_SEL,
                                g_ctx.osk_buffer.empty() ? SDL_Color{28,33,40,255} : SDL_Color{46,160,67,255} };
    SDL_Color    db_c[3]    = { UI::RED_DIM, UI::AMB_DIM,
                                g_ctx.osk_buffer.empty() ? SDL_Color{45,50,55,255} : SDL_Color{63,210,87,255} };

    for (int col = 0; col < 3; col++) {
        bool sel = (g_ctx.osk_y == OSK_KEYS_ROWS && g_ctx.osk_x == col);
        bool eff = sel && !(col == 2 && g_ctx.osk_buffer.empty());
        draw_action_btn(renderer, ax[col], ACT_Y, aw[col], ACT_H, lbl[col], eff, sf[col], db_c[col]);
    }

    const int HINT_Y = 458;
    renderer.fill_rect(0, HINT_Y, W, 1, UI::BORDER);
    renderer.draw_cached_text(hint, cx, HINT_Y + 4, /*centered=*/true);

    if (g_ctx.ui_anim_frame < ANIM_FRAMES) {
        Uint8 a = (Uint8)(255 - 255 * g_ctx.ui_anim_frame / ANIM_FRAMES);
        renderer.fill_rect(0, 0, W, H, {UI::BG.r, UI::BG.g, UI::BG.b, a});
        g_ctx.ui_anim_frame++;
    }

}

// ── Instructions Screen ──────────────────────────────────────────────────────
void render_instructions(SDLRenderer& renderer) {
    const int W = renderer.get_window_width();
    const int H = renderer.get_window_height();
    const int CX = W / 2;

    static constexpr const char* PREFIX_STR = "Let's go ";
    static constexpr const char* SUFFIX_STR = "!";
    static SDL_Texture* prefix_tex = renderer.create_text_texture(renderer.get_font_large(), PREFIX_STR, UI::TEXT);
    static SDL_Texture* suffix_tex = renderer.create_text_texture(renderer.get_font_large(), SUFFIX_STR, UI::TEXT);
    static SDL_Texture* press_tex = renderer.create_text_texture(renderer.get_font(), "Press ", UI::TEXT);
    static SDL_Texture* l1r1_tex = renderer.create_text_texture(renderer.get_font(), "L1+R1", UI::GREEN);
    static SDL_Texture* post_tex = renderer.create_text_texture(renderer.get_font(), " to save your work and quit.", UI::TEXT);
    static SDL_Texture* vol_tex = renderer.create_text_texture(renderer.get_font_small(), "Volume controls", UI::TEXT_DIM);
    static SDL_Texture* hp_tex = renderer.create_text_texture(renderer.get_font_small(), "headphones", UI::TEXT_DIM);

    // Pre-compute widths of cached textures (queried once)
    static int pw = []{ int w, h; SDL_QueryTexture(prefix_tex, nullptr, nullptr, &w, &h); return w; }();
    static int sw = []{ int w, h; SDL_QueryTexture(suffix_tex, nullptr, nullptr, &w, &h); return w; }();
    static int press_w = []{ int w, h; SDL_QueryTexture(press_tex, nullptr, nullptr, &w, &h); return w; }();
    static int l1r1_w  = []{ int w, h; SDL_QueryTexture(l1r1_tex, nullptr, nullptr, &w, &h); return w; }();
    static int post_w  = []{ int w, h; SDL_QueryTexture(post_tex, nullptr, nullptr, &w, &h); return w; }();

    SDL_SetRenderDrawColor(renderer.get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
    SDL_RenderClear(renderer.get_renderer());

    // ── Main text (centre) ─────────────────────────────────────────────────
    {
        const float SPEED     = 0.072f;
        const float PHASE     = 0.30f;
        const float AMP       = 7.0f;
        const float HUE_STEP  = 22.0f;
        const float HUE_SPEED = 1.4f;
        float t = (float)g_ctx.frame_counter;

        int uw = 0;
        for (size_t i = 0; i < g_ctx.current_user.length(); i++)
            uw += renderer.get_text_width_large(std::string(1, g_ctx.current_user[i]));
        int total_w = pw + uw + sw;
        int base_x = CX - total_w / 2;
        int base_y = H/2 - 64;

        renderer.draw_cached_text(prefix_tex, base_x, base_y);
        int cx = base_x + pw;

        for (size_t i = 0; i < g_ctx.current_user.length(); i++) {
            std::string g(1, g_ctx.current_user[i]);
            int gw = renderer.get_text_width_large(g);
            int offset = (int)strlen(PREFIX_STR);
            int yoff = (int)(AMP * sinf(t * SPEED + (offset + i) * PHASE));
            float hue = fmodf(t * HUE_SPEED + (offset + i) * HUE_STEP, 360.0f);
            if (hue < 0) hue += 360.0f;

            SDL_Color col = hsv_to_sdl(hue, 0.85f, 0.95f);
            SDL_Color shadow = {0, 0, 0, 170};
            renderer.draw_text_large(g, cx + 2, base_y + yoff + 2, shadow);
            renderer.draw_text_large(g, cx,     base_y + yoff,     col);
            cx += gw;
        }

        renderer.draw_cached_text(suffix_tex, cx, base_y);
    }

    {
        int tw = press_w + l1r1_w + post_w;
        int x = CX - tw / 2;
        renderer.draw_cached_text(press_tex, x, H/2 + 16);
        x += press_w;
        renderer.draw_cached_text(l1r1_tex, x, H/2 + 16);
        x += l1r1_w;
        renderer.draw_cached_text(post_tex, x, H/2 + 16);
    }

    // ── Top arrow: "Volume controls" (offset left, pointing up) ────────────
    const int AR_TOP_X = 170;
    const int AR_TOP_SHAFT_TOP = 8;
    const int AR_TOP_SHAFT_BOT = 50;
    SDL_Color arrow_color = UI::TEXT_SEC;

    renderer.draw_line(AR_TOP_X, AR_TOP_SHAFT_BOT, AR_TOP_X, AR_TOP_SHAFT_TOP, arrow_color);
    renderer.draw_line(AR_TOP_X, AR_TOP_SHAFT_TOP, AR_TOP_X - 10, AR_TOP_SHAFT_TOP + 14, arrow_color);
    renderer.draw_line(AR_TOP_X, AR_TOP_SHAFT_TOP, AR_TOP_X + 10, AR_TOP_SHAFT_TOP + 14, arrow_color);
    renderer.draw_cached_text(vol_tex, AR_TOP_X, AR_TOP_SHAFT_BOT + 12, /*centered=*/true);

    // ── Bottom arrow: "headphones" (dead centre, pointing down) ────────────
    const int AR_BOT_X = CX;
    const int AR_BOT_SHAFT_TOP = 424;
    const int AR_BOT_SHAFT_BOT = 466;

    renderer.draw_line(AR_BOT_X, AR_BOT_SHAFT_TOP, AR_BOT_X, AR_BOT_SHAFT_BOT, arrow_color);
    renderer.draw_line(AR_BOT_X, AR_BOT_SHAFT_BOT, AR_BOT_X - 10, AR_BOT_SHAFT_BOT - 14, arrow_color);
    renderer.draw_line(AR_BOT_X, AR_BOT_SHAFT_BOT, AR_BOT_X + 10, AR_BOT_SHAFT_BOT - 14, arrow_color);
    renderer.draw_cached_text(hp_tex, AR_BOT_X, AR_BOT_SHAFT_TOP - 16, /*centered=*/true);

    // ── Countdown ──────────────────────────────────────────────────────────
    int seconds_left = (g_ctx.instructions_timer + 59) / 60;
    char countdown[16];
    snprintf(countdown, sizeof(countdown), "%ds", seconds_left);
    renderer.draw_text_small(countdown, W - 24, H - 24, UI::TEXT_DIM);

    // ── Fade-in ────────────────────────────────────────────────────────────
    if (g_ctx.ui_anim_frame < ANIM_FRAMES) {
        Uint8 a = (Uint8)(255 - 255 * g_ctx.ui_anim_frame / ANIM_FRAMES);
        renderer.fill_rect(0, 0, W, H, {UI::BG.r, UI::BG.g, UI::BG.b, a});
        g_ctx.ui_anim_frame++;
    }

}

// ── Thank You Screen ─────────────────────────────────────────────────────────
void render_thank_you(SDLRenderer& renderer) {
    const int W = renderer.get_window_width();
    const int H = renderer.get_window_height();

    static SDL_Texture* thanks_tex = renderer.create_text_texture(renderer.get_font(), "Thanks for your contribution", UI::TEXT);
    static SDL_Texture* saved_tex = renderer.create_text_texture(renderer.get_font(), "Your session was saved.", UI::TEXT);
    static SDL_Texture* come_back_tex = renderer.create_text_texture(renderer.get_font(), "Come back any time!", UI::TEXT);

    SDL_SetRenderDrawColor(renderer.get_renderer(), UI::BG.r, UI::BG.g, UI::BG.b, 255);
    SDL_RenderClear(renderer.get_renderer());

    const int center_y = H / 2;
    const int spacing = 48;

    renderer.draw_cached_text(thanks_tex, W/2, center_y - spacing*2, /*centered=*/true);
    renderer.draw_text_large(g_ctx.current_user, W/2, center_y - (int)(spacing * 1.25f), UI::GREEN, true);
    renderer.draw_cached_text(saved_tex, W/2, center_y, /*centered=*/true);

    char contrib_str[64];
    if (g_ctx.last_contribution >= 1024) {
        snprintf(contrib_str, sizeof(contrib_str), "%.1f KB were changed.", g_ctx.last_contribution / 1024.0);
    } else {
        snprintf(contrib_str, sizeof(contrib_str), "%zu bytes were changed.", g_ctx.last_contribution);
    }
    renderer.draw_text(contrib_str, W/2, center_y + spacing, UI::TEXT_SEC, true);
    renderer.draw_cached_text(come_back_tex, W/2, center_y + spacing*2, /*centered=*/true);

    int seconds_left = (g_ctx.thank_you_timer + 59) / 60;
    char countdown[16];
    snprintf(countdown, sizeof(countdown), "%ds", seconds_left);
    renderer.draw_text_small(countdown, W - 24, H - 24, UI::TEXT_DIM);

    if (g_ctx.ui_anim_frame < ANIM_FRAMES) {
        Uint8 a = (Uint8)(255 - 255 * g_ctx.ui_anim_frame / ANIM_FRAMES);
        renderer.fill_rect(0, 0, W, H, {UI::BG.r, UI::BG.g, UI::BG.b, a});
        g_ctx.ui_anim_frame++;
    }
}
