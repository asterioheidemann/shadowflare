#pragma once

#include <SDL.h>

namespace sf {

// While it lives, drawing goes to `target`. Afterwards it goes where it
// went before, at the same scale and place: SDL puts those back by itself
// only for the window, not for a texture.
class RenderTo {
public:
    RenderTo(SDL_Renderer* renderer, SDL_Texture* target) : renderer_(renderer), was_(SDL_GetRenderTarget(renderer)) {
        if (was_) {
            SDL_RenderGetScale(renderer_, &scaleX_, &scaleY_);
            SDL_RenderSetScale(renderer_, 1, 1);
            SDL_RenderGetViewport(renderer_, &viewport_);
            SDL_RenderSetScale(renderer_, scaleX_, scaleY_);
        }
        ok_ = SDL_SetRenderTarget(renderer_, target) == 0;
    }
    ~RenderTo() {
        SDL_SetRenderTarget(renderer_, was_);
        if (was_) {
            SDL_RenderSetScale(renderer_, 1, 1);
            SDL_RenderSetViewport(renderer_, &viewport_);
            SDL_RenderSetScale(renderer_, scaleX_, scaleY_);
        }
    }
    RenderTo(const RenderTo&) = delete;
    RenderTo& operator=(const RenderTo&) = delete;
    bool ok() const { return ok_; }

private:
    SDL_Renderer* renderer_;
    SDL_Texture* was_;
    float scaleX_ = 1, scaleY_ = 1;
    SDL_Rect viewport_{};
    bool ok_ = false;
};

}  // namespace sf
