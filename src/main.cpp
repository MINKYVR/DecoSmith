#include "ai.hpp"
#include "painter.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <set>

using namespace geode::prelude;

namespace {
constexpr ccColor3B ACCENT{38, 190, 160}, PANEL{24, 26, 32}, CHIP{46, 50, 60}, DIMTXT{150, 156, 170};
constexpr float GLOW_OPACITY = .16f;

// ------------------------------------------------------------------ reading the editor
std::set<int> const SPIKES = {8, 39, 103, 144, 145, 177, 178, 179, 205, 216, 217, 218, 392, 458, 459};

bool isHalo(GameObjectType t) {
    switch (t) {
        case GameObjectType::YellowJumpPad: case GameObjectType::PinkJumpPad: case GameObjectType::GravityPad: case GameObjectType::RedJumpPad: case GameObjectType::SpiderPad:
        case GameObjectType::YellowJumpRing: case GameObjectType::PinkJumpRing: case GameObjectType::GravityRing: case GameObjectType::GreenRing: case GameObjectType::DropRing:
        case GameObjectType::RedJumpRing: case GameObjectType::CustomRing: case GameObjectType::DashRing: case GameObjectType::GravityDashRing: case GameObjectType::SpiderOrb:
        case GameObjectType::InverseGravityPortal: case GameObjectType::NormalGravityPortal: case GameObjectType::ShipPortal: case GameObjectType::CubePortal: case GameObjectType::BallPortal:
        case GameObjectType::UfoPortal: case GameObjectType::WavePortal: case GameObjectType::RobotPortal: case GameObjectType::SpiderPortal: case GameObjectType::SwingPortal:
            return true;
        default: return false;
    }
}

std::optional<deco::Shape> shapeOf(GameObject* o, bool anything) {
    auto t = o->m_objectType;
    bool spike = t == GameObjectType::Hazard && SPIKES.contains(o->m_objectID);
    bool slope = t == GameObjectType::Slope, solid = t == GameObjectType::Solid || t == GameObjectType::Breakable;
    if (!spike && !slope && !solid && !anything) return std::nullopt;
    auto size = o->getContentSize();
    float w = size.width * std::abs(o->getScaleX()) / 2, h = size.height * std::abs(o->getScaleY()) / 2;
    if (w < .5f || h < .5f) return std::nullopt;
    std::vector<deco::P> local;
    if (spike) local = {{-w, -h}, {w, -h}, {0, h}};
    else if (slope) local = {{-w, -h}, {w, -h}, {w, h}};
    else local = {{-w, -h}, {w, -h}, {w, h}, {-w, h}};
    float fx = o->isFlipX() ? -1.f : 1.f, fy = o->isFlipY() ? -1.f : 1.f, a = CC_DEGREES_TO_RADIANS(o->getRotation());
    float c = std::cos(a), s = std::sin(a); auto p = o->getPosition();
    deco::Shape out; out.hazard = spike;
    for (auto q : local) { q.x *= fx; q.y *= fy; out.pts.push_back({p.x + q.x * c + q.y * s, p.y - q.x * s + q.y * c}); }
    return out;
}

struct Scan { std::vector<deco::Shape> shapes; deco::LevelInfo info; int blocks = 0, spikes = 0; };

Scan scan(CCArray* objects, bool selection) {
    Scan r;
    for (int pass = 0; pass < 2; pass++) {
        for (auto o : CCArrayExt<GameObject*>(objects)) {
            if (!o) continue;
            if (auto s = shapeOf(o, pass == 1)) { (s->hazard ? r.spikes : r.blocks)++; r.shapes.push_back(std::move(*s)); r.info.length = std::max(r.info.length, o->getPositionX() + 30); }
            else if (isHalo(o->m_objectType)) { r.info.halos.push_back({o->getPositionX(), o->getPositionY()}); r.info.length = std::max(r.info.length, o->getPositionX() + 30); }
        }
        if (!selection || !r.shapes.empty()) break; // only plain decoration selected: use its boxes instead
        r.info.halos.clear();
    }
    return r;
}

// ------------------------------------------------------------------ colours: two channels for everything
ColorAction* actionOf(LevelEditorLayer* l, int id) { return l->m_levelSettings->m_effectManager->getColorAction(id); }
bool same(ccColor3B a, ccColor3B b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
bool isOurs(LevelEditorLayer* l, int id) {
    auto a = actionOf(l, id), b = actionOf(l, id + 1); ccColor3B red{255, 0, 0};
    return a && b && same(a->m_fromColor, red) && same(b->m_fromColor, red) && !a->m_blending && b->m_blending && std::abs(b->m_fromOpacity - GLOW_OPACITY) < .02f;
}
int findOurs(LevelEditorLayer* l) { for (int i = 10; i < 998; i++) if (isOurs(l, i)) return i; return 0; }
void setChannel(LevelEditorLayer* l, int id, ccColor3B c, bool blend, float opacity) {
    auto a = actionOf(l, id); if (!a) return;
    a->m_color = a->m_fromColor = a->m_toColor = c; a->m_blending = blend; a->m_playerColor = -1; a->m_copyID = 0;
    a->m_copyOpacity = false; a->m_duration = 0; a->m_deltaTime = 0;
    a->m_fromOpacity = a->m_toOpacity = a->m_currentOpacity = opacity;
    l->m_levelSettings->m_effectManager->setColorAction(a, id);
}
int channelFor(LevelEditorLayer* l) {
    if (int c = findOurs(l)) return c;
    std::set<int> used;
    for (auto o : CCArrayExt<GameObject*>(l->m_objects)) {
        if (o->m_baseColor) used.insert(o->m_baseColor->m_colorID);
        if (o->m_detailColor) used.insert(o->m_detailColor->m_colorID);
    }
    auto untouched = [&](int i) { auto a = actionOf(l, i); return !used.contains(i) && (!a || (same(a->m_fromColor, {255, 255, 255}) && !a->m_blending && a->m_copyID == 0)); };
    for (int i = 10; i < 998; i++) if (untouched(i) && untouched(i + 1)) { setChannel(l, i, {255, 0, 0}, false, 1); setChannel(l, i + 1, {255, 0, 0}, true, GLOW_OPACITY); l->levelSettingsUpdated(); l->updateLevelColors(); return i; }
    return 0;
}
ccColor3B to3b(deco::RGB c) { auto f = [](float v) { return static_cast<GLubyte>(std::clamp(v, 0.f, 1.f) * 255); }; return {f(c.r), f(c.g), f(c.b)}; }

bool isOurObject(GameObject* o, int ch) {
    auto id = o->m_objectID; if (id != deco::Square && id != deco::Tri && id != deco::Circle) return false;
    return o->m_baseColor && (o->m_baseColor->m_colorID == ch || o->m_baseColor->m_colorID == ch + 1);
}
int removeAll(LevelEditorLayer* l) {
    int ch = findOurs(l); if (!ch) return 0;
    l->m_editorUI->deselectAll();
    std::vector<Ref<GameObject>> kill;
    for (auto o : CCArrayExt<GameObject*>(l->m_objects)) if (isOurObject(o, ch)) kill.push_back(o);
    for (auto& o : kill) l->removeObject(o, true);
    l->m_editorUI->updateButtons();
    return static_cast<int>(kill.size());
}

// ------------------------------------------------------------------ small UI pieces
CCNode* pill(float w, float h, ccColor3B color, GLubyte opacity = 255) {
    auto bg = NineSlice::create("square02b_001.png"); float k = .25f;
    bg->setContentSize({w / k, h / k}); bg->setScale(k); bg->setColor(color); bg->setOpacity(opacity);
    auto n = CCNode::create(); n->setContentSize({w, h}); n->setAnchorPoint({.5f, .5f}); bg->setPosition({w / 2, h / 2}); bg->setID("bg"); n->addChild(bg);
    return n;
}
CCNode* pillText(std::string const& text, float w, float h, ccColor3B color, float scale = .42f, ccColor3B txt = {255, 255, 255}) {
    auto n = pill(w, h, color); auto l = CCLabelBMFont::create(text.c_str(), "chatFont.fnt"); l->setColor(txt); l->limitLabelWidth(w - 8, scale, .1f); l->setPosition({w / 2, h / 2}); l->setID("label"); n->addChild(l); return n;
}
void paintPill(CCNode* n, ccColor3B c) { if (auto bg = typeinfo_cast<NineSlice*>(n->getChildByID("bg"))) bg->setColor(c); }

using Pick = geode::Function<void(int)>;
struct Segments { std::vector<CCNode*> nodes; void select(int i) { for (int k = 0; k < static_cast<int>(nodes.size()); k++) paintPill(nodes[k], k == i ? ACCENT : CHIP); } };
} // namespace

// ------------------------------------------------------------------ the popup
class DecoPopup : public geode::Popup {
    LevelEditorLayer* m_lel = nullptr;
    Scan m_scan;
    std::optional<deco::Recipe> m_recipe;
    deco::Result m_art;
    bool m_whole = false, m_ai = false, m_busy = false;
    int m_tab = 0, m_variant = 1;
    deco::LevelOptions m_opt;
    int m_limitSel = 500, m_limitWhole = 10000;
    float m_viewX = 0;
    std::string m_prompt;
    std::optional<ai::Image> m_image;
    std::optional<deco::RGB> m_imageColor;

    CCMenu* m_menu = nullptr;
    CCNode *m_canvas = nullptr, *m_chips = nullptr, *m_toggles = nullptr, *m_pan = nullptr, *m_keepNode = nullptr, *m_variantNode = nullptr, *m_attachNode = nullptr;
    CCLabelBMFont *m_agent = nullptr, *m_you = nullptr, *m_info = nullptr, *m_sub = nullptr, *m_limitLabel = nullptr;
    TextInput* m_input = nullptr;
    Segments m_segTarget, m_segPainter, m_segTabs, m_segEdge;
    async::TaskHolder<web::WebResponse> m_task;
    async::TaskHolder<file::PickResult> m_pick;

    Ref<CCArray> m_placed; std::vector<deco::Prim> m_queue; size_t m_at = 0; int m_channel = 0, m_layer = 0, m_made = 0;
    static constexpr float PW = 222, PH = 142, PX = 340, PY = 168;

    int& limit() { return m_whole ? m_limitWhole : m_limitSel; }

    Segments segments(std::vector<std::string> names, CCPoint center, float w, float h, Pick pick) {
        Segments s; float each = w / names.size(); auto cb = std::make_shared<Pick>(std::move(pick));
        for (size_t i = 0; i < names.size(); i++) {
            auto n = pillText(names[i], each - 2, h, CHIP);
            auto b = CCMenuItemExt::createSpriteExtra(n, [cb, i](auto) { (*cb)(static_cast<int>(i)); }); b->m_scaleMultiplier = 1.05f;
            b->setPosition({center.x - w / 2 + each * (i + .5f), center.y}); m_menu->addChild(b); s.nodes.push_back(n);
        }
        return s;
    }
    CCMenuItemSpriteExtra* button(CCNode* n, CCPoint p, geode::Function<void()> f) {
        auto b = CCMenuItemExt::createSpriteExtra(n, [f = std::move(f)](auto) mutable { f(); }); b->m_scaleMultiplier = 1.08f; b->setPosition(p); m_menu->addChild(b); return b;
    }
    CCLabelBMFont* label(std::string const& s, CCPoint p, float scale, ccColor3B c, float maxW) {
        auto l = CCLabelBMFont::create(s.c_str(), "chatFont.fnt"); l->setScale(scale); l->setColor(c); l->setPosition(p); l->limitLabelWidth(maxW, scale, .1f); m_mainLayer->addChild(l, 2); return l;
    }
    void say(std::string const& s) { m_agent->setString(s.c_str()); }

    bool init(LevelEditorLayer* lel) {
        if (!Popup::init(464.f, 290.f, "square01_001.png")) return false;
        m_lel = lel; this->setID("deco-popup"_spr);
        if (m_bgSprite) m_bgSprite->setColor({30, 32, 40});
        this->setTitle("DecoSmith", "goldFont.fnt", .55f, 14.f);
        m_menu = CCMenu::create(); m_menu->setPosition({0, 0}); m_menu->setContentSize(m_size); m_mainLayer->addChild(m_menu, 3);

        // left: who paints what, the chat and the prompt
        auto log = pill(212, 92, PANEL); log->setPosition({118, 186}); m_mainLayer->addChild(log);
        m_segTarget = segments({"Selected blocks", "Whole level"}, {118, 260}, 212, 16, [this](int i) { this->setWhole(i == 1); });
        m_segPainter = segments({"Free painter", "AI"}, {102, 242}, 180, 14, [this](int i) { this->setAI(i == 1); });
        button(pillText("Key", 28, 14, CHIP, .38f), {208, 242}, [] { openSettingsPopup(Mod::get()); });
        m_agent = CCLabelBMFont::create("", "chatFont.fnt", 420, kCCTextAlignmentLeft); m_agent->setScale(.46f); m_agent->setAnchorPoint({0, 1}); m_agent->setPosition({20, 226}); m_mainLayer->addChild(m_agent, 2);
        m_you = CCLabelBMFont::create("", "chatFont.fnt", 420, kCCTextAlignmentLeft); m_you->setScale(.42f); m_you->setColor(ACCENT); m_you->setAnchorPoint({0, 0}); m_you->setPosition({20, 145}); m_mainLayer->addChild(m_you, 2);
        m_toggles = CCNode::create(); m_mainLayer->addChild(m_toggles);
        buildToggles(); buildChips();
        auto clip = pillText("+img", 28, 18, CHIP, .38f); m_attachNode = clip; button(clip, {27, 48}, [this] { this->attach(); });
        m_input = TextInput::create(150.f, "Describe the look...", "chatFont.fnt"); m_input->setCommonFilter(CommonFilter::Any); m_input->setMaxCharCount(300); m_input->setScale(.95f); m_input->setEnterCallback([this](std::string const&) { this->send(); }); m_input->setPosition({118, 48}); m_mainLayer->addChild(m_input, 4);
        button(pillText(">", 24, 20, ACCENT, .6f), {210, 48}, [this] { this->send(); });
        button(pillText("Remove all DecoSmith deco", 140, 14, {110, 44, 52}, .36f), {118, 20}, [this] { this->confirmRemove(); });

        // right: preview, limit, variants
        m_segTabs = segments({"Shape", "Drawing", "In GD"}, {PX, 251}, PW, 14, [this](int i) { m_tab = i; this->refresh(); });
        auto frame = pill(PW + 4, PH + 4, PANEL); frame->setPosition({PX, PY}); m_mainLayer->addChild(frame);
        auto stencil = CCDrawNode::create(); stencil->drawRect(CCRect{0, 0, PW, PH}, {1, 1, 1, 1}, 0, {1, 1, 1, 1});
        auto cn = CCClippingNode::create(stencil); cn->setContentSize({PW, PH}); cn->setAnchorPoint({.5f, .5f}); cn->ignoreAnchorPointForPosition(false); cn->setPosition({PX, PY}); m_mainLayer->addChild(cn, 1);
        m_canvas = CCNode::create(); cn->addChild(m_canvas);
        m_pan = CCNode::create(); m_mainLayer->addChild(m_pan);
        for (int d : {-1, 1}) { auto b = button(pillText(d < 0 ? "<" : ">", 16, 30, CHIP, .6f), {PX + d * (PW / 2 - 10), PY}, [this, d] { m_viewX = std::clamp(m_viewX + d * 420.f, 0.f, std::max(0.f, m_scan.info.length - 300)); this->refresh(); }); b->setTag(700); }
        m_info = label("", {PX, 88}, .44f, {255, 255, 255}, PW); m_sub = label("", {PX, 77}, .36f, DIMTXT, PW);
        auto box = pill(104, 18, PANEL); box->setPosition({PX - 59, 59}); m_mainLayer->addChild(box);
        m_limitLabel = label("", {PX - 59, 59}, .44f, {255, 255, 255}, 70);
        for (int d : {-1, 1}) button(pillText(d < 0 ? "<" : ">", 16, 16, CHIP, .5f), {PX - 59 + d * 43.f, 59}, [this, d] { this->stepLimit(d); });
        m_segEdge = segments({"Inside", "Overhang"}, {PX + 55, 59}, 112, 16, [this](int i) { m_opt.overhang = i == 1; this->repaint(); });
        m_variantNode = pillText("Another variant (1)", 104, 22, CHIP, .42f); button(m_variantNode, {PX - 59, 28}, [this] { if (!m_recipe || m_busy) return; m_variant++; this->repaint(); });
        m_keepNode = pillText("Keep", 112, 22, ACCENT, .55f); button(m_keepNode, {PX + 55, 28}, [this] { this->keep(); });

        m_viewX = std::max(0.f, (CCDirector::get()->getWinSize().width * .3f - m_lel->m_objectLayer->getPositionX()) / std::max(.1f, m_lel->m_objectLayer->getScale()) - 150);
        m_segPainter.select(0); m_segEdge.select(1);
        auto sel = m_lel->m_editorUI->getSelectedObjects();
        setWhole(!sel || sel->count() == 0);
        return true;
    }

    void buildToggles() {
        struct T { char const* n; bool* v; }; float x = 36;
        for (auto t : {T{"Blocks", &m_opt.blocks}, T{"Spikes", &m_opt.spikes}, T{"Background", &m_opt.background}, T{"Glow", &m_opt.glow}}) {
            auto n = pillText(t.n, 51, 14, ACCENT, .36f); auto b = button(n, {x, 127}, [this, n, v = t.v] { *v = !*v; paintPill(n, *v ? ACCENT : CHIP); this->repaint(); }); b->setTag(701); x += 54.6f;
        }
    }
    void buildChips() {
        label("For example:", {36, 111}, .34f, DIMTXT, 60); float x = 0, y = 98; int i = 0;
        for (auto s : {"Stone with snow", "Tree with glow", "Crystal", "Brick pillar", "Neon city", "Hell demon", "Mossy ruins", "Candy"}) {
            x = 38.f + (i % 4) * 53.3f; y = 98.f - (i / 4) * 17.f; std::string t = s;
            button(pillText(s, 51, 14, CHIP, .34f), {x, y}, [this, t] { m_input->setString(t); this->send(); }); i++;
        }
    }
    void setWhole(bool w) {
        if (m_busy) return;
        m_whole = w; m_segTarget.select(w); rescan();
        for (auto c : CCArrayExt<CCNode*>(m_menu->getChildren())) if (c->getTag() == 700 || c->getTag() == 701) { c->setVisible(w); if (auto b = typeinfo_cast<CCMenuItemSpriteExtra*>(c)) b->setEnabled(w); }
        int n = static_cast<int>(m_scan.shapes.size());
        if (n == 0) say(w ? "This level has no blocks or spikes yet. Build some layout first!" : "Nothing is selected. Close this, select some blocks, then open it again. Or switch to Whole level.");
        else say(w ? fmt::format("I can decorate all {} blocks and {} spikes, plus the background. Tell me the theme.", m_scan.blocks, m_scan.spikes) : fmt::format("Tell me what to draw on the {} selected blocks.", n));
        repaint();
    }
    void setAI(bool on) {
        if (m_busy) return;
        m_ai = on; m_segPainter.select(on);
        if (on && Mod::get()->getSettingValue<std::string>("api-key").empty() && Mod::get()->getSettingValue<std::string>("provider") != "Custom") say("AI mode uses your own key. Press Key to add it. The free painter works without one.");
    }
    void rescan() {
        auto sel = m_lel->m_editorUI->getSelectedObjects();
        if (m_whole) m_scan = scan(m_lel->m_objects, false); else m_scan = sel ? scan(sel, true) : Scan{};
    }
    void stepLimit(int d) {
        if (m_busy) return;
        int v = limit(), st = m_whole ? (v + (d < 0 ? -1 : 0) >= 10000 ? 5000 : 1000) : (v + (d < 0 ? -1 : 0) >= 1000 ? 250 : 50);
        limit() = std::clamp(v + d * st, m_whole ? 1000 : 50, m_whole ? 60000 : 5000); repaint();
    }
    void send() {
        if (m_busy) return;
        m_prompt = utils::string::trim(m_input->getString());
        if (m_scan.shapes.empty()) return setWhole(m_whole);
        if (m_prompt.empty() && !m_image) return say("Type what it should look like first.");
        m_you->setString(("You: " + (m_prompt.empty() ? std::string("copy my picture") : m_prompt)).c_str()); m_input->detachWithIME();
        if (!m_ai) {
            auto r = deco::recipeFromPrompt(m_prompt); if (m_imageColor) { deco::palette(r, *m_imageColor); r.title += " + picture colours"; }
            return accept(std::move(r));
        }
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (auto& s : m_scan.shapes) for (auto p : s.pts) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); }
        auto call = ai::build(m_prompt.empty() ? "Match the attached picture" : m_prompt, fmt::format("{}, {} blocks and {} spikes, {:.0f} x {:.0f} units, at most {} objects", m_whole ? "a whole level" : "one structure", m_scan.blocks, m_scan.spikes, x1 - x0, y1 - y0, limit()), m_image);
        if (!call) return say(call.unwrapErr());
        m_busy = true; say("Thinking about the design...");
        auto c = std::move(call).unwrap();
        m_task.spawn(c.req.post(c.url), [this, provider = c.provider](web::WebResponse res) {
            m_busy = false;
            if (!res.ok()) {
                int code = res.code();
                return say(code == 401 || code == 403 ? "The AI refused that key. Check it in the settings." : code == 429 ? "The AI says you are out of credit or asking too fast. Try later or use the free painter." : fmt::format("The AI could not be reached (code {}). The free painter still works.", code));
            }
            auto r = ai::parseRecipe(ai::replyText(res.json().unwrapOr(matjson::Value()), provider), m_prompt);
            if (!r) return say(r.unwrapErr() + ". Try again.");
            accept(std::move(r).unwrap());
        });
    }
    void accept(deco::Recipe r) {
        m_recipe = std::move(r); m_variant = 1; m_tab = 2; repaint();
        say(fmt::format("Done: {}. {} Press Keep to place it, or Another variant for a new version.", m_recipe->title, m_art.wanted > limit() ? fmt::format("A higher limit would add more detail (up to {}).", m_art.wanted) : "Everything fits in the limit."));
    }
    void attach() {
        if (m_busy) return;
        file::FilePickOptions o; o.filters.push_back({"Images", {"*.png", "*.jpg", "*.jpeg"}});
        m_pick.spawn(file::pick(file::PickMode::OpenFile, o), [this](file::PickResult r) {
            if (!r || !r.unwrap()) return;
            auto path = *r.unwrap(); auto data = file::readBinary(path);
            if (!data || data.unwrap().size() > 6'000'000) return say("I could not read that picture (6 MB is the maximum).");
            auto bytes = data.unwrap(); bool png = bytes.size() > 4 && bytes[0] == 0x89;
            m_image = ai::Image{png ? "image/png" : "image/jpeg", utils::base64::encode(bytes)};
            auto img = new CCImage(); // the free painter borrows the picture's main colour
            if (img->initWithImageData(bytes.data(), static_cast<int>(bytes.size()), png ? CCImage::kFmtPng : CCImage::kFmtJpg)) {
                int bpp = img->hasAlpha() ? 4 : 3, n = img->getWidth() * img->getHeight(); auto px = img->getData(); double s[3] = {}, wsum = 0;
                for (int i = 0; i < n; i += std::max(1, n / 4000)) { float c[3] = {px[i * bpp] / 255.f, px[i * bpp + 1] / 255.f, px[i * bpp + 2] / 255.f}; float w = .05f + std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}); for (int k = 0; k < 3; k++) s[k] += c[k] * w; wsum += w; }
                if (wsum > 0) m_imageColor = deco::RGB{static_cast<float>(s[0] / wsum), static_cast<float>(s[1] / wsum), static_cast<float>(s[2] / wsum)};
            }
            img->release(); paintPill(m_attachNode, ACCENT);
            say(m_ai ? "Got the picture. Tell me what to do with it, then send." : "Got the picture. The free painter will use its colours. AI mode can copy its style.");
        });
    }

    // ---- painting and preview
    void repaint() {
        m_opt.limit = limit(); m_opt.seed = static_cast<uint32_t>(m_variant);
        if (m_recipe && !m_scan.shapes.empty()) m_art = m_whole ? deco::paintLevel(m_scan.shapes, m_scan.info, *m_recipe, m_opt) : deco::paint(m_scan.shapes, *m_recipe, m_opt);
        else m_art = {};
        if (!m_recipe) m_tab = 0;
        refresh();
    }
    static void poly(CCDrawNode* d, deco::Prim const& p, float ox, float oy, float k) {
        CCPoint v[12]; unsigned n = 0; float a = p.rot * .0174533f, c = std::cos(a), s = std::sin(a);
        auto add = [&](float x, float y) { x *= p.sx * (p.fx ? -1 : 1); y *= p.sy * (p.fy ? -1 : 1); v[n++] = CCPoint((p.x + x * c + y * s - ox) * k, (p.y - x * s + y * c - oy) * k); };
        if (p.id == deco::Square) { add(-15, -15); add(15, -15); add(15, 15); add(-15, 15); }
        else if (p.id == deco::Tri) { add(-15, -15); add(15, -15); add(15, 15); }
        else for (int i = 0; i < 12; i++) add(4 * std::cos(i * .5236f), 4 * std::sin(i * .5236f));
        d->drawPolygon(v, n, {p.c.r, p.c.g, p.c.b, p.glow ? GLOW_OPACITY : 1.f}, 0, {0, 0, 0, 0});
    }
    void refresh() {
        m_segTabs.select(m_tab); m_canvas->removeAllChildren();
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (auto& s : m_scan.shapes) for (auto p : s.pts) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); }
        bool any = !m_scan.shapes.empty(); float w = any ? x1 - x0 : 0, h = any ? y1 - y0 : 0, k, ox, oy;
        if (m_whole || !any) { k = PH / 330; ox = m_viewX; oy = -20; } else { k = std::min((PW - 24) / (w + 20), (PH - 24) / (h + 20)); k = std::min(k, 2.f); ox = (x0 + x1) / 2 - PW / 2 / k; oy = (y0 + y1) / 2 - PH / 2 / k; }
        auto back = CCDrawNode::create(); bool themed = m_whole && m_recipe && m_tab > 0 && m_opt.background;
        auto sky = themed ? m_recipe->sky : deco::rgb(40, 86, 196); back->drawRect(CCRect{0, 0, PW, PH}, {sky.r, sky.g, sky.b, 1}, 0, {0, 0, 0, 0});
        if (!themed) { for (float gx = std::ceil(ox / 30) * 30; (gx - ox) * k < PW; gx += 30) back->drawRect(CCRect{(gx - ox) * k, 0, .4f, PH}, {0, 0, 0, .16f}, 0, {0, 0, 0, 0}); for (float gy = std::ceil(oy / 30) * 30; (gy - oy) * k < PH; gy += 30) back->drawRect(CCRect{0, (gy - oy) * k, PW, .4f}, {0, 0, 0, .16f}, 0, {0, 0, 0, 0}); }
        m_canvas->addChild(back);
        auto visible = [&](float x, float r) { return (x + r - ox) * k > 0 && (x - r - ox) * k < PW; };
        if (m_tab == 0 || m_art.prims.empty()) {
            auto d = CCDrawNode::create();
            for (auto& s : m_scan.shapes) { if (!visible(s.pts[0].x, 120)) continue; std::vector<CCPoint> v; for (auto p : s.pts) v.push_back({(p.x - ox) * k, (p.y - oy) * k}); ccColor4F c = s.hazard ? ccColor4F{1, .45f, .45f, 1} : ccColor4F{.91f, .94f, 1, 1}; d->drawPolygon(v.data(), static_cast<unsigned>(v.size()), c, 0, c); }
            m_canvas->addChild(d);
        } else {
            deco::Result full; auto* art = &m_art;
            if (m_tab == 1) { auto o = m_opt; o.limit = m_whole ? 80000 : 6000; full = m_whole ? deco::paintLevel(m_scan.shapes, m_scan.info, *m_recipe, o) : deco::paint(m_scan.shapes, *m_recipe, o); art = &full; } // the design without a limit
            CCDrawNode* d = nullptr; int mode = -1;
            for (auto& p : art->prims) {
                if (!visible(p.x, 20 * std::max(std::abs(p.sx), std::abs(p.sy)) + 8)) continue;
                if (!d || mode != p.glow) { d = CCDrawNode::create(); mode = p.glow; d->setBlendFunc({GL_SRC_ALPHA, static_cast<GLenum>(p.glow ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA)}); m_canvas->addChild(d); }
                poly(d, p, ox, oy, k);
            }
        }
        bool ready = m_recipe && !m_art.prims.empty();
        m_info->setString((m_tab == 0 || !ready ? fmt::format("{:.0f} x {:.0f} units | {} blocks", w, h, m_scan.shapes.size()) : m_tab == 1 ? fmt::format("Full design: {} objects", m_art.wanted) : fmt::format("{} / {} objects", m_art.prims.size(), limit())).c_str()); m_info->limitLabelWidth(PW, .44f, .1f);
        m_sub->setString((ready ? fmt::format("2 colour channels | own editor layer | {}", m_recipe->material) : std::string("Send a prompt to see a design")).c_str()); m_sub->limitLabelWidth(PW, .36f, .1f);
        m_limitLabel->setString(fmt::format("Limit {}", limit()).c_str()); m_limitLabel->limitLabelWidth(66, .44f, .1f);
        m_segEdge.select(m_opt.overhang); paintPill(m_keepNode, ready && !m_busy ? ACCENT : CHIP);
        if (auto l = typeinfo_cast<CCLabelBMFont*>(m_variantNode->getChildByID("label"))) l->setString(fmt::format("Another variant ({})", m_variant).c_str());
    }

    // ---- placing, a slice per frame so big levels do not freeze
    void keep() {
        if (m_busy || !m_recipe || m_art.prims.empty()) return;
        m_channel = channelFor(m_lel); if (!m_channel) return say("This level has no two free colour channels next to each other, so I cannot place anything.");
        std::set<int> layers; for (auto o : CCArrayExt<GameObject*>(m_lel->m_objects)) { layers.insert(o->m_editorLayer); layers.insert(o->m_editorLayer2); }
        m_layer = 1; while (layers.contains(m_layer)) m_layer++;
        if (m_whole && m_opt.background) { setChannel(m_lel, 1000, to3b(m_recipe->sky), false, 1); setChannel(m_lel, 1001, to3b(m_recipe->ground), false, 1); setChannel(m_lel, 1009, to3b(m_recipe->ground), false, 1); m_lel->levelSettingsUpdated(); m_lel->updateLevelColors(); }
        m_placed = CCArray::create(); m_queue = m_art.prims; m_at = 0; m_made = 0; m_busy = true; paintPill(m_keepNode, CHIP); this->schedule(schedule_selector(DecoPopup::placeSome));
    }
    void placeSome(float) {
        size_t end = std::min(m_queue.size(), m_at + 1200);
        std::vector<deco::Prim> part(m_queue.begin() + m_at, m_queue.begin() + end);
        auto made = m_lel->createObjectsFromString(deco::objectString(part, m_channel, m_channel + 1, 0, m_layer, Mod::get()->getSettingValue<bool>("low-detail")), true, true);
        if (made) { m_placed->addObjectsFromArray(made); m_made += static_cast<int>(made->count()); } m_at = end;
        if (m_at < m_queue.size()) return say(fmt::format("Placing... {} / {}", m_at, m_queue.size()));
        this->unschedule(schedule_selector(DecoPopup::placeSome)); m_busy = false;
        if (m_made) m_lel->addToUndoList(UndoObject::createWithArray(m_placed, UndoCommand::Paste), false); // one Undo removes it all
        m_lel->m_editorUI->updateButtons();
        Notification::create(fmt::format("Placed {} objects on editor layer {}", m_made, m_layer), NotificationIcon::Success)->show();
        this->onClose(nullptr);
    }
    void confirmRemove() {
        if (m_busy) return;
        createQuickPopup("Remove deco", "This deletes <cr>everything DecoSmith placed</c> in this level. Your own blocks stay. It <cr>can't be undone</c>.", "Cancel", "Remove", [self = Ref(this)](auto, bool yes) {
            if (!yes) return; int n = removeAll(self->m_lel); self->rescan(); self->repaint(); self->say(n ? fmt::format("Removed {} objects.", n) : "There was no DecoSmith deco in this level.");
        });
    }
    void onClose(CCObject* o) override { if (m_at < m_queue.size() && m_busy) return; Popup::onClose(o); }

public:
    static DecoPopup* create(LevelEditorLayer* l) {
        auto p = new DecoPopup(); if (p->init(l)) { p->autorelease(); return p; } delete p; return nullptr;
    }
};

// ------------------------------------------------------------------ the button in the editor
class $modify(DecoEditorUI, EditorUI) {
    struct Fields { CCMenu* m_own = nullptr; };
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        // next frame, so every mod has finished naming the editor's menus
        Loader::get()->queueInMainThread([self = Ref(this)] { self->addDecoButton(); });
        return true;
    }
    void addDecoButton() {
        auto spr = CircleButtonSprite::createWithSprite("icon.png"_spr, 1.f, CircleBaseColor::Green, CircleBaseSize::Small);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(DecoEditorUI::onDeco)); btn->setID("deco-button"_spr);
        if (auto menu = this->getChildByID("editor-buttons-menu")) { menu->addChild(btn); menu->updateLayout(); return; }
        auto own = CCMenu::create(); own->setID("deco-menu"_spr); auto win = CCDirector::get()->getWinSize();
        own->setPosition({win.width - 130, win.height - 24}); own->addChild(btn); this->addChild(own, 10); m_fields->m_own = own;
    }
    void showUI(bool show) { EditorUI::showUI(show); if (m_fields->m_own) m_fields->m_own->setVisible(show); }
    void onDeco(CCObject*) {
        if (m_editorLayer->m_playbackMode != PlaybackMode::Not) return; // not while playtesting
        if (auto p = DecoPopup::create(m_editorLayer)) p->show();
    }
};
