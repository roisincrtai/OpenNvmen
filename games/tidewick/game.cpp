#include "game.hpp"

#include "world.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace tidewick {

struct Game::State : World {};

namespace {

const char *phaseName(Phase p) {
    switch (p) {
    case Phase::Title: return "title";
    case Phase::Playing: return "playing";
    case Phase::Paused: return "paused";
    case Phase::Dying: return "dying";
    case Phase::Cleared: return "cleared";
    case Phase::Over: return "over";
    case Phase::Ending: return "ending";
    }
    return "unknown";
}

const char *kindName(Kind k) {
    switch (k) {
    case Kind::Crab: return "crab";
    case Kind::Eel: return "eel";
    case Kind::Whelk: return "whelk";
    case Kind::Moth: return "moth";
    }
    return "unknown";
}

const char *powerName(Power p) {
    switch (p) {
    case Power::Coat: return "coat";
    case Power::Hook: return "grapnel";
    case Power::Lantern: return "lantern";
    case Power::None: return "none";
    }
    return "none";
}

std::string number(float v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", double(v));
    return text;
}

std::string flag(bool b) { return b ? "true" : "false"; }

float parse(const std::string &s, float otherwise) {
    char *end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    return end == s.c_str() ? otherwise : v;
}

std::string failed(const std::string &message) { return "{\"ok\":false,\"error\":" + jsonText(message) + "}"; }

}

std::string World::status() const {
    std::ostringstream o;
    o << "{\"ok\":true,\"phase\":\"" << phaseName(phase) << "\",\"level\":" << level << ",\"levels\":" << levelCount() << ",\"name\":" << jsonText(plan.name)
      << ",\"score\":" << score << ",\"lives\":" << lives << ",\"vials\":" << collected << ",\"levelVials\":" << totalVials << ",\"lamps\":" << litLamps
      << ",\"lampCount\":" << lamps.size() << ",\"stomps\":" << stomps << ",\"deaths\":" << deaths << ",\"coat\":" << flag(hasCoat) << ",\"grapnel\":" << flag(hasHook)
      << ",\"lantern\":" << flag(hasLantern) << ",\"power\":\"" << powerName(plan.power) << "\",\"powerTaken\":" << flag(powerTaken) << ",\"menu\":" << menu
      << ",\"chosen\":" << chosen << ",\"items\":[";
    for (std::size_t i = 0; i < items.size(); ++i) o << (i ? "," : "") << jsonText(items[i].text);
    o << "],\"boxes\":[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        float w = hudWidth();
        Vec2 c = (items[i].low + items[i].high) * 0.5f;
        o << (i ? "," : "") << "[" << number(c.x / w * 2 - 1) << "," << number(c.y / 9 * 2 - 1) << "]";
    }
    o << "],\"event\":" << jsonText(event) << ",\"banner\":" << jsonText(bannerTime > 0 ? banner : "") << ",\"time\":" << number(levelTime)
      << ",\"total\":" << number(totalTime) << ",\"ending\":" << number(endingClock) << ",\"quit\":" << flag(quit) << "}";
    return o.str();
}

std::string World::heroJson() const {
    std::ostringstream o;
    o << "{\"ok\":true,\"position\":" << pair(hero.body.position) << ",\"velocity\":" << pair(hero.body.velocity) << ",\"grounded\":" << flag(hero.grounded)
      << ",\"motion\":\"" << phys::motionName(hero.motion) << "\",\"facing\":\"" << (hero.facingRight ? "right" : "left") << "\",\"gliding\":" << flag(gliding)
      << ",\"rope\":" << flag(rope.active) << ",\"anchor\":" << pair(rope.anchor) << ",\"ropeLength\":" << number(rope.length)
      << ",\"invulnerable\":" << number(invulnerable) << ",\"ground\":\"" << (groundMaterial() == Wood ? "wood" : groundMaterial() == Metal ? "metal" : groundMaterial() == Slate ? "slate" : groundMaterial() == Rock ? "rock" : "cobble")
      << "\",\"respawn\":" << pair(respawn) << ",\"stride\":" << number(stride) << ",\"animation\":\"" << animationName() << "\",\"frame\":" << heroFrame
      << ",\"blend\":" << number(heroBlend) << "}";
    return o.str();
}

std::string World::worldJson() const {
    std::ostringstream o;
    int alive = 0;
    for (const Enemy &e : enemies) alive += e.alive ? 1 : 0;
    float revealed = 0;
    for (float r : reveal) revealed += r > 0.45f ? 1.0f : 0.0f;
    o << "{\"ok\":true,\"columns\":" << plan.columns << ",\"rows\":" << plan.rows << ",\"water\":" << plan.water << ",\"start\":" << pair(start) << ",\"goal\":" << pair(goal)
      << ",\"camera\":" << pair(camera.centre) << ",\"view\":[" << number(camera.viewLow(aspect).x) << "," << number(camera.viewLow(aspect).y) << ","
      << number(camera.viewHigh(aspect).x) << "," << number(camera.viewHigh(aspect).y) << "]" << ",\"enemies\":" << enemies.size() << ",\"alive\":" << alive << ",\"rings\":[";
    for (std::size_t i = 0; i < rings.size(); ++i) o << (i ? "," : "") << pair(rings[i].position);
    o << "],\"lampsAt\":[";
    for (std::size_t i = 0; i < lamps.size(); ++i) o << (i ? "," : "") << pair(lamps[i].position);
    o << "],\"vialsAt\":[";
    bool first = true;
    for (const Vial &v : vials) {
        if (v.taken) continue;
        o << (first ? "" : ",") << pair(v.position);
        first = false;
    }
    o << "],\"powerAt\":" << pair(powerAt) << ",\"foes\":[";
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const Enemy &e = enemies[i];
        o << (i ? "," : "") << "{\"kind\":\"" << kindName(e.kind) << "\",\"alive\":" << flag(e.alive) << ",\"at\":" << pair(e.body.position) << ",\"active\":" << flag(e.active) << "}";
    }
    o << "],\"hidden\":" << hidden.size() << ",\"revealed\":" << int(revealed) << ",\"flash\":" << number(flash) << ",\"nextStrike\":" << number(nextStrike)
      << ",\"thunderPending\":" << pending.size() << ",\"wind\":" << number(wind) << ",\"rain\":" << streaks.size() << ",\"particles\":" << (spray.live() + embers.live() + steam.live())
      << ",\"scenery\":" << sceneryVersion << ",\"lighting\":\"" << (gpuLighting ? "gpu" : "cpu") << "\",\"mask\":" << maskVersion << ",\"normals\":" << (normalsMade ? 1 : 0)
      << ",\"drips\":" << drips.size() << ",\"heard\":[";
    for (std::size_t i = 0; i < heard.size(); ++i) o << (i ? "," : "") << jsonText(heard[i]);
    o << "]}";
    return o.str();
}

std::string World::bossJson() const {
    std::ostringstream o;
    o << "{\"ok\":true,\"present\":" << flag(boss.present) << ",\"state\":" << jsonText(boss.state) << ",\"health\":" << boss.health << ",\"defeated\":" << flag(boss.defeated)
      << ",\"stuck\":" << flag(boss.stuck) << ",\"claw\":" << pair(boss.claw) << ",\"hull\":" << pair(boss.hull) << ",\"rise\":" << number(boss.rise) << "}";
    return o.str();
}

std::string World::command(const Words &words) {
    if (words.empty()) return failed("no command");
    const std::string &name = words[0];
    auto arg = [&](std::size_t i, float otherwise) { return i < words.size() ? parse(words[i], otherwise) : otherwise; };
    if (name == "game") return status();
    if (name == "hero") {
        if (words.size() > 2 && words[1] == "shield") {
            invulnerable = std::max(0.0f, std::stof(words[2]));
            return heroJson();
        }
        if (words.size() > 2 && words[1] == "hidden") {
            heroHidden = words[2] == "1" || words[2] == "true";
            return heroJson();
        }
        if (words.size() > 1) return failed("hero takes shield SECONDS or hidden 1|0");
        return heroJson();
    }
    if (name == "world") return worldJson();
    if (name == "boss") {
        if (words.size() > 1 && words[1] == "hit") {
            if (!boss.present || boss.health <= 0) return failed("no boss to hit");
            --boss.health;
            boss.hurt = 1;
            score += 1000;
            boss.stuck = false;
            boss.steam = 0;
            boss.state = "recoil";
            boss.timer = 0;
            solids.clear();
            cue("ring", boss.claw, 1.0f, true, 20, 200);
        }
        return bossJson();
    }
    if (name == "level") {
        int index = int(arg(1, float(level)));
        if (index < 0 || index >= levelCount()) return failed("no such level");
        load(index, true);
        phase = Phase::Playing;
        items.clear();
        return status();
    }
    if (name == "warp") {
        if (words.size() < 3) return failed("warp needs x and y");
        Vec2 to{arg(1, hero.body.position.x), arg(2, hero.body.position.y)};
        rope = Rope{};
        hero.place(to);
        hero.body.velocity = Vec2{};
        camera.snap(to, aspect);
        return heroJson();
    }
    if (name == "strike") {
        nextStrike = 0;
        return status();
    }
    if (name == "lighting") {
        std::string which = words.size() > 1 ? words[1] : "";
        if (which == "gpu") gpuLighting = true;
        else if (which == "cpu") gpuLighting = false;
        else if (!which.empty()) return failed("lighting is gpu or cpu");
        return status();
    }
    if (name == "power") {
        std::string which = words.size() > 1 ? words[1] : "";
        if (which == "coat") hasCoat = true;
        else if (which == "grapnel") hasHook = true;
        else if (which == "lantern") hasLantern = true;
        else return failed("power is coat, grapnel or lantern");
        return status();
    }
    if (name == "lives") {
        lives = std::max(0, int(arg(1, float(lives))));
        return status();
    }
    if (name == "choose") {
        int index = int(arg(1, float(menu)));
        if (index < 0 || index >= int(items.size())) return failed("no such menu item");
        choose(index);
        return status();
    }
    if (name == "pause") {
        if (phase == Phase::Playing) {
            before = phase;
            phase = Phase::Paused;
            menu = 0;
            buildMenu();
        }
        return status();
    }
    if (name == "title") {
        reset();
        return status();
    }
    return failed("unknown game command " + name);
}

Game::Game() : state_(std::make_shared<State>()) {}

int Game::atlasCount() const { return 5; }

numen::render::Atlas Game::atlas(int index) const {
    switch (index) {
    case 0: return state_->tiles;
    case 1: return state_->actors;
    case 2: return state_->props;
    case 4: return state_->cast;
    default: return *state_->scenery;
    }
}

numen::render::Atlas Game::normalAtlas(int index) const {
    numen::render::Atlas out = atlas(index);
    const std::vector<std::uint8_t> &bytes = state_->normals[std::size_t(std::clamp(index, 0, 4))];
    numen::procedural::Image &image = out.image();
    if (bytes.size() != std::size_t(image.width()) * std::size_t(image.height()) * 4) return out;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            std::size_t k = (std::size_t(y) * std::size_t(image.width()) + std::size_t(x)) * 4;
            image.set(x, y, numen::procedural::Rgba{float(bytes[k]) / 255, float(bytes[k + 1]) / 255, float(bytes[k + 2]) / 255, float(bytes[k + 3]) / 255});
        }
    return out;
}

void Game::dropImages() {
    state_->tiles.dropImage();
    state_->actors.dropImage();
    state_->props.dropImage();
    state_->cast.dropImage();
    for (auto &bytes : state_->normals) std::vector<std::uint8_t>().swap(bytes);
    if (state_->scenery) state_->scenery->dropImage();
}

int Game::sceneryVersion() const { return state_->sceneryVersion; }

int Game::layerAtlas(int layer) const {
    switch (layer) {
    case SkyLayer:
    case CloudFlashLayer:
    case FarLayer:
    case MidLayer:
    case NearLayer: return 3;
    case BackLayer:
    case BackLitLayer: return 2;
    case TileLayerIndex: return 0;
    case HeroLayer:
    case CastShadowLayer: return 4;
    default: return 1;
    }
}

bool Game::layerAdditive(int layer) const {
    switch (layer) {
    case CloudFlashLayer:
    case BoltLayer:
    case BackLitLayer:
    case DeepGlowLayer:
    case GlowLayer:
    case FlashLayer: return true;
    default: return false;
    }
}

void Game::tick(const Controls &controls) {
    World &w = *state_;
    if (std::fabs(controls.aspect - w.aspect) > 1e-3f && !w.items.empty()) {
        w.aspect = controls.aspect;
        w.buildMenu();
    }
    w.tick(controls);
    if (w.gpuLighting) w.buildMask();
}

bool Game::layerLit(int layer) const { return state_->gpuLit(layer); }

int Game::layerNormals(int layer) const { return layerLit(layer) ? layerAtlas(layer) : -1; }

std::vector<LampLight> Game::lamps() const {
    const World &w = *state_;
    std::vector<Light> list = w.lights();
    Vec2 centre = w.camera.centre;
    std::stable_sort(list.begin(), list.end(), [centre](const Light &a, const Light &b) {
        Vec2 da = a.position - centre, db = b.position - centre;
        return numen::dot(da, da) - a.radius * a.radius < numen::dot(db, db) - b.radius * b.radius;
    });
    std::vector<LampLight> out;
    for (const Light &l : list) {
        if (out.size() >= 24) break;
        LampLight g;
        g.x = l.position.x;
        g.y = l.position.y;
        g.height = l.height;
        g.r = l.colour.r;
        g.g = l.colour.g;
        g.b = l.colour.b;
        g.radius = l.radius * 0.9f;
        g.intensity = l.strength * 0.85f;
        g.size = l.shadows ? 0.45f : 0.25f;
        out.push_back(g);
    }
    return out;
}

Tint Game::ambient() const {
    const World &w = *state_;
    bool was = w.deferring;
    w.deferring = false;
    Rgba a = w.lightAt(w.camera.centre, {});
    w.deferring = was;
    return Tint{a.r, a.g, a.b};
}

ShadowArea Game::shadowArea() const {
    const World &w = *state_;
    if (!w.gpuLighting) return ShadowArea{};
    return ShadowArea{w.maskLow.x, w.maskLow.y, float(w.mask.width()) / 4, float(w.mask.height()) / 4};
}

int Game::maskVersion() const { return state_->maskVersion; }

numen::render::Atlas Game::mask() const { return state_->mask; }

void Game::draw(int layer, float aspect, numen::render::SpriteBatch &batch) { state_->draw(layer, aspect, batch); }

std::array<float, 6> Game::view(int layer, float aspect) const { return state_->view(layer, aspect); }

std::vector<Cue> Game::cues() {
    std::vector<Cue> out;
    out.swap(state_->queue);
    return out;
}

Mix Game::mix() const { return state_->mix(); }

void Game::pointer(float x, float y, bool pressed, bool released) {
    World &w = *state_;
    (void)released;
    Vec2 hud{(x + 1) * 0.5f * w.hudWidth(), (y + 1) * 0.5f * 9.0f};
    w.pointer = hud;
    w.pointerSeen = true;
    for (std::size_t i = 0; i < w.items.size(); ++i) {
        const MenuItem &m = w.items[i];
        if (hud.x >= m.low.x && hud.x <= m.high.x && hud.y >= m.low.y && hud.y <= m.high.y && w.menu != int(i)) {
            w.menu = int(i);
            w.cue("menu", w.camera.centre, 0.4f, false);
        }
    }
    if (!pressed) return;
    if (!w.items.empty()) {
        w.click(hud);
        return;
    }
    if (w.phase == Phase::Playing && w.hasHook) {
        if (w.rope.active) w.releaseRope(false);
        else w.throwRope(true, w.camera.toWorld(Vec2{x, y}, w.aspect));
    }
}

std::string Game::command(const Words &words) { return state_->command(words); }

}
