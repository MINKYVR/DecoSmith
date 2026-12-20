#pragma once
// DecoSmith painter: turns a structure + a recipe into Geometry Dash decoration objects.
// Plain C++ on purpose (no Geode / cocos) so it can be tested outside the game.
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace deco {

struct P { float x = 0, y = 0; };
struct RGB {
    float r = 0, g = 0, b = 0; // 0..1
};
inline RGB rgb(int r, int g, int b) { return {r / 255.f, g / 255.f, b / 255.f}; }
inline RGB mix(RGB a, RGB b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline RGB shade(RGB c, float f) {
    return f <= 1 ? RGB{c.r * f, c.g * f, c.b * f} : mix(c, {1, 1, 1}, std::min(1.f, f - 1.f));
}
inline float luma(RGB c) { return .299f * c.r + .587f * c.g + .114f * c.b; }

struct HSV { float h = 0, s = 0, v = 0; };
inline HSV toHSV(RGB c) {
    float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}), d = mx - mn;
    HSV o{0, mx <= 0 ? 0 : d / mx, mx};
    if (d > 1e-5f) {
        if (mx == c.r) o.h = 60.f * std::fmod((c.g - c.b) / d, 6.f);
        else if (mx == c.g) o.h = 60.f * ((c.b - c.r) / d + 2.f);
        else o.h = 60.f * ((c.r - c.g) / d + 4.f);
    }
    if (o.h > 180) o.h -= 360;
    if (o.h < -180) o.h += 360;
    return o;
}

// ids: 211 = solid square 30x30, 693 = solid right triangle 30x30, 1764 = solid circle 8x8
enum Kind : int { Square = 211, Tri = 693, Circle = 1764 };
enum class Level : int { Back = -5, BackNear = -3, Behind = 3, Front = 5 }; // GD z layers B5, B4, B1, T1

struct Prim {
    Kind id = Square;
    float x = 0, y = 0, sx = 1, sy = 1, rot = 0;
    bool fx = false, fy = false, glow = false;
    RGB c;
    Level z = Level::Front;
    int order = 3;
    int prio = 1; // lower is kept first when the object limit bites
    float key = 0; // same priority: lower keys survive, so details thin out evenly
    int seq = 0;   // keeps the painted order for objects that share a z order
};

struct Shape {
    std::vector<P> pts; // convex, any winding
    bool hazard = false;
};

struct Overlay {
    std::string type;
    float amount = .5f;
    RGB c;
    bool hasColor = false;
};
struct MotifPart { Kind id; float x, y, w, h, rot; RGB c; }; // -0.5..0.5 box
struct Motif { std::string place = "fill"; float size = 24, chance = .5f; std::vector<MotifPart> parts; };

struct Recipe {
    std::string title = "Stone bricks";
    std::string material = "brick";
    RGB base = rgb(128, 116, 92), dark = rgb(48, 42, 34), light = rgb(186, 172, 138), accent = rgb(120, 200, 90);
    std::vector<Overlay> overlays;
    std::vector<Motif> motifs;
    std::string background = "mountains";
    RGB sky = rgb(40, 60, 110), ground = rgb(22, 30, 56);
    bool has(std::string const& t) const { return std::any_of(overlays.begin(), overlays.end(), [&](auto& o) { return o.type == t; }); }
};

struct Options {
    int limit = 500;
    bool overhang = true;
    uint32_t seed = 1;
    bool glow = true;
};
struct LevelOptions : Options {
    bool blocks = true, spikes = true, background = true, halos = true;
};

struct Result {
    std::vector<Prim> prims;
    int wanted = 0; // how many objects the full painting would have used
};

// ---------------------------------------------------------------- prompt -> recipe (works with no AI and no internet)
inline std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
inline bool hasWord(std::string const& s, std::initializer_list<char const*> ws) {
    for (auto w : ws) {
        std::string k = w;
        for (size_t i = s.find(k); i != std::string::npos; i = s.find(k, i + 1))
            if (i == 0 || !std::isalpha(static_cast<unsigned char>(s[i - 1]))) return true;
    }
    return false;
}
inline void palette(Recipe& r, RGB c) { r.base = c; r.dark = shade(c, .34f); r.light = mix(c, {1, 1, 1}, .38f); }
inline void addOverlay(Recipe& r, std::string t, float amount, RGB c) {
    for (auto& o : r.overlays) if (o.type == t) return;
    r.overlays.push_back({std::move(t), amount, c, true});
}

inline Recipe recipeFromPrompt(std::string const& prompt) {
    auto s = lower(prompt);
    Recipe r;
    r.title = prompt.empty() ? "Stone bricks" : prompt;
    auto mat = [&](char const* m, RGB c, RGB accent, char const* bg, RGB sky) {
        r.material = m; palette(r, c); r.accent = accent; r.background = bg; r.sky = sky; r.ground = shade(sky, .5f);
    };
    mat("brick", rgb(132, 118, 92), rgb(150, 210, 90), "mountains", rgb(48, 84, 150));
    if (hasWord(s, {"stone", "rock", "cobble", "ruin", "castle", "temple", "ancient", "dungeon"})) mat("stone", rgb(120, 124, 134), rgb(140, 200, 255), "pillars", rgb(44, 62, 104));
    if (hasWord(s, {"brick", "wall"})) { auto keep = r.background; mat("brick", hasWord(s, {"stone", "old", "castle", "moss"}) ? rgb(136, 122, 94) : rgb(158, 84, 66), rgb(150, 210, 90), keep.c_str(), rgb(46, 74, 128)); }
    if (hasWord(s, {"wood", "plank", "log", "tree", "oak", "cabin", "forest"})) mat("wood", rgb(134, 88, 52), rgb(120, 214, 96), "forest", rgb(38, 88, 96));
    if (hasWord(s, {"metal", "steel", "iron", "factory", "industrial", "machine", "robot", "mech"})) mat("metal", rgb(118, 128, 144), rgb(255, 176, 60), "gears", rgb(44, 48, 66));
    if (hasWord(s, {"crystal", "diamond", "amethyst", "quartz"})) { mat("crystal", rgb(126, 92, 226), rgb(120, 240, 255), "crystals", rgb(44, 26, 96)); addOverlay(r, "glow", .7f, r.accent); }
    if (hasWord(s, {"ice", "frozen", "glacier"})) { mat("crystal", rgb(120, 190, 236), rgb(220, 250, 255), "mountains", rgb(40, 96, 150)); addOverlay(r, "snow", .8f, rgb(240, 248, 255)); addOverlay(r, "icicles", .7f, rgb(190, 232, 255)); }
    if (hasWord(s, {"glass", "window"})) { mat("glass", rgb(110, 180, 216), rgb(255, 255, 255), "city", rgb(40, 70, 120)); }
    if (hasWord(s, {"neon", "cyber", "tech", "circuit", "synth", "retro", "futur", "hologram", "arcade"})) { mat("tech", rgb(34, 22, 66), rgb(255, 70, 190), "city", rgb(46, 14, 86)); r.light = rgb(70, 230, 255); addOverlay(r, "glow", .9f, r.accent); addOverlay(r, "outline", 1, r.accent); }
    if (hasWord(s, {"hell", "demon", "slaughter", "blood", "horror", "evil", "nightmare", "cursed"})) { mat("void", rgb(16, 3, 6), rgb(255, 44, 34), "spires", rgb(112, 4, 12)); r.light = rgb(150, 14, 20); addOverlay(r, "outline", 1, r.accent); addOverlay(r, "glow", .9f, r.accent); addOverlay(r, "cracks", .7f, rgb(190, 24, 26)); addOverlay(r, "runes", .5f, rgb(180, 20, 24)); }
    if (hasWord(s, {"lava", "magma", "volcan", "fire", "burn", "molten", "inferno"})) { mat("lava", rgb(62, 40, 40), rgb(255, 136, 30), "spires", rgb(96, 22, 8)); addOverlay(r, "glow", .7f, r.accent); addOverlay(r, "drip", .6f, rgb(255, 120, 24)); }
    if (hasWord(s, {"dirt", "soil", "mud", "grass", "hill", "garden", "nature", "jungle"})) { mat("dirt", rgb(118, 80, 52), rgb(110, 206, 84), "forest", rgb(80, 160, 214)); addOverlay(r, "grass", .9f, rgb(96, 190, 72)); }
    if (hasWord(s, {"sand", "desert", "egypt", "pyramid"})) mat("sand", rgb(216, 176, 108), rgb(80, 210, 220), "dunes", rgb(222, 140, 80));
    if (hasWord(s, {"scale", "dragon", "snake", "fish", "reptile"})) mat("scales", rgb(58, 134, 96), rgb(255, 210, 80), "spires", rgb(20, 52, 60));
    if (hasWord(s, {"candy", "cake", "sweet", "chocolate", "cookie"})) { mat("candy", rgb(255, 132, 180), rgb(255, 255, 255), "clouds", rgb(255, 170, 206)); r.light = rgb(255, 240, 246); addOverlay(r, "drip", .9f, hasWord(s, {"choc"}) ? rgb(106, 62, 40) : rgb(255, 246, 250)); }
    if (hasWord(s, {"cloud", "sky", "heaven", "angel"})) { mat("cloud", rgb(226, 236, 250), rgb(255, 224, 130), "clouds", rgb(90, 160, 235)); }
    if (hasWord(s, {"void", "shadow", "silhouette", "black", "minimal"}) && r.material == "brick") { mat("void", rgb(10, 10, 16), rgb(236, 240, 255), "mountains", rgb(70, 76, 110)); addOverlay(r, "outline", 1, r.accent); addOverlay(r, "glow", .7f, r.accent); }
    if (hasWord(s, {"space", "galaxy", "star", "cosmic", "moon", "planet"})) { r.background = "space"; r.sky = rgb(16, 12, 44); r.ground = rgb(8, 6, 24); }
    if (hasWord(s, {"city", "building", "urban"})) r.background = "city";
    if (hasWord(s, {"clock", "gear", "steampunk"})) { r.background = "gears"; if (r.material == "brick") mat("metal", rgb(150, 108, 62), rgb(255, 208, 110), "gears", rgb(70, 46, 34)); }

    // colours the player names win over the material's own
    static std::pair<char const*, RGB> const names[] = {
        {"red", rgb(206, 48, 48)}, {"crimson", rgb(170, 24, 48)}, {"orange", rgb(236, 130, 44)}, {"gold", rgb(232, 184, 66)}, {"yellow", rgb(240, 214, 76)},
        {"green", rgb(70, 170, 82)}, {"lime", rgb(150, 230, 70)}, {"teal", rgb(40, 160, 156)}, {"cyan", rgb(72, 214, 240)}, {"aqua", rgb(72, 214, 240)},
        {"blue", rgb(58, 104, 214)}, {"navy", rgb(30, 44, 104)}, {"purple", rgb(134, 72, 206)}, {"violet", rgb(150, 92, 226)}, {"pink", rgb(246, 124, 190)},
        {"magenta", rgb(226, 48, 178)}, {"brown", rgb(122, 80, 48)}, {"white", rgb(232, 236, 244)}, {"grey", rgb(128, 132, 142)}, {"gray", rgb(128, 132, 142)}, {"dark", rgb(0, 0, 0)}};
    std::vector<std::pair<size_t, RGB>> found;
    bool dark = false;
    for (auto& [n, c] : names)
        if (hasWord(s, {n})) { if (std::string(n) == "dark") dark = true; else found.push_back({s.find(n), c}); }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
    bool accentOnly = r.material == "tech" || r.material == "void" || r.material == "lava";
    if (!found.empty()) {
        if (accentOnly) {
            auto old = r.accent; r.accent = found[0].second; if (found.size() > 1) r.light = found[1].second;
            for (auto& o : r.overlays) if (std::abs(o.c.r - old.r) + std::abs(o.c.g - old.g) + std::abs(o.c.b - old.b) < .02f) o.c = r.accent;
        } else { palette(r, found[0].second); if (found.size() > 1) r.accent = found[1].second; }
        r.sky = mix(shade(found[0].second, .5f), r.sky, .35f); r.ground = shade(r.sky, .5f);
    }
    if (dark) { r.base = shade(r.base, .62f); r.dark = shade(r.dark, .6f); r.light = shade(r.light, .7f); r.sky = shade(r.sky, .55f); r.ground = shade(r.ground, .6f); }

    if (hasWord(s, {"moss", "overgrown", "mossy", "swamp"})) addOverlay(r, "moss", .65f, rgb(112, 148, 48));
    if (hasWord(s, {"old", "ancient", "ruin", "crack", "broken", "abandon", "weather"})) addOverlay(r, "cracks", .6f, shade(r.dark, .8f));
    if (hasWord(s, {"snow", "winter", "christmas", "frost"})) addOverlay(r, "snow", .9f, rgb(240, 247, 255));
    if (hasWord(s, {"icicle", "christmas", "frost"})) addOverlay(r, "icicles", .7f, rgb(190, 232, 255));
    if (hasWord(s, {"vine", "jungle", "ivy"})) addOverlay(r, "vines", .8f, rgb(70, 150, 60));
    if (hasWord(s, {"tree", "leaf", "leaves", "canopy"})) addOverlay(r, "canopy", .9f, found.empty() ? rgb(86, 168, 70) : r.accent);
    if (hasWord(s, {"flower", "spring", "garden"})) addOverlay(r, "flowers", .7f, rgb(255, 140, 190));
    if (hasWord(s, {"glow", "light", "shine", "bright", "neon", "magic"})) addOverlay(r, "glow", .8f, r.accent);
    if (hasWord(s, {"chain"})) addOverlay(r, "chains", .7f, rgb(150, 152, 164));
    if (hasWord(s, {"rune", "magic", "symbol", "glyph"})) addOverlay(r, "runes", .8f, r.accent);
    if (hasWord(s, {"gem", "jewel", "treasure"})) addOverlay(r, "gems", .7f, r.accent);
    if (hasWord(s, {"outline", "border"})) addOverlay(r, "outline", 1, r.accent);
    if (hasWord(s, {"drip", "slime", "melt", "goo"})) addOverlay(r, "drip", .8f, found.empty() ? rgb(120, 220, 80) : r.base);
    if (hasWord(s, {"rust"})) addOverlay(r, "moss", .5f, rgb(170, 88, 40));
    return r;
}

// ---------------------------------------------------------------- geometry
struct Span { float a, b; };
inline void mergeSpans(std::vector<Span>& v, float eps = .7f) {
    std::sort(v.begin(), v.end(), [](Span a, Span b) { return a.a < b.a; });
    std::vector<Span> o;
    for (auto s : v) {
        if (!o.empty() && s.a <= o.back().b + eps) o.back().b = std::max(o.back().b, s.b);
        else o.push_back(s);
    }
    v = std::move(o);
}
struct Edge { P a, b, n; float len() const { return std::hypot(b.x - a.x, b.y - a.y); } };

struct Body { // one connected structure
    std::vector<Shape> shapes;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    std::map<int, std::vector<int>> buckets;

    static void box(Shape const& s, float& a, float& b, float& c, float& d) {
        a = b = 1e9f; c = d = -1e9f;
        for (auto p : s.pts) { a = std::min(a, p.x); b = std::min(b, p.y); c = std::max(c, p.x); d = std::max(d, p.y); }
    }
    void index() {
        buckets.clear(); x0 = y0 = 1e9f; x1 = y1 = -1e9f;
        for (int i = 0; i < static_cast<int>(shapes.size()); i++) {
            float a, b, c, d; box(shapes[i], a, b, c, d);
            x0 = std::min(x0, a); y0 = std::min(y0, b); x1 = std::max(x1, c); y1 = std::max(y1, d);
            for (int k = static_cast<int>(std::floor((a - 1) / 60)); k <= static_cast<int>(std::floor((c + 1) / 60)); k++) buckets[k].push_back(i);
        }
    }
    bool inside(float x, float y) const {
        auto it = buckets.find(static_cast<int>(std::floor(x / 60)));
        if (it == buckets.end()) return false;
        for (int i : it->second) {
            auto& p = shapes[i].pts; bool pos = false, neg = false;
            for (size_t k = 0; k < p.size(); k++) {
                auto a = p[k], b = p[(k + 1) % p.size()];
                float cr = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
                if (cr > .01f) pos = true; else if (cr < -.01f) neg = true;
            }
            if (!(pos && neg)) return true;
        }
        return false;
    }
    bool insideDisc(float x, float y, float r) const {
        for (int k = 0; k < 6; k++) { float a = k * 1.0472f; if (!inside(x + std::cos(a) * r, y + std::sin(a) * r)) return false; }
        return true;
    }
    std::vector<Span> at(float y) const {
        std::vector<Span> o;
        for (auto& s : shapes) {
            float lo = 1e9f, hi = -1e9f;
            for (size_t k = 0; k < s.pts.size(); k++) {
                auto a = s.pts[k], b = s.pts[(k + 1) % s.pts.size()];
                if ((a.y <= y && b.y >= y) || (a.y >= y && b.y <= y)) {
                    if (std::abs(a.y - b.y) < 1e-4f) { lo = std::min({lo, a.x, b.x}); hi = std::max({hi, a.x, b.x}); }
                    else { float x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y); lo = std::min(lo, x); hi = std::max(hi, x); }
                }
            }
            if (hi > lo + .05f) o.push_back({lo, hi});
        }
        mergeSpans(o);
        return o;
    }
    std::vector<Edge> outline() const {
        std::vector<Edge> o;
        for (auto& s : shapes) {
            P c; for (auto p : s.pts) { c.x += p.x / s.pts.size(); c.y += p.y / s.pts.size(); }
            for (size_t k = 0; k < s.pts.size(); k++) {
                auto a = s.pts[k], b = s.pts[(k + 1) % s.pts.size()];
                float l = std::hypot(b.x - a.x, b.y - a.y); if (l < .5f) continue;
                P u{(b.x - a.x) / l, (b.y - a.y) / l}, n{u.y, -u.x};
                if ((c.x - a.x) * n.x + (c.y - a.y) * n.y > 0) { n = {-n.x, -n.y}; std::swap(a, b); u = {-u.x, -u.y}; }
                int m = std::max(1, static_cast<int>(std::round(l / 5))); int st = -1;
                for (int i = 0; i <= m; i++) {
                    bool open = false;
                    if (i < m) { float t = (i + .5f) / m * l; open = !inside(a.x + u.x * t + n.x * 1.2f, a.y + u.y * t + n.y * 1.2f); }
                    if (open && st < 0) st = i;
                    if (!open && st >= 0) {
                        float t0 = l * st / m, t1 = l * i / m;
                        o.push_back({{a.x + u.x * t0, a.y + u.y * t0}, {a.x + u.x * t1, a.y + u.y * t1}, n}); st = -1;
                    }
                }
            }
        }
        // join collinear neighbours
        bool again = true;
        while (again && o.size() < 4000) {
            again = false;
            std::map<std::pair<int, int>, size_t> heads;
            for (size_t i = 0; i < o.size(); i++) heads[{static_cast<int>(std::round(o[i].a.x)), static_cast<int>(std::round(o[i].a.y))}] = i;
            std::vector<char> dead(o.size(), 0);
            for (size_t i = 0; i < o.size(); i++) {
                if (dead[i]) continue;
                auto it = heads.find({static_cast<int>(std::round(o[i].b.x)), static_cast<int>(std::round(o[i].b.y))});
                if (it == heads.end() || it->second == i || dead[it->second]) continue;
                auto& e = o[it->second];
                if (e.n.x * o[i].n.x + e.n.y * o[i].n.y > .999f) { o[i].b = e.b; dead[it->second] = 1; again = true; }
            }
            std::vector<Edge> k; for (size_t i = 0; i < o.size(); i++) if (!dead[i]) k.push_back(o[i]);
            o = std::move(k);
        }
        return o;
    }
};

// ---------------------------------------------------------------- brush
struct Brush {
    std::vector<Prim>& out;
    std::mt19937 rng;
    Level z = Level::Front;
    explicit Brush(std::vector<Prim>& o, uint32_t seed) : out(o), rng(seed) {}
    float u(float a, float b) { return a + (b - a) * static_cast<float>(rng() % 10000) / 10000.f; }
    bool chance(float p) { return u(0, 1) < p; }
    Prim& push(Kind id, float x, float y, float sx, float sy, float rot, RGB c, int order, int prio) {
        Prim p; p.id = id; p.x = x; p.y = y; p.sx = sx; p.sy = sy; p.rot = rot; p.c = c; p.z = z; p.order = order; p.prio = prio; p.key = u(0, 1);
        out.push_back(p); return out.back();
    }
    void rect(float x0, float y0, float x1, float y1, RGB c, int order, int prio) {
        if (x1 - x0 < .25f || y1 - y0 < .25f) return;
        push(Square, (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 30, (y1 - y0) / 30, 0, c, order, prio);
    }
    Prim& bar(float x, float y, float w, float h, float rot, RGB c, int order, int prio) { return push(Square, x, y, w / 30, h / 30, rot, c, order, prio); }
    Prim& line(P a, P b, float w, RGB c, int order, int prio) {
        float l = std::hypot(b.x - a.x, b.y - a.y);
        return bar((a.x + b.x) / 2, (a.y + b.y) / 2, w, l + w * .3f, std::atan2(b.x - a.x, b.y - a.y) * 57.2958f, c, order, prio);
    }
    Prim& disc(float x, float y, float r, RGB c, int order, int prio) { return push(Circle, x, y, r / 4, r / 4, 0, c, order, prio); }
    // right angle at bottom-right, or mirrored
    void wedge(float x0, float y0, float x1, float y1, bool fx, bool fy, RGB c, int order, int prio) {
        if (x1 - x0 < .4f || y1 - y0 < .4f) return;
        auto& p = push(Tri, (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 30, (y1 - y0) / 30, 0, c, order, prio); p.fx = fx; p.fy = fy;
    }
    // symmetric spike from base centre to tip
    void shard(P b, P t, float w, RGB c, int order, int prio) {
        float dx = t.x - b.x, dy = t.y - b.y, h = std::hypot(dx, dy); if (h < .5f) return;
        float rot = std::atan2(dx, dy) * 57.2958f; P v{dx / h, dy / h}, p{v.y, -v.x}; P m{(b.x + t.x) / 2, (b.y + t.y) / 2};
        push(Tri, m.x - p.x * w / 4, m.y - p.y * w / 4, w / 60, h / 30, rot, c, order, prio);
        push(Tri, m.x + p.x * w / 4, m.y + p.y * w / 4, w / 60, h / 30, rot, c, order, prio).fx = true;
    }
    void glowDisc(float x, float y, float r, RGB c, int n, int order, int prio) {
        for (int k = 1; k <= n; k++) disc(x, y, r * std::pow(static_cast<float>(k) / n, 1.25f), c, order, prio).glow = true;
    }
};

// ---------------------------------------------------------------- one structure
// z orders inside T1: 3 base, 4 body, 5 light, 6 detail, 7-8 overlay, 9 outline (portals sit at 10)
inline void paintBody(Body const& b, Recipe const& r, Options const& o, float share, Brush& k) {
    float area = 0; for (auto& s : b.shapes) { float x0, y0, x1, y1; Body::box(s, x0, y0, x1, y1); area += (x1 - x0) * (y1 - y0); }
    float blocks = std::max(1.f, area / 900.f), per = share / blocks; // objects available per block
    auto v = [&](RGB c, float a) { return shade(c, 1 + k.u(-a, a)); };
    // base coat, with neighbouring rectangles merged
    struct R4 { float x0, y0, x1, y1; };
    std::vector<R4> rects;
    for (auto& s : b.shapes) {
        float x0, y0, x1, y1; Body::box(s, x0, y0, x1, y1);
        bool box4 = s.pts.size() == 4; if (box4) for (auto p : s.pts) if ((std::abs(p.x - x0) > .1f && std::abs(p.x - x1) > .1f) || (std::abs(p.y - y0) > .1f && std::abs(p.y - y1) > .1f)) box4 = false;
        if (box4) { rects.push_back({x0, y0, x1, y1}); continue; }
        if (s.pts.size() == 3) {
            int n = 0; float cx = 0; for (auto p : s.pts) { if (std::abs(p.x - x0) < .1f) n++; }
            bool axis = false; // has an axis-aligned right angle?
            for (int i = 0; i < 3; i++) {
                auto p = s.pts[i], q = s.pts[(i + 1) % 3], w = s.pts[(i + 2) % 3];
                bool pq = std::abs(p.x - q.x) < .1f || std::abs(p.y - q.y) < .1f, pw = std::abs(p.x - w.x) < .1f || std::abs(p.y - w.y) < .1f;
                if (pq && pw) { axis = true; k.wedge(x0, y0, x1, y1, p.x < (x0 + x1) / 2, p.y > (y0 + y1) / 2, r.dark, 3, 0); break; }
            }
            if (!axis) { // isosceles spike: base is the longest axis-aligned side
                P t{}, m{}; float w = 0;
                for (int i = 0; i < 3; i++) { auto p = s.pts[i], q = s.pts[(i + 1) % 3]; float l = std::hypot(p.x - q.x, p.y - q.y); if ((std::abs(p.y - q.y) < .1f || std::abs(p.x - q.x) < .1f) && l > w) { w = l; m = {(p.x + q.x) / 2, (p.y + q.y) / 2}; t = s.pts[(i + 2) % 3]; } }
                if (w > 0) k.shard(m, t, w, r.dark, 3, 0);
            }
            (void)n; (void)cx;
        }
    }
    auto mergeAxis = [&](bool horizontal) {
        std::sort(rects.begin(), rects.end(), [&](R4 a, R4 c) { return horizontal ? std::tie(a.y0, a.y1, a.x0) < std::tie(c.y0, c.y1, c.x0) : std::tie(a.x0, a.x1, a.y0) < std::tie(c.x0, c.x1, c.y0); });
        std::vector<R4> m;
        for (auto q : rects) {
            if (!m.empty()) {
                auto& l = m.back();
                if (horizontal && std::abs(l.y0 - q.y0) < .1f && std::abs(l.y1 - q.y1) < .1f && q.x0 <= l.x1 + .6f) { l.x1 = std::max(l.x1, q.x1); continue; }
                if (!horizontal && std::abs(l.x0 - q.x0) < .1f && std::abs(l.x1 - q.x1) < .1f && q.y0 <= l.y1 + .6f) { l.y1 = std::max(l.y1, q.y1); continue; }
            }
            m.push_back(q);
        }
        rects = std::move(m);
    };
    mergeAxis(true); mergeAxis(false);
    RGB coat = r.material == "lava" ? r.accent : r.material == "void" || r.material == "tech" ? r.base : r.material == "cloud" ? r.base : r.dark;
    for (auto& q : rects) for (float x = q.x0; x < q.x1 - .1f; x += 240) k.rect(x, q.y0, std::min(q.x1, x + 240), q.y1, coat, 3, 0);
    for (auto& p : k.out) if (p.order == 3 && p.prio == 0 && p.id == Tri) p.c = coat;

    // rows of material
    bool rich = per > 14, poor = per < 5;
    std::string const& m = r.material;
    float rowH = m == "metal" || m == "crystal" || m == "glass" || m == "tech" || m == "void" || m == "candy" ? 30.f : m == "sand" ? 6.f : poor ? 15.f : 10.f;
    if (m == "sand" && poor) rowH = 10;
    float gap = m == "void" || m == "tech" || m == "sand" || m == "candy" || m == "cloud" ? 0.f : m == "metal" ? 1.f : .8f;
    auto unit = [&](float x0, float y0, float x1, float y1, int row, int col) { // one brick / plank / panel
        float w = x1 - x0, h = y1 - y0; if (w < 1.2f) return;
        float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        if (m == "brick" || m == "stone" || m == "lava") {
            RGB c = v(m == "stone" && k.chance(.25f) ? mix(r.base, r.light, .25f) : r.base, .13f);
            k.rect(x0, y0, x1, y1, c, 4, 1);
            k.rect(x0, y1 - h * .2f, x1, y1, shade(c, 1.2f), 5, 3); k.rect(x0, y0, x1, y0 + h * .22f, shade(c, .74f), 5, 2);
            if (m != "brick" || rich) k.rect(x0, y0, x0 + 1.4f, y1, shade(c, 1.1f), 5, 5);
            if (m != "brick" && w > 8) { k.wedge(x1 - 3, y1 - 3, x1, y1, false, true, coat, 6, 4); k.wedge(x0, y0, x0 + 3, y0 + 3, true, false, coat, 6, 4); }
            if (k.chance(.3f)) k.disc(k.u(x0 + w * .2f, x1 - w * .2f), cy + k.u(-h, h) * .18f, k.u(.6f, 1.3f), shade(c, .7f), 6, 6);
        } else if (m == "wood") {
            RGB c = v(r.base, .14f); k.rect(x0, y0, x1, y1, c, 4, 1); k.rect(x0, y1 - 1.5f, x1, y1, shade(c, 1.18f), 5, 2); k.rect(x0, y0, x1, y0 + 1.5f, shade(c, .66f), 5, 2);
            for (int i = 0; i < 2; i++) { float a = k.u(x0, x0 + w * .5f), l = k.u(w * .2f, w * .5f); k.rect(a, cy + (i ? 1.6f : -1.4f), std::min(x1, a + l), cy + (i ? 2.2f : -.8f), shade(c, .76f), 6, 4); }
            if (w > 14) for (float nx : {x0 + 2.6f, x1 - 2.6f}) k.disc(nx, cy, .9f, shade(r.dark, .7f), 6, 5);
        } else if (m == "metal") {
            RGB c = v(r.base, .08f); k.rect(x0, y0, x1, y1, c, 4, 1); k.rect(x0, y1 - 1.6f, x1, y1, shade(c, 1.3f), 5, 2); k.rect(x0, y0, x0 + 1.6f, y1, shade(c, 1.15f), 5, 3); k.rect(x0, y0, x1, y0 + 1.6f, shade(c, .6f), 5, 2); k.rect(x1 - 1.6f, y0, x1, y1, shade(c, .7f), 5, 3);
            if (w > 18 && h > 18) {
                for (float nx : {x0 + 4.4f, x1 - 4.4f}) for (float ny : {y0 + 4.4f, y1 - 4.4f}) k.disc(nx, ny, 1.3f, shade(c, .5f), 6, 4);
                if ((row + col) % 3 == 0) for (int i = -1; i <= 1; i++) k.rect(cx - 7, cy + i * 4 - 1, cx + 7, cy + i * 4 + 1, shade(c, .48f), 6, 3);
                else if ((row + col) % 3 == 1) { k.rect(cx - 6, cy - 6, cx + 6, cy + 6, shade(c, .82f), 5, 3); k.disc(cx, cy, 2, r.accent, 6, 3); }
            }
        } else if (m == "crystal" || m == "glass") {
            RGB c = v(r.base, .12f); k.rect(x0, y0, x1, y1, c, 4, 1);
            if (m == "crystal") {
                bool f = (row + col) & 1; k.wedge(x0, y0, x1, y1, f, false, v(mix(r.base, r.dark, .45f), .1f), 5, 1); k.wedge(x0 + w * (f ? 0 : .35f), y0 + h * .45f, x0 + w * (f ? .65f : 1), y1, !f, true, mix(r.base, r.light, .55f), 5, 2);
                k.line({x0 + 2, y0 + h * .6f}, {x0 + w * .4f, y1 - 2}, 1, mix(r.light, {1, 1, 1}, .5f), 6, 4);
            } else { k.rect(x0 + 2, y0 + 2, x1 - 2, y1 - 2, mix(r.base, r.light, .25f), 5, 2); k.bar(cx - 3, cy, 3.4f, std::min(w, h) * .74f, 40, mix(r.light, {1, 1, 1}, .5f), 6, 2); k.bar(cx + 3.4f, cy, 1.4f, std::min(w, h) * .74f, 40, r.light, 6, 3); }
        } else if (m == "tech") {
            if (w > 20) {
                k.rect(x0 + 3, y0 + 3, x1 - 3, y1 - 3, mix(r.base, r.light, .07f), 4, 2);
                int t = static_cast<int>(k.u(0, 4));
                if (t == 0) { k.rect(cx - 8, cy - .6f, cx + 3, cy + .6f, mix(r.base, r.light, .6f), 5, 3); k.rect(cx + 2, cy - .6f, cx + 3.2f, cy + 8, mix(r.base, r.light, .6f), 5, 3); k.disc(cx + 2.6f, cy + 8, 1.8f, r.light, 6, 3); }
                else if (t == 1) for (int i = 0; i < 3; i++) k.rect(cx - 8, cy - 5 + i * 5, cx - 8 + k.u(5, 16), cy - 3.8f + i * 5, mix(r.base, i == 1 ? r.accent : r.light, .6f), 5, 3);
                else if (t == 2) { k.bar(cx, cy, 12, 12, 45, mix(r.base, r.accent, .55f), 5, 3); k.bar(cx, cy, 9.4f, 9.4f, 45, mix(r.base, r.light, .07f), 6, 3); k.disc(cx, cy, 1.8f, r.accent, 7, 3); }
            }
        } else if (m == "void") {
            if (w > 20 && k.chance(.7f)) k.shard({cx, y1 - 3}, {cx + k.u(-3, 3), cy + k.u(-4, 5)}, 18, mix(r.base, r.light, .32f), 4, 3);
        } else if (m == "candy") {
            int n = std::max(1, static_cast<int>(std::round(w / 7.5f)));
            for (int i = 0; i < n; i++) k.rect(x0 + w * i / n, y0, x0 + w * (i + 1) / n, y1, (i + static_cast<int>(std::floor(x0 / 7.5f))) & 1 ? r.light : r.base, 4, 1);
        } else if (m == "sand") {
            RGB c = mix(r.base, row % 3 == 0 ? r.light : r.dark, row % 3 == 0 ? .35f : row % 3 == 1 ? .06f : .16f); k.rect(x0, y0, x1, y1, v(c, .04f), 4, 1);
        } else if (m == "cloud") {
            k.rect(x0, y0, x1, y1, r.base, 4, 1);
        } else if (m == "dirt") {
            k.rect(x0 - gap, y0 - gap, x1 + gap, y1 + gap, v(r.base, .06f), 4, 1);
            if (k.chance(.5f)) k.disc(k.u(x0 + 2, x1 - 2), cy, k.u(1.2f, 2.6f), shade(r.base, k.chance(.5f) ? .68f : 1.16f), 5, 3);
        } else if (m == "scales") {
            k.rect(x0 - gap, y0 - gap, x1 + gap, y1 + gap, shade(r.base, .7f), 4, 1);
        }
    };
    auto corner = [&](float x0, float y0, float x1, float y1, bool fx, bool fy, int row) {
        if (m == "void" || m == "tech") return;
        RGB c = m == "candy" ? (row & 1 ? r.light : r.base) : v(r.base, .12f);
        float g = gap; k.wedge(x0 + (fx ? 0 : g * 2), y0 + (fy ? g * 2 : 0), x1 - (fx ? g * 2 : 0), y1 - (fy ? 0 : g * 2), fx, fy, c, 4, 1);
        if (!fy) k.rect(fx ? x0 : x0 + (x1 - x0) * .2f, y0, fx ? x1 - (x1 - x0) * .2f : x1, y0 + (y1 - y0) * .16f, shade(c, .74f), 5, 4);
    };
    int row = 0;
    for (float y = b.y0; y < b.y1 - .5f; row++) {
        float h = rowH; if (m == "stone" && !poor) h = (row % 3 == 1) ? 8.f : 11.f;
        float ya = y, yb = std::min(b.y1, y + h); y = yb; if (yb - ya < 1) break;
        auto lo = b.at(ya + .06f), mi = b.at((ya + yb) / 2), hi = b.at(yb - .06f);
        for (auto s : mi) {
            // the full-height part is where all three samples overlap
            Span full = s; bool ok = true;
            for (auto* set : {&lo, &hi}) {
                bool hit = false; for (auto q : *set) if (q.b > full.a + .3f && q.a < full.b - .3f) { full.a = std::max(full.a, q.a); full.b = std::min(full.b, q.b); hit = true; break; }
                ok = ok && hit;
            }
            auto find = [&](std::vector<Span>& set) -> Span { for (auto q : set) if (q.b > s.a && q.a < s.b) return q; return {s.a, s.a}; };
            Span L = find(lo), H = find(hi);
            if (!ok || full.b - full.a < 1) { float c = (s.a + s.b) / 2; full = {c, c}; }
            if (L.b - L.a > .5f) { if (full.a - L.a > 1) corner(L.a, ya, full.a, yb, false, false, row); if (L.b - full.b > 1) corner(full.b, ya, L.b, yb, true, false, row); }
            if (H.b - H.a > .5f) { if (full.a - H.a > 1) corner(H.a, ya, full.a, yb, false, true, row); if (H.b - full.b > 1) corner(full.b, ya, H.b, yb, true, true, row); }
            if (full.b - full.a < 1) continue;
            if (m == "sand" || m == "cloud") { for (float x = full.a; x < full.b; x += 240) unit(x, ya, std::min(full.b, x + 240), yb, row, 0); continue; }
            float x = full.a; int col = 0;
            bool panel = rowH == 30.f;
            while (x < full.b - .5f) {
                float w = panel ? 30.f - std::fmod(std::fmod(x, 30.f) + 30.f, 30.f) : m == "wood" ? k.u(34, 80) : m == "stone" ? k.u(11, 27) : m == "dirt" || m == "scales" ? 30 : poor ? 30 : k.u(15, 25);
                if (!panel && col == 0 && (row & 1)) w *= .55f;
                if (full.b - (x + w) < (panel ? 1.f : 6.f)) w = full.b - x;
                unit(x + gap, ya + gap, x + w - gap, yb - gap, row, static_cast<int>(std::floor(x / 30))); x += w; col++;
            }
        }
    }
    if (m == "scales") {
        int q = 0; float st = poor ? 15.f : 10.f;
        for (float y = b.y1 - st * .5f; y > b.y0; y -= st * .72f, q++) for (float x = b.x0 + (q & 1 ? st * .5f : 0); x <= b.x1; x += st)
            if (b.insideDisc(x, y, st * .42f)) { k.disc(x, y, st * .56f, r.dark, 4, 1); k.disc(x, y + st * .07f, st * .48f, v(mix(r.base, r.light, k.u(0, .3f)), .1f), 4, 1); k.disc(x, y + st * .2f, st * .2f, r.light, 5, 3); }
    }

    auto edges = b.outline();
    auto top = [](Edge const& e) { return e.n.y > .45f; };
    auto bottom = [](Edge const& e) { return e.n.y < -.45f; };
    auto along = [&](Edge const& e, float step, auto&& f) { float l = e.len(); int n = std::max(1, static_cast<int>(std::round(l / step))); for (int i = 0; i < n; i++) { float t = (i + .5f) / n; f(P{e.a.x + (e.b.x - e.a.x) * t, e.a.y + (e.b.y - e.a.y) * t}, t); } };
    if (m == "cloud") for (auto& e : edges) along(e, 15, [&](P p, float) { float q = k.u(8, 13); if (o.overhang) { k.disc(p.x, p.y, q, r.base, 4, 1); k.disc(p.x - e.n.x * 4, p.y - e.n.y * 4 + 2, q * .7f, r.light, 5, 2); } });
    bool hasOutline = false;

    for (auto& ov : r.overlays) {
        auto const& t = ov.type; float a = std::clamp(ov.amount, 0.f, 1.f); RGB c = ov.hasColor ? ov.c : r.accent;
        if (t == "outline") {
            hasOutline = true;
            for (auto& e : edges) k.line({e.a.x - e.n.x * .9f, e.a.y - e.n.y * .9f}, {e.b.x - e.n.x * .9f, e.b.y - e.n.y * .9f}, 1.9f, c, 9, 0);
        } else if (t == "glow" && o.glow) {
            auto keep = k.z; k.z = Level::Behind;
            for (auto& e : edges) { int i = 0; for (float g : {5.f, 11.f, 20.f}) { if (!o.overhang) break; P p{(e.a.x + e.b.x) / 2 + e.n.x * g / 2, (e.a.y + e.b.y) / 2 + e.n.y * g / 2}; auto& q = k.bar(p.x, p.y, g, e.len(), std::atan2(e.b.x - e.a.x, e.b.y - e.a.y) * 57.2958f, c, 1, 2 + i++); q.glow = true; } }
            k.z = keep;
            for (auto& e : edges) if (top(e)) { auto& q = k.line({e.a.x - e.n.x * 4, e.a.y - e.n.y * 4}, {e.b.x - e.n.x * 4, e.b.y - e.n.y * 4}, 8, c, 8, 4); q.glow = true; }
        } else if (t == "moss") {
            auto blob = [&](float x, float y, float q, bool out) {
                for (int i = 0; i < (poor ? 3 : 6); i++) { float px = x + k.u(-q, q), py = y + k.u(-q, q) * .45f, pr = k.u(q * .26f, q * .5f); if ((out && o.overhang) || b.insideDisc(px, py, pr * .9f)) k.disc(px, py, pr, v(i & 1 ? c : shade(c, .78f), .1f), 7, i < 3 ? 2 : 4); }
            };
            for (auto& e : edges) if (top(e)) along(e, 17, [&](P p, float) { if (k.chance(a)) { blob(p.x, p.y - 2, k.u(5, 9), true); if (k.chance(.4f)) k.rect(p.x - 1, p.y - k.u(7, 13), p.x + 1, p.y - 1, shade(c, .84f), 7, 4); } });
            int n = static_cast<int>(blocks * a * .9f) + 1;
            for (int i = 0; i < n; i++) { float x = k.u(b.x0, b.x1), y = k.u(b.y0, b.y1); if (b.inside(x, y)) blob(x, y, k.u(5, 10), false); }
        } else if (t == "snow") {
            for (auto& e : edges) if (top(e)) {
                float d = o.overhang ? 1.5f : -2.2f; k.line({e.a.x + e.n.x * d, e.a.y + e.n.y * d}, {e.b.x + e.n.x * d, e.b.y + e.n.y * d}, 5, c, 7, 1);
                along(e, 9, [&](P p, float) { float q = k.u(2.6f, 4.8f); if (o.overhang) k.disc(p.x, p.y + e.n.y * 2, q, c, 7, 2); k.disc(p.x + k.u(-2, 2), p.y - 2, q * .72f, shade(c, .9f), 7, 3); });
            }
        } else if (t == "grass") {
            for (auto& e : edges) if (top(e)) {
                k.line({e.a.x - e.n.x * 2.2f, e.a.y - e.n.y * 2.2f}, {e.b.x - e.n.x * 2.2f, e.b.y - e.n.y * 2.2f}, 5.4f, c, 7, 1);
                along(e, 7, [&](P p, float) { if (o.overhang) k.shard({p.x, p.y - 1}, {p.x + k.u(-3, 3), p.y + k.u(3, 8)}, 3.6f, v(shade(c, 1.08f), .12f), 7, 2); k.shard({p.x + 2, p.y - 4}, {p.x + 2, p.y - k.u(7, 11)}, 5, shade(c, .84f), 7, 3); });
            }
        } else if (t == "icicles" || t == "drip" || t == "vines" || t == "chains") {
            if (t == "drip") { for (auto& e : edges) if (top(e)) { k.line({e.a.x - e.n.x * 2, e.a.y - e.n.y * 2}, {e.b.x - e.n.x * 2, e.b.y - e.n.y * 2}, 4.6f, c, 7, 1); along(e, 11, [&](P p, float) { float l = k.u(5, 16) * a; if (b.inside(p.x, p.y - l - 3)) { k.rect(p.x - 1.9f, p.y - l, p.x + 1.9f, p.y - 2, c, 7, 2); k.disc(p.x, p.y - l, 2.3f, c, 7, 2); k.disc(p.x - .7f, p.y - l + .6f, .7f, mix(c, {1, 1, 1}, .6f), 8, 5); } }); } }
            if (o.overhang && t != "drip") for (auto& e : edges) if (bottom(e)) along(e, t == "icicles" ? 8.f : 24.f, [&](P p, float) {
                if (!k.chance(a) || p.y < 4) return;
                float l = std::min(p.y, k.u(6, t == "icicles" ? 15.f : 34.f));
                if (t == "icicles") { k.shard(p, {p.x, p.y - l}, k.u(3, 5.5f), c, 7, 2); k.shard({p.x - .6f, p.y}, {p.x - .6f, p.y - l * .7f}, 1.4f, {1, 1, 1}, 8, 5); }
                else if (t == "vines") { k.rect(p.x - .7f, p.y - l, p.x + .7f, p.y, shade(c, .7f), 7, 2); for (float y = 4; y < l; y += 5) k.bar(p.x + (static_cast<int>(y) & 1 ? 2 : -2), p.y - y, 3.6f, 2.2f, static_cast<int>(y) & 1 ? 30 : -30, c, 8, 3); }
                else for (float y = 2; y < l; y += 5) k.bar(p.x, p.y - y, static_cast<int>(y / 5) & 1 ? 1.4f : 3.4f, 4.4f, 0, c, 7, 3);
            });
            if (t == "vines") for (auto& e : edges) if (top(e)) along(e, 14, [&](P p, float) { if (k.chance(a)) { float l = k.u(8, 22); if (b.inside(p.x, p.y - l)) { k.rect(p.x - .7f, p.y - l, p.x + .7f, p.y, shade(c, .7f), 7, 2); for (float y = 3; y < l; y += 4.5f) k.bar(p.x + (static_cast<int>(y) & 1 ? 2 : -2), p.y - y, 3.8f, 2.4f, static_cast<int>(y) & 1 ? 30 : -30, c, 8, 3); } } });
        } else if (t == "canopy") {
            float w = b.x1 - b.x0; int n = std::clamp(static_cast<int>(w / 12 * (.6f + a)), 5, 60);
            for (int q = 0; q < 3; q++) for (int i = 0; i < n; i++) {
                float x = k.u(b.x0 - (o.overhang ? 14 : 0), b.x1 + (o.overhang ? 14 : 0)), rr = k.u(8, 15) * (1 - q * .22f);
                float y = b.y1; for (auto& e : edges) if (top(e) && x >= std::min(e.a.x, e.b.x) - 14 && x <= std::max(e.a.x, e.b.x) + 14) y = e.a.y;
                y += k.u(-6, o.overhang ? 14 : -4) + q * 4; if (o.overhang || b.insideDisc(x, y, rr)) k.disc(x, y, rr, v(shade(c, q == 0 ? .62f : q == 1 ? .95f : 1.22f), .06f), 7 + (q > 1), q == 0 ? 1 : 2 + q);
            }
        } else if (t == "flowers") {
            for (auto& e : edges) if (top(e)) along(e, 22, [&](P p, float) { if (!k.chance(a)) return; float y = p.y + (o.overhang ? 5 : -5); if (o.overhang) k.rect(p.x - .5f, p.y - 1, p.x + .5f, y, rgb(70, 140, 60), 7, 3); RGB f = k.chance(.5f) ? c : mix(c, {1, 1, 1}, .5f); for (int i = 0; i < 4; i++) k.disc(p.x + std::cos(i * 1.57f) * 1.9f, y + std::sin(i * 1.57f) * 1.9f, 1.7f, f, 8, 3); k.disc(p.x, y, 1.2f, rgb(255, 214, 80), 8, 3); });
        } else if (t == "cracks" || t == "runes" || t == "gems") {
            int n = static_cast<int>(blocks * a * (t == "cracks" ? .7f : .35f)) + 1;
            for (int i = 0; i < n; i++) {
                float x = k.u(b.x0, b.x1), y = k.u(b.y0, b.y1); if (!b.insideDisc(x, y, 8)) continue;
                if (t == "cracks") { float g = k.u(0, 6.28f); P p{x, y}; for (int q = 0; q < 4; q++) { g += k.u(-.9f, .9f); float l = k.u(3, 7); P n2{p.x + std::cos(g) * l, p.y + std::sin(g) * l}; if (!b.inside(n2.x, n2.y)) break; k.line(p, n2, 1.1f - q * .16f, c, 7, 3); p = n2; } }
                else if (t == "gems") { k.bar(x, y, 8, 8, 45, shade(c, .6f), 7, 2); k.bar(x, y, 6, 6, 45, c, 7, 2); k.bar(x - 1, y + 1, 2.4f, 2.4f, 45, mix(c, {1, 1, 1}, .7f), 8, 3); if (o.glow) k.glowDisc(x, y, 12, c, 3, 8, 4); }
                else { P q[6] = {{-4, -6}, {-4, 0}, {-4, 6}, {4, -6}, {4, 0}, {4, 6}}; for (int j = 0; j < 4; j++) { auto e = q[k.rng() % 6], f = q[k.rng() % 6]; if (std::hypot(e.x - f.x, e.y - f.y) > 1) k.line({x + e.x, y + e.y}, {x + f.x, y + f.y}, 1.1f, c, 7, 3); } }
            }
        }
    }
    for (auto& mo : r.motifs) { // drawings invented by the AI
        auto stamp = [&](float x, float y, float size) {
            float key = k.u(0, 1); // one key per drawing: it is kept or dropped as a whole
            for (auto& p : mo.parts) { float px = x + p.x * size, py = y + p.y * size, w = std::max(.4f, p.w * size), h = std::max(.4f, p.h * size); float base = p.id == Circle ? 8.f : 30.f; if (!o.overhang && !b.inside(px, py)) continue; k.push(p.id, px, py, w / base, h / base, p.rot, p.c, 7, 2).key = key; }
        };
        if (mo.place == "top") { for (auto& e : edges) if (top(e)) along(e, mo.size * 1.25f, [&](P p, float) { if (k.chance(mo.chance)) stamp(p.x, p.y + mo.size * (o.overhang ? .46f : -.5f), mo.size); }); }
        else if (mo.place == "bottom") { for (auto& e : edges) if (bottom(e)) along(e, mo.size * 1.25f, [&](P p, float) { if (k.chance(mo.chance) && p.y > mo.size) stamp(p.x, p.y - mo.size * (o.overhang ? .46f : -.5f), mo.size); }); }
        else if (mo.place == "center") stamp((b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, std::min({mo.size * 2, b.x1 - b.x0, b.y1 - b.y0}));
        else for (float y = b.y0 + mo.size / 2; y < b.y1; y += std::max(mo.size, 30.f)) for (float x = b.x0 + mo.size / 2; x < b.x1; x += std::max(mo.size, 30.f)) if (k.chance(mo.chance) && b.insideDisc(x, y, mo.size * .46f)) stamp(x, y, mo.size);
    }
    if (!hasOutline && m != "cloud") for (auto& e : edges) { // soft rim so the shape always reads
        bool t = top(e); k.line({e.a.x - e.n.x * .7f, e.a.y - e.n.y * .7f}, {e.b.x - e.n.x * .7f, e.b.y - e.n.y * .7f}, 1.5f, t ? r.light : shade(r.dark, .8f), 6, 1);
    }
}

inline void paintSpike(Shape const& s, Recipe const& r, Options const& o, Brush& k) {
    float x0, y0, x1, y1; Body::box(s, x0, y0, x1, y1); if (s.pts.size() != 3) return;
    P t{}, m{}; float w = 0;
    for (int i = 0; i < 3; i++) { auto p = s.pts[i], q = s.pts[(i + 1) % 3], z = s.pts[(i + 2) % 3]; float l = std::hypot(p.x - q.x, p.y - q.y), a = std::hypot(p.x - z.x, p.y - z.y), c = std::hypot(q.x - z.x, q.y - z.y); if (std::abs(a - c) < .6f) { w = l; m = {(p.x + q.x) / 2, (p.y + q.y) / 2}; t = z; } }
    if (w <= 0) return;
    RGB edge = luma(r.accent) > .35f ? r.accent : mix(r.accent, {1, 1, 1}, .4f);
    k.shard(m, t, w, edge, 3, 0);
    P in{m.x + (t.x - m.x) * .07f, m.y + (t.y - m.y) * .07f}, tp{m.x + (t.x - m.x) * .86f, m.y + (t.y - m.y) * .86f};
    k.shard(in, tp, w * .80f, shade(r.dark, .55f), 4, 0);
    k.shard({m.x + (t.x - m.x) * .12f, m.y + (t.y - m.y) * .12f}, {m.x + (t.x - m.x) * .5f, m.y + (t.y - m.y) * .5f}, w * .34f, mix(r.dark, edge, .6f), 5, 2);
    if (o.glow) { auto z = k.z; k.z = Level::Behind; k.glowDisc((m.x + t.x) / 2, (m.y + t.y) / 2, w * 1.1f, edge, 3, 1, 3); k.z = z; }
}

// keeps the important objects and thins the details evenly until the limit fits
inline void enforceLimit(std::vector<Prim>& p, int limit) {
    for (size_t i = 0; i < p.size(); i++) p[i].seq = static_cast<int>(i);
    if (static_cast<int>(p.size()) > limit) {
        std::stable_sort(p.begin(), p.end(), [](Prim const& a, Prim const& b) { return a.prio != b.prio ? a.prio < b.prio : a.prio >= 2 && a.key < b.key; });
        p.resize(static_cast<size_t>(std::max(0, limit)));
    }
    std::stable_sort(p.begin(), p.end(), [](Prim const& a, Prim const& b) { return std::tie(a.z, a.order, a.seq) < std::tie(b.z, b.order, b.seq); });
}

inline std::vector<Body> splitBodies(std::vector<Shape> const& shapes) {
    int n = static_cast<int>(shapes.size()); std::vector<int> f(n); for (int i = 0; i < n; i++) f[i] = i;
    auto find = [&](int i) { while (f[i] != i) { f[i] = f[f[i]]; i = f[i]; } return i; };
    std::vector<std::array<float, 4>> bx(n); std::vector<int> ord(n);
    for (int i = 0; i < n; i++) { Body::box(shapes[i], bx[i][0], bx[i][1], bx[i][2], bx[i][3]); ord[i] = i; }
    std::sort(ord.begin(), ord.end(), [&](int a, int b) { return bx[a][0] < bx[b][0]; });
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n && bx[ord[j]][0] <= bx[ord[i]][2] + .6f; j++) {
        auto &a = bx[ord[i]], &b = bx[ord[j]]; if (b[1] <= a[3] + .6f && b[3] >= a[1] - .6f) f[find(ord[i])] = find(ord[j]);
    }
    std::map<int, Body> m; for (int i = 0; i < n; i++) m[find(i)].shapes.push_back(shapes[i]);
    std::vector<Body> o; for (auto& [_, b] : m) { b.index(); o.push_back(std::move(b)); }
    std::sort(o.begin(), o.end(), [](Body const& a, Body const& b) { return a.x0 < b.x0; });
    return o;
}

inline Result paint(std::vector<Shape> const& shapes, Recipe const& r, Options const& o, bool blocks = true, bool spikes = true) {
    Result res; std::vector<Shape> solid, haz;
    for (auto& s : shapes) (s.hazard ? haz : solid).push_back(s);

    auto bodies = splitBodies(solid); float total = 0; std::vector<float> ar;
    for (auto& b : bodies) { float a = 0; for (auto& s : b.shapes) { float x0, y0, x1, y1; Body::box(s, x0, y0, x1, y1); a += (x1 - x0) * (y1 - y0); } ar.push_back(a); total += a; }
    float budget = static_cast<float>(std::max(0, o.limit - static_cast<int>(haz.size()) * (spikes ? 4 : 0)));
    if (blocks) for (size_t i = 0; i < bodies.size(); i++) { Brush k(res.prims, o.seed * 7919u + static_cast<uint32_t>(i) * 131u + 17u); paintBody(bodies[i], r, o, budget * ar[i] / std::max(1.f, total), k); }
    Brush k(res.prims, o.seed * 31u + 5u); if (spikes) for (auto& s : haz) paintSpike(s, r, o, k);
    res.wanted = static_cast<int>(res.prims.size()); enforceLimit(res.prims, o.limit); return res;
}

// ---------------------------------------------------------------- the whole level
struct LevelInfo { float length = 0; std::vector<P> halos; std::vector<float> portals; };

inline void paintBackground(LevelInfo const& in, Recipe const& r, Brush& k) {
    float x0 = -420, x1 = in.length + 600; auto const& t = r.background;
    RGB farC = mix(r.sky, shade(r.base, .6f), .35f), near_ = mix(shade(r.sky, .55f), r.dark, .45f), rim = mix(near_, r.accent, .5f);
    k.z = Level::Back;
    for (float h : {40.f, 90.f, 160.f}) for (float x = x0; x < x1; x += 240) { auto& q = k.bar(x + 120, h / 2, 240, h, 0, mix(r.accent, r.sky, .4f), -9, 1); q.glow = true; }
    for (float x = x0; x < x1; x += t == "space" ? 26 : 60) { float s = k.u(1.2f, t == "space" ? 4.2f : 2.8f), px = x + k.u(0, 60), y = k.u(150, 420); k.bar(px, y, s, s, 45, mix(r.light, {1, 1, 1}, .6f), -8, 3); if (s > 2.6f) { k.bar(px, y, 11, .7f, 0, {1, 1, 1}, -8, 4).glow = true; k.bar(px, y, .7f, 11, 0, {1, 1, 1}, -8, 4).glow = true; } }
    auto mountain = [&](float x, float w, float h, RGB c, int z) { k.shard({x, 0}, {x, h}, w, c, z, 1); };
    float big = 560;
    for (float x = x0 + 260; x < x1; x += big * k.u(.8f, 1.3f)) { // one large landmark per screen
        float y = k.u(150, 200), q = k.u(58, 92);
        for (int i = 0; i < 12; i++) { float f = (i + .5f) / 12, yy = y + q - 2 * q * f, w = 2 * std::sqrt(std::max(0.f, q * q - (yy - y) * (yy - y))); bool cut = t == "city" && i > 6; k.bar(x, yy, w, 2 * q / 12 * (cut ? 1 - (i - 6) * .12f : 1.02f), 0, mix(r.accent, mix(r.sky, {1, 1, 1}, .15f), t == "space" || t == "gears" ? .8f : f * .7f), -7, 1); }
        k.glowDisc(x, y, q * 1.8f, r.accent, 5, -8, 2);
        if (t == "space") { k.bar(x, y, q * 3, 3, -16, r.light, -6, 2); for (int i = 0; i < 3; i++) k.disc(x + k.u(-.5f, .5f) * q, y + k.u(-.5f, .5f) * q, q * k.u(.08f, .18f), mix(r.accent, r.sky, .9f), -6, 2); }
        if (t == "gears") for (int i = 0; i < 6; i++) k.bar(x, y, q * .24f, q * 2.3f, i * 30.f, mix(r.accent, mix(r.sky, {1, 1, 1}, .15f), .8f), -7, 1);
    }
    auto layer = [&](RGB c, Level z, float lo, float hi, float step, bool lit) {
        k.z = z;
        for (float x = x0; x < x1; x += step * k.u(.6f, 1.1f)) {
            float h = k.u(lo, hi), w = step * k.u(.8f, 1.4f);
            if (t == "city") { w *= .62f; k.bar(x, h / 2, w, h, 0, c, 0, 1); if (k.chance(.4f)) k.bar(x, h + 6, w * .5f, 12, 0, c, 0, 1); if (lit) for (float yy = 14; yy < h - 8; yy += 15) for (float xx = -w / 2 + 8; xx < w / 2 - 4; xx += 12) if (k.chance(.36f)) k.bar(x + xx, yy, 4.4f, 6.4f, 0, r.accent, 1, 3); }
            else if (t == "forest") { float q = w * .24f; k.bar(x, h * .3f, 6, h * .6f, 0, shade(c, .8f), 0, 1); for (int i = 0; i < 3; i++) k.shard({x, h * (.3f + i * .2f)}, {x, h * (.66f + i * .17f)}, q * (3.1f - i * .7f), c, 0, 1); }
            else if (t == "pillars") { k.bar(x, h / 2, w * .2f, h, 0, c, 0, 1); k.bar(x, h, w * .34f, 8, 0, c, 0, 1); k.bar(x, 5, w * .34f, 10, 0, c, 0, 1); for (int i = -1; i < 2; i++) k.bar(x + i * w * .05f, h / 2, 1.4f, h - 16, 0, mix(c, r.light, .16f), 1, 3); if (k.chance(.4f)) k.bar(x + w * .4f, h + 2, w * .9f, 9, 0, c, 0, 1); }
            else if (t == "crystals" || t == "spires") { for (int i = -1; i < 2; i++) { float a = i * .26f + k.u(-.08f, .08f), q = h * (i ? .62f : 1); P e{x + i * 9 + std::sin(a) * q, std::cos(a) * q}; k.shard({x + i * 9.f, -4}, e, w * .26f, c, i ? 0 : 1, 1); if (lit) k.line({x + i * 9.f, 0}, {x + (e.x - x) * .92f, e.y * .92f}, 1.3f, mix(c, r.accent, .5f), 2, 2); } }
            else if (t == "clouds") { float y = k.u(60, 260); for (int i = 0; i < 5; i++) k.disc(x + (i - 2) * 15.f, y + (i == 2 ? 9 : i & 1 ? 5 : 0), i == 2 ? 19 : 13, c, 0, 1); k.bar(x, y - 8, 74, 11, 0, c, 0, 1); }
            else if (t == "gears") { float y = k.u(20, 210), q = w * .3f; for (int i = 0; i < 4; i++) k.bar(x, y, q * .42f, q * 2.4f, i * 45.f, c, 0, 1); k.disc(x, y, q, c, 0, 1); k.disc(x, y, q * .72f, mix(c, r.accent, .16f), 1, 2); k.disc(x, y, q * .3f, c, 2, 2); }
            else if (t == "dunes") { mountain(x, w * 3, h * .5f, c, 0); }
            else if (t != "space") { mountain(x, w * 2, h, c, 0); if (lit) { k.line({x, h}, {x + w * .5f, h * .5f}, 1.4f, rim, 1, 2); k.line({x, h}, {x - w * .5f, h * .5f}, 1.4f, rim, 1, 2); } }
        }
    };
    layer(farC, Level::Back, 90, 200, 120, false); layer(t == "clouds" ? mix(r.sky, {1, 1, 1}, .45f) : near_, Level::BackNear, 34, 124, 92, true);
    k.z = Level::Back;
    for (float x = x0; x < x1; x += 330) { float px = x + k.u(0, 200), w = k.u(14, 34), a = k.u(8, 24); for (float q : {1.f, .55f}) k.bar(px, 190, w * q, 480, a, r.accent, -5, 2).glow = true; }
}

inline Result paintLevel(std::vector<Shape> const& shapes, LevelInfo const& info, Recipe const& r, LevelOptions const& o) {
    std::vector<Prim> back; Brush k(back, o.seed * 977u + 3u);
    if (o.background) paintBackground(info, r, k);
    if (o.halos && o.glow) { k.z = Level::Behind; for (auto p : info.halos) k.glowDisc(p.x, p.y, 46, r.accent, 5, 0, 1); }
    if (o.glow) { k.z = Level::Behind; for (float x = -420; x < info.length + 600; x += 240) for (float h : {3.f, 8.f}) k.bar(x + 120, h / 2, 240, h, 0, r.accent, 0, 1).glow = true; }
    int wantedBack = static_cast<int>(back.size()); bool fg = o.blocks || o.spikes;
    Options p = o; int capBack = fg ? std::min(wantedBack, o.limit * 2 / 5) : o.limit; p.limit = o.limit - capBack;
    Result res = paint(shapes, r, p, o.blocks, o.spikes);
    int spare = o.limit - static_cast<int>(res.prims.size()); enforceLimit(back, std::max(0, spare));
    res.wanted += wantedBack; res.prims.insert(res.prims.begin(), back.begin(), back.end()); return res;
}

// ---------------------------------------------------------------- objects
inline std::string num(float v, int d = 3) {
    char b[32]; std::snprintf(b, sizeof b, "%.*f", d, v); std::string s = b;
    if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    return s == "-0" ? "0" : s;
}
// Every object shares one pure red channel and gets its real colour from its own HSV, so a whole painting costs 2 channels.
inline std::string objectString(std::vector<Prim> const& v, int channel, int glowChannel, int group, int editorLayer = 0, bool lowDetail = true) {
    std::string s; s.reserve(v.size() * 110);
    for (auto& p : v) {
        auto c = toHSV(p.c);
        s += "1," + std::to_string(static_cast<int>(p.id)) + ",2," + num(p.x, 2) + ",3," + num(p.y, 2);
        if (p.fx) s += ",4,1";
        if (p.fy) s += ",5,1";
        if (std::abs(p.rot) > .01f) s += ",6," + num(p.rot, 2);
        s += ",20," + std::to_string(editorLayer) + ",21," + std::to_string(p.glow ? glowChannel : channel) + ",24," + std::to_string(static_cast<int>(p.z)) + ",25," + std::to_string(p.order);
        s += ",41,1,43," + num(std::round(c.h), 0) + "a" + num(c.s, 2) + "a" + num(c.v, 2) + "a0a0";
        if (lowDetail && p.prio >= 3) s += ",103,1"; // skipped in Low Detail Mode
        if (group > 0) s += ",57," + std::to_string(group);
        s += ",64,1,67,1,121,1,128," + num(p.sx) + ",129," + num(p.sy) + ";";
    }
    return s;
}

} // namespace deco
