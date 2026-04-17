#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_image.h>
#include <string>

class SDLRenderer {
public:
    SDLRenderer();
    ~SDLRenderer();

    bool init(int window_width, int window_height, int core_width, int core_height);
    void destroy();

    void update_frame(const void* data, int width, int height, int pitch);
    void render_frame();  // Renders just the emulator frame to back buffer
    void render();        // Legacy - renders frame + presents
    void present();       // Presents the back buffer

    // Font loading — call for each size you need
    bool load_font(const std::string& font_path, int size);
    bool load_font_large(const std::string& font_path, int size);
    bool load_font_small(const std::string& font_path, int size);

    // Text rendering (normal / large / small)
    void draw_text(const std::string& text, int x, int y, SDL_Color color, bool centered = false);
    void draw_text_large(const std::string& text, int x, int y, SDL_Color color, bool centered = false);
    void draw_text_small(const std::string& text, int x, int y, SDL_Color color, bool centered = false);

    // Drop-shadow variants
    void draw_text_shadow(const std::string& text, int x, int y, SDL_Color color, bool centered = false);
    void draw_text_shadow_large(const std::string& text, int x, int y, SDL_Color color, bool centered = false);
    void draw_text_shadow_small(const std::string& text, int x, int y, SDL_Color color, bool centered = false);

    // Text measurement
    int get_text_width(const std::string& text);
    int get_text_width_large(const std::string& text);
    int get_text_width_small(const std::string& text);

    // Primitive drawing
    void fill_rect(int x, int y, int w, int h, SDL_Color color);
    void draw_rect_outline(int x, int y, int w, int h, SDL_Color color);
    void draw_line(int x1, int y1, int x2, int y2, SDL_Color color);

    // Image loading / drawing
    SDL_Texture* load_image(const std::string& path);
    void draw_image(SDL_Texture* texture, int x, int y, bool centered = false);
    void draw_image_rect(SDL_Texture* texture, int x, int y, int w, int h);

    // Text texture caching — create once, draw many times without re-rasterizing
    SDL_Texture* create_text_texture(TTF_Font* font, const std::string& text, SDL_Color color);
    void draw_cached_text(SDL_Texture* tex, int x, int y, bool centered = false);

    // Accessors
    SDL_Window*   get_window()   const { return window; }
    SDL_Renderer* get_renderer() const { return renderer; }
    TTF_Font*     get_font()       const { return font; }
    TTF_Font*     get_font_large() const { return font_large; }
    TTF_Font*     get_font_small() const { return font_small; }
    int get_window_width()  const { return window_width; }
    int get_window_height() const { return window_height; }

private:
    // Internal helper used by all draw_text* variants
    void render_text_impl(TTF_Font* f, const std::string& text,
                          int x, int y, SDL_Color color, bool centered);

    SDL_Window*   window;
    SDL_Renderer* renderer;
    SDL_Texture*  texture;

    TTF_Font* font;        // medium — loaded by load_font()
    TTF_Font* font_large;  // large  — loaded by load_font_large()
    TTF_Font* font_small;  // small  — loaded by load_font_small()

    int window_width;
    int window_height;
    int core_width;
    int core_height;
    SDL_Rect dst_rect;
};
