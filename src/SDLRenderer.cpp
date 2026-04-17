#include "SDLRenderer.h"
#include <cstdio>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
// Construction / destruction
// ─────────────────────────────────────────────────────────────────────────────

SDLRenderer::SDLRenderer()
    : window(nullptr)
    , renderer(nullptr)
    , texture(nullptr)
    , font(nullptr)
    , font_large(nullptr)
    , font_small(nullptr)
    , window_width(0)
    , window_height(0)
    , core_width(0)
    , core_height(0)
{
    dst_rect = {0, 0, 0, 0};
}

SDLRenderer::~SDLRenderer() {
    destroy();
}

// ─────────────────────────────────────────────────────────────────────────────
// Init / destroy
// ─────────────────────────────────────────────────────────────────────────────

bool SDLRenderer::init(int w, int h, int cw, int ch) {
    window_width  = w;
    window_height = h;
    core_width    = cw;
    core_height   = ch;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return false;
    }

    if (TTF_Init() < 0) {
        fprintf(stderr, "SDL_ttf init failed: %s\n", TTF_GetError());
        SDL_Quit();
        return false;
    }

    if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
        fprintf(stderr, "SDL_image init failed: %s\n", IMG_GetError());
        TTF_Quit();
        SDL_Quit();
        return false;
    }

    window = SDL_CreateWindow(
        "LSDj Kiosk",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        window_width,
        window_height,
        SDL_WINDOW_SHOWN
    );
    if (!window) {
        fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        return false;
    }

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) {
        fprintf(stderr, "Renderer creation failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        window = nullptr;
        return false;
    }

    // Enable alpha blending globally
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // XRGB8888 and ARGB8888 have identical memory layout on little-endian
    // (the X/alpha byte occupies the MSB and is simply ignored by the shader).
    texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        core_width,
        core_height
    );
    if (!texture) {
        fprintf(stderr, "Texture creation failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        renderer = nullptr;
        window   = nullptr;
        return false;
    }

    dst_rect = {0, 0, window_width, window_height};
    return true;
}

void SDLRenderer::destroy() {
    if (font_small) { TTF_CloseFont(font_small); font_small = nullptr; }
    if (font_large) { TTF_CloseFont(font_large); font_large = nullptr; }
    if (font)       { TTF_CloseFont(font);       font       = nullptr; }
    if (texture)    { SDL_DestroyTexture(texture);  texture  = nullptr; }
    if (renderer)   { SDL_DestroyRenderer(renderer); renderer = nullptr; }
    if (window)     { SDL_DestroyWindow(window);   window   = nullptr; }
    IMG_Quit();
    TTF_Quit();
    SDL_Quit();
}

// ─────────────────────────────────────────────────────────────────────────────
// Font loading
// ─────────────────────────────────────────────────────────────────────────────

bool SDLRenderer::load_font(const std::string& path, int size) {
    if (font) TTF_CloseFont(font);
    font = TTF_OpenFont(path.c_str(), size);
    if (!font) { fprintf(stderr, "load_font failed: %s\n", TTF_GetError()); return false; }
    return true;
}

bool SDLRenderer::load_font_large(const std::string& path, int size) {
    if (font_large) TTF_CloseFont(font_large);
    font_large = TTF_OpenFont(path.c_str(), size);
    if (!font_large) { fprintf(stderr, "load_font_large failed: %s\n", TTF_GetError()); return false; }
    return true;
}

bool SDLRenderer::load_font_small(const std::string& path, int size) {
    if (font_small) TTF_CloseFont(font_small);
    font_small = TTF_OpenFont(path.c_str(), size);
    if (!font_small) { fprintf(stderr, "load_font_small failed: %s\n", TTF_GetError()); return false; }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Internal text renderer — shared by all draw_text* variants
// ─────────────────────────────────────────────────────────────────────────────

void SDLRenderer::render_text_impl(TTF_Font* f, const std::string& text,
                                   int x, int y, SDL_Color color, bool centered) {
    if (!f || text.empty()) return;

    SDL_Surface* surf = TTF_RenderText_Solid(f, text.c_str(), color);
    if (!surf) return;

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (!tex) { SDL_FreeSurface(surf); return; }

    SDL_Rect dst = { centered ? x - surf->w / 2 : x, y, surf->w, surf->h };
    SDL_RenderCopy(renderer, tex, nullptr, &dst);

    SDL_DestroyTexture(tex);
    SDL_FreeSurface(surf);
}

// ─────────────────────────────────────────────────────────────────────────────
// Public text drawing
// ─────────────────────────────────────────────────────────────────────────────

void SDLRenderer::draw_text(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    render_text_impl(font, t, x, y, c, centered);
}

void SDLRenderer::draw_text_large(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    render_text_impl(font_large, t, x, y, c, centered);
}

void SDLRenderer::draw_text_small(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    render_text_impl(font_small, t, x, y, c, centered);
}

// Shadow variants — draw a darkened copy 2 px down-right, then the main text on top

void SDLRenderer::draw_text_shadow(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    SDL_Color shadow = {0, 0, 0, 200};
    render_text_impl(font, t, x + 2, y + 2, shadow, centered);
    render_text_impl(font, t, x,     y,     c,      centered);
}

void SDLRenderer::draw_text_shadow_large(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    SDL_Color shadow = {0, 0, 0, 200};
    render_text_impl(font_large, t, x + 3, y + 3, shadow, centered);
    render_text_impl(font_large, t, x,     y,     c,      centered);
}

void SDLRenderer::draw_text_shadow_small(const std::string& t, int x, int y, SDL_Color c, bool centered) {
    SDL_Color shadow = {0, 0, 0, 200};
    render_text_impl(font_small, t, x + 1, y + 1, shadow, centered);
    render_text_impl(font_small, t, x,     y,     c,      centered);
}

// ─────────────────────────────────────────────────────────────────────────────
// Text measurement
// ─────────────────────────────────────────────────────────────────────────────

int SDLRenderer::get_text_width(const std::string& text) {
    if (!font || text.empty()) return 0;
    int w = 0;
    TTF_SizeText(font, text.c_str(), &w, nullptr);
    return w;
}

int SDLRenderer::get_text_width_large(const std::string& text) {
    if (!font_large || text.empty()) return 0;
    int w = 0;
    TTF_SizeText(font_large, text.c_str(), &w, nullptr);
    return w;
}

int SDLRenderer::get_text_width_small(const std::string& text) {
    if (!font_small || text.empty()) return 0;
    int w = 0;
    TTF_SizeText(font_small, text.c_str(), &w, nullptr);
    return w;
}

// ─────────────────────────────────────────────────────────────────────────────
// Primitive drawing
// ─────────────────────────────────────────────────────────────────────────────

void SDLRenderer::fill_rect(int x, int y, int w, int h, SDL_Color c) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderFillRect(renderer, &r);
}

void SDLRenderer::draw_rect_outline(int x, int y, int w, int h, SDL_Color c) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderDrawRect(renderer, &r);
}

void SDLRenderer::draw_line(int x1, int y1, int x2, int y2, SDL_Color c) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
    SDL_RenderDrawLine(renderer, x1, y1, x2, y2);
}

// ─────────────────────────────────────────────────────────────────────────────
// Image helpers
// ─────────────────────────────────────────────────────────────────────────────

SDL_Texture* SDLRenderer::load_image(const std::string& path) {
    SDL_Surface* surf = IMG_Load(path.c_str());
    if (!surf) {
        fprintf(stderr, "Failed to load image: %s\n", IMG_GetError());
        return nullptr;
    }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    if (!tex) fprintf(stderr, "Failed to create texture: %s\n", SDL_GetError());
    return tex;
}

void SDLRenderer::draw_image(SDL_Texture* tex, int x, int y, bool centered) {
    if (!tex) return;
    int w, h;
    SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
    SDL_Rect dst = {
        centered ? x - w / 2 : x,
        centered ? y - h / 2 : y,
        w, h
    };
    SDL_RenderCopy(renderer, tex, nullptr, &dst);
}

void SDLRenderer::draw_image_rect(SDL_Texture* tex, int x, int y, int w, int h) {
    if (!tex) return;
    SDL_Rect dst = {x, y, w, h};
    SDL_RenderCopy(renderer, tex, nullptr, &dst);
}

// ─────────────────────────────────────────────────────────────────────────────
// Text texture caching — avoids TTF_RenderText_Solid + CreateTexture every frame
// ─────────────────────────────────────────────────────────────────────────────

SDL_Texture* SDLRenderer::create_text_texture(TTF_Font* f, const std::string& text, SDL_Color color) {
    if (!f || text.empty()) return nullptr;
    SDL_Surface* surf = TTF_RenderText_Solid(f, text.c_str(), color);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    return tex;
}

void SDLRenderer::draw_cached_text(SDL_Texture* tex, int x, int y, bool centered) {
    if (!tex) return;
    int w, h;
    SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
    SDL_Rect dst = {centered ? x - w / 2 : x, y, w, h};
    SDL_RenderCopy(renderer, tex, nullptr, &dst);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame update / render
// ─────────────────────────────────────────────────────────────────────────────

void SDLRenderer::update_frame(const void* data, int width, int height, int pitch) {
    (void)width; (void)height;
    if (texture) SDL_UpdateTexture(texture, nullptr, data, pitch);
}

void SDLRenderer::render_frame() {
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, nullptr, &dst_rect);
}

void SDLRenderer::render() {
    render_frame();
    SDL_RenderPresent(renderer);
}

void SDLRenderer::present() {
    SDL_RenderPresent(renderer);
}
