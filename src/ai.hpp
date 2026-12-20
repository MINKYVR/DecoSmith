#pragma once
// Optional AI mode: the player's own key, their own provider. The AI answers with a recipe, the painter draws it.
#include "painter.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/base64.hpp>
#include <Geode/utils/web.hpp>
#include <optional>

namespace ai {
using namespace geode::prelude;

struct Image { std::string mime; std::string base64; };

inline char const* SYSTEM = R"(You design decoration for Geometry Dash structures. Answer with ONE JSON object and nothing else:
{"title": short name,
 "material": one of "brick","stone","wood","metal","crystal","glass","tech","void","dirt","sand","lava","scales","candy","cloud",
 "base": "#rrggbb", "dark": "#rrggbb" (mortar and shadow), "light": "#rrggbb", "accent": "#rrggbb",
 "overlays": [{"type": one of "moss","snow","grass","icicles","drip","vines","chains","canopy","flowers","cracks","runes","gems","outline","glow", "amount": 0..1, "color": "#rrggbb"}],
 "motifs": [{"place": "fill"|"top"|"bottom"|"center", "size": 10..60, "chance": 0..1, "parts": [{"shape": "rect"|"triangle"|"circle", "x": -0.5..0.5, "y": -0.5..0.5, "w": 0..1, "h": 0..1, "rot": degrees clockwise, "color": "#rrggbb"}]}],
 "background": one of "mountains","forest","city","pillars","crystals","spires","clouds","gears","dunes","space",
 "sky": "#rrggbb", "ground": "#rrggbb"}
motifs are small drawings you invent from simple shapes (max 4 motifs, max 24 parts each, later parts are drawn on top, "triangle" has its right angle at the bottom right). Use them for anything the materials cannot show, such as a skull, window, mushroom or lantern. A block is 30 units wide. Keep strong contrast between base, dark and light so the structure stays readable while playing. The player may write in any language.)";

inline std::optional<deco::RGB> hex(matjson::Value const& v) {
    auto s = v.asString().unwrapOr("");
    if (s.size() != 7 || s[0] != '#') return std::nullopt;
    int c[3];
    for (int i = 0; i < 3; i++) {
        auto n = utils::numFromString<int>(s.substr(1 + i * 2, 2), 16);
        if (!n) return std::nullopt;
        c[i] = n.unwrap();
    }
    return deco::rgb(c[0], c[1], c[2]);
}
inline float number(matjson::Value const& v, float def, float lo, float hi) {
    auto d = v.asDouble();
    return d ? std::clamp(static_cast<float>(d.unwrap()), lo, hi) : def;
}

inline Result<deco::Recipe> parseRecipe(std::string const& text, std::string const& prompt) {
    auto a = text.find('{'), b = text.rfind('}');
    if (a == std::string::npos || b == std::string::npos || b < a) return Err("The AI did not answer with a design");
    auto parsed = matjson::parse(text.substr(a, b - a + 1));
    if (!parsed) return Err("The AI's design was not valid JSON");
    auto j = parsed.unwrap();
    auto r = deco::recipeFromPrompt(prompt); // sensible fallback for every missing field
    static std::vector<std::string> const mats = {"brick", "stone", "wood", "metal", "crystal", "glass", "tech", "void", "dirt", "sand", "lava", "scales", "candy", "cloud"};
    static std::vector<std::string> const backs = {"mountains", "forest", "city", "pillars", "crystals", "spires", "clouds", "gears", "dunes", "space"};
    static std::vector<std::string> const overs = {"moss", "snow", "grass", "icicles", "drip", "vines", "chains", "canopy", "flowers", "cracks", "runes", "gems", "outline", "glow"};
    auto known = [](std::vector<std::string> const& l, std::string const& s) { return std::find(l.begin(), l.end(), s) != l.end(); };
    if (auto s = j["title"].asString().unwrapOr(""); !s.empty()) r.title = s.substr(0, 60);
    if (auto s = j["material"].asString().unwrapOr(""); known(mats, s)) r.material = s;
    if (auto s = j["background"].asString().unwrapOr(""); known(backs, s)) r.background = s;
    if (auto c = hex(j["base"])) deco::palette(r, *c);
    if (auto c = hex(j["dark"])) r.dark = *c;
    if (auto c = hex(j["light"])) r.light = *c;
    if (auto c = hex(j["accent"])) r.accent = *c;
    if (auto c = hex(j["sky"])) { r.sky = *c; r.ground = deco::shade(*c, .5f); }
    if (auto c = hex(j["ground"])) r.ground = *c;
    if (j["overlays"].isArray()) {
        r.overlays.clear();
        for (auto& o : j["overlays"]) {
            auto t = o["type"].asString().unwrapOr("");
            if (!known(overs, t) || r.overlays.size() >= 8) continue;
            deco::addOverlay(r, t, number(o["amount"], .6f, 0, 1), hex(o["color"]).value_or(r.accent));
        }
    }
    if (j["motifs"].isArray()) for (auto& m : j["motifs"]) {
        if (r.motifs.size() >= 4 || !m["parts"].isArray()) continue;
        deco::Motif mo;
        auto place = m["place"].asString().unwrapOr("fill");
        if (known({"fill", "top", "bottom", "center"}, place)) mo.place = place;
        mo.size = number(m["size"], 24, 8, 90); mo.chance = number(m["chance"], .5f, 0, 1);
        for (auto& p : m["parts"]) {
            if (mo.parts.size() >= 24) break;
            auto s = p["shape"].asString().unwrapOr("rect");
            auto w = number(p["w"], .2f, 0, 1.2f), h = number(p["h"], .2f, 0, 1.2f);
            mo.parts.push_back({s == "circle" ? deco::Circle : s == "triangle" ? deco::Tri : deco::Square, number(p["x"], 0, -.7f, .7f), number(p["y"], 0, -.7f, .7f), w, h, number(p["rot"], 0, -360, 360), hex(p["color"]).value_or(r.accent)});
        }
        if (!mo.parts.empty()) r.motifs.push_back(std::move(mo));
    }
    return Ok(std::move(r));
}

struct Call { web::WebRequest req; std::string url; std::string provider; };

inline Result<Call> build(std::string const& prompt, std::string const& about, std::optional<Image> const& image) {
    auto mod = Mod::get();
    auto provider = mod->getSettingValue<std::string>("provider");
    auto key = mod->getSettingValue<std::string>("api-key");
    auto model = mod->getSettingValue<std::string>("model");
    auto custom = mod->getSettingValue<std::string>("custom-url");
    if (key.empty() && provider != "Custom") return Err("Add your API key in the mod settings first");
    auto user = fmt::format("Decorate this: {}\n\nStructure: {}", prompt, about);
    web::WebRequest req; req.header("Content-Type", "application/json"); req.timeout(asp::Duration::fromSecs(90));
    std::string url; matjson::Value body;
    if (provider == "Gemini") {
        if (model.empty()) model = "gemini-3.8-flash";
        url = fmt::format("https://generativelanguage.googleapis.com/v1beta/models/{}:generateContent", model);
        req.header("x-goog-api-key", key);
        auto parts = matjson::Value::array(); parts.push(matjson::makeObject({{"text", user}}));
        if (image) parts.push(matjson::makeObject({{"inline_data", matjson::makeObject({{"mime_type", image->mime}, {"data", image->base64}})}}));
        auto sys = matjson::Value::array(); sys.push(matjson::makeObject({{"text", std::string(SYSTEM)}}));
        auto contents = matjson::Value::array(); contents.push(matjson::makeObject({{"role", "user"}, {"parts", parts}}));
        body = matjson::makeObject({{"system_instruction", matjson::makeObject({{"parts", sys}})}, {"contents", contents}, {"generationConfig", matjson::makeObject({{"responseMimeType", "application/json"}})}});
    } else if (provider == "Claude") {
        if (model.empty()) model = "claude-haiku-5-5";
        url = "https://api.anthropic.com/v1/messages";
        req.header("x-api-key", key); req.header("anthropic-version", "2023-06-01");
        auto content = matjson::Value::array();
        if (image) content.push(matjson::makeObject({{"type", "image"}, {"source", matjson::makeObject({{"type", "base64"}, {"media_type", image->mime}, {"data", image->base64}})}}));
        content.push(matjson::makeObject({{"type", "text"}, {"text", user}}));
        auto msgs = matjson::Value::array(); msgs.push(matjson::makeObject({{"role", "user"}, {"content", content}}));
        body = matjson::makeObject({{"model", model}, {"max_tokens", 8000}, {"system", std::string(SYSTEM)}, {"messages", msgs}});
    } else { // ChatGPT, or anything that speaks the same format (OpenRouter, Ollama, LM Studio...)
        if (provider == "Custom" && custom.empty()) return Err("Set the custom URL in the mod settings first");
        if (model.empty()) { if (provider == "Custom") return Err("Set a model name in the mod settings first"); model = "gpt-6.1-sol"; }
        url = provider == "Custom" ? custom : "https://api.openai.com/v1/chat/completions";
        if (!key.empty()) req.header("Authorization", "Bearer " + key);
        auto content = matjson::Value::array(); content.push(matjson::makeObject({{"type", "text"}, {"text", user}}));
        if (image) content.push(matjson::makeObject({{"type", "image_url"}, {"image_url", matjson::makeObject({{"url", fmt::format("data:{};base64,{}", image->mime, image->base64)}})}}));
        auto msgs = matjson::Value::array();
        msgs.push(matjson::makeObject({{"role", "system"}, {"content", std::string(SYSTEM)}})); msgs.push(matjson::makeObject({{"role", "user"}, {"content", content}}));
        body = matjson::makeObject({{"model", model}, {"messages", msgs}});
    }
    req.bodyJSON(body);
    return Ok(Call{std::move(req), url, provider});
}

inline std::string replyText(matjson::Value const& j, std::string const& provider) {
    std::string out;
    if (provider == "Gemini") { if (j["candidates"].isArray() && j["candidates"].size()) for (auto& p : j["candidates"][0]["content"]["parts"]) out += p["text"].asString().unwrapOr(""); }
    else if (provider == "Claude") { if (j["content"].isArray()) for (auto& p : j["content"]) out += p["text"].asString().unwrapOr(""); }
    else if (j["choices"].isArray() && j["choices"].size()) out = j["choices"][0]["message"]["content"].asString().unwrapOr("");
    return out;
}
} // namespace ai
