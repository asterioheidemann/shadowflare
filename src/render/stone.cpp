#include "render/stone.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sf {

namespace {

struct Colour {
    float r = 0, g = 0, b = 0;
    Colour operator*(float k) const { return {r * k, g * k, b * k}; }
};
constexpr Colour kStone{42, 40, 47}, kIron{50, 48, 49}, kBronze{160, 124, 66}, kHollow{24, 20, 24}, kPlate{56, 50, 50};

// The same number from 0 to 1 for the same place, on every machine.
float chance(int x, int y, unsigned seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffff) / 65535.0f;
}

class Carving {
public:
    Carving(int w, int h) : w_(w), h_(h), height_(size()), colour_(size()) {}

    // Smooth noise from 0 to 1, in blotches of about `scale` pixels.
    std::vector<float> noise(int scale, int octaves, unsigned seed) const {
        std::vector<float> out(size());
        float amount = 1, total = 0;
        for (int o = 0; o < octaves; ++o, amount /= 2) {
            const int step = std::max(1, scale >> o);
            const auto s = seed * 16 + static_cast<unsigned>(o);
            for (int y = 0; y < h_; ++y) {
                const float fy = smooth(static_cast<float>(y % step) / static_cast<float>(step));
                for (int x = 0; x < w_; ++x) {
                    const float fx = smooth(static_cast<float>(x % step) / static_cast<float>(step));
                    const int cx = x / step, cy = y / step;
                    const float top = std::lerp(chance(cx, cy, s), chance(cx + 1, cy, s), fx);
                    const float bottom = std::lerp(chance(cx, cy + 1, s), chance(cx + 1, cy + 1, s), fx);
                    out[at(x, y)] += amount * std::lerp(top, bottom, fy);
                }
            }
            total += amount;
        }
        for (float& v : out) v /= total;
        return out;
    }

    void stone() {
        const auto blotch = noise(48, 4, 1), grain = noise(6, 2, 2), vein = noise(28, 3, 3);
        for (std::size_t i = 0; i < size(); ++i) {
            const float crack = std::clamp(1 - std::abs(vein[i] - 0.5f) * 40, 0.0f, 1.0f) * 0.35f;
            colour_[i] = kStone * (0.8f + 0.4f * blotch[i] + 0.15f * (grain[i] - 0.5f) - crack);
            height_[i] = 0.6f * grain[i] + 0.8f * blotch[i] - 2 * crack;
        }
    }

    void frame() {
        const auto rust = noise(10, 3, 4);
        for (int y = 0; y < h_; ++y) {
            for (int x = 0; x < w_; ++x) {
                const int edge = std::min({x, y, w_ - 1 - x, h_ - 1 - y});
                if (edge < 6) {
                    colour_[at(x, y)] = kIron * (0.75f + 0.5f * rust[at(x, y)]);
                    height_[at(x, y)] += 6 * std::min(1.0f, static_cast<float>(edge + 1) / 4);
                } else if (edge == 7) {
                    colour_[at(x, y)] = kBronze * 0.9f;
                    height_[at(x, y)] += 2.5f;
                }
            }
        }
        studs(w_, [&](int x) { boss(x, 3, 2); boss(x, h_ - 4, 2); });
        studs(h_, [&](int y) { boss(3, y, 2); boss(w_ - 4, y, 2); });
        for (const int x : {5, w_ - 6}) {
            for (const int y : {5, h_ - 6}) boss(x, y, 4.5f);
        }
    }

    void part(const StonePart& p) {
        switch (p.kind) {
            case StonePart::Kind::Well:
                lip(p.at, 0.75f);
                floor(p.at, kHollow, -4, 2.5f, kCoarse);
                break;
            case StonePart::Kind::Plate:
                lip(p.at, 0.95f);
                floor(p.at, kPlate, 2.5f, 3, kFine);
                break;
        }
    }

    SpriteBank::Picture picture() const {
        SpriteBank::Picture out;
        out.width = w_;
        out.height = h_;
        out.argb.resize(size());
        for (int y = 0; y < h_; ++y) {
            for (int x = 0; x < w_; ++x) {
                const float gx = slope(at(std::max(x - 1, 0), y), at(std::min(x + 1, w_ - 1), y));
                const float gy = slope(at(x, std::max(y - 1, 0)), at(x, std::min(y + 1, h_ - 1)));
                const Colour c = colour_[at(x, y)] * std::clamp(1 - 0.18f * (gx + gy), 0.35f, 1.6f);
                auto byte = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 255.0f)); };
                out.argb[at(x, y)] = 0xff000000u | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
            }
        }
        return out;
    }

private:
    std::size_t size() const { return static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_); }
    std::size_t at(int x, int y) const { return static_cast<std::size_t>(y * w_ + x); }
    static float smooth(float t) { return t * t * (3 - 2 * t); }
    float slope(std::size_t before, std::size_t after) const { return (height_[after] - height_[before]) / 2; }

    // Evenly spaced along a side, clear of the corners.
    template <typename Draw>
    static void studs(int length, Draw draw) {
        const int gaps = std::max(1, (length - 52) / 36);
        for (int i = 0; i <= gaps; ++i) draw(26 + (length - 53) * i / gaps);
    }

    void boss(int cx, int cy, float r) {
        const int reach = static_cast<int>(std::ceil(r));
        for (int y = std::max(0, cy - reach); y <= std::min(h_ - 1, cy + reach); ++y) {
            for (int x = std::max(0, cx - reach); x <= std::min(w_ - 1, cx + reach); ++x) {
                const float d = std::hypot(static_cast<float>(x - cx), static_cast<float>(y - cy)) / r;
                const float bump = 1 - d * d;
                if (bump <= 0) continue;
                height_[at(x, y)] += 5 * std::sqrt(bump);
                colour_[at(x, y)] = kBronze * (0.7f + 0.3f * bump);
            }
        }
    }

    // Two pixels of raised bronze round a part.
    void lip(const SDL_Rect& r, float bright) {
        for (int y = std::max(0, r.y - 2); y < std::min(h_, r.y + r.h + 2); ++y) {
            for (int x = std::max(0, r.x - 2); x < std::min(w_, r.x + r.w + 2); ++x) {
                if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) continue;
                colour_[at(x, y)] = kBronze * bright;
                height_[at(x, y)] += 1.5f;
            }
        }
    }

    void floor(const SDL_Rect& r, const Colour& c, float raised, float bevel, int blotches) {
        auto& tone = blotches == kFine ? fine_ : coarse_;
        if (tone.empty()) tone = noise(blotches, 2, 5);
        for (int y = std::max(0, r.y); y < std::min(h_, r.y + r.h); ++y) {
            for (int x = std::max(0, r.x); x < std::min(w_, r.x + r.w); ++x) {
                const int edge = std::min({x - r.x, y - r.y, r.x + r.w - 1 - x, r.y + r.h - 1 - y});
                colour_[at(x, y)] = c * (0.8f + 0.4f * tone[at(x, y)]);
                height_[at(x, y)] += raised * std::min(1.0f, static_cast<float>(edge + 1) / bevel);
            }
        }
    }

    static constexpr int kCoarse = 16, kFine = 10;
    int w_, h_;
    std::vector<float> coarse_, fine_;  // the parts' floors
    std::vector<float> height_;
    std::vector<Colour> colour_;
};

}  // namespace

bool sameStone(const StoneWindow& a, const StoneWindow& b) {
    return a.width == b.width && a.height == b.height &&
           std::ranges::equal(a.parts, b.parts, [](const StonePart& p, const StonePart& q) {
               return p.kind == q.kind && SDL_RectEquals(&p.at, &q.at);
           });
}

SpriteBank::Picture carveStone(const StoneWindow& window) {
    if (window.width <= 0 || window.height <= 0) return {};
    Carving c(window.width, window.height);
    c.stone();
    c.frame();
    for (const auto& p : window.parts) c.part(p);
    return c.picture();
}

}  // namespace sf
