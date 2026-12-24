#pragma once

#include "sprites.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace tidewick {

using Words = std::vector<std::string>;

struct Controls {
    float move = 0;
    bool jump = false;
    bool run = false;
    bool down = false;
    bool up = false;
    bool hook = false;
    bool pause = false;
    bool confirm = false;
    bool back = false;
    float aspect = 16.0f / 9.0f;
};

struct Cue {
    std::string name;
    float x = 0;
    float y = 0;
    float volume = 1;
    float near = 8;
    float far = 80;
    bool spatial = true;
};

struct Mix {
    float rain = 0;
    float downpour = 0;
    float wind = 0;
    float gale = 0;
    float sea = 0;
    float surf = 0;
    float gutter = 0;
    float machines = 0;
    float listenerX = 0;
    float listenerY = 0;
    float seaX = 0;
    float seaY = 0;
    int music = 0;
    float musicVolume = 0.4f;
    bool quit = false;
};

enum Layer {
    SkyLayer,
    CloudFlashLayer,
    BoltLayer,
    FarLayer,
    MidLayer,
    NearLayer,
    HazeLayer,
    BackLayer,
    BackLitLayer,
    CastShadowLayer,
    WaterLayer,
    DeepGlowLayer,
    TileLayerIndex,
    ActorLayer,
    HeroLayer,
    FrontWaterLayer,
    GlowLayer,
    RainLayer,
    FlashLayer,
    ShadeLayer,
    HudLayer,
    LayerCount
};

struct LampLight {
    float x = 0;
    float y = 0;
    float height = 1;
    float r = 1;
    float g = 1;
    float b = 1;
    float radius = 1;
    float intensity = 0;
    float size = 0.3f;
};

struct ShadowArea {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
};

struct Tint {
    float r = 1;
    float g = 1;
    float b = 1;
};

class Game {
public:
    Game();

    int atlasCount() const;
    numen::render::Atlas atlas(int index) const;
    numen::render::Atlas normalAtlas(int index) const;
    void dropImages();
    int sceneryVersion() const;

    int layerCount() const { return LayerCount; }
    int layerAtlas(int layer) const;
    bool layerAdditive(int layer) const;
    bool layerLit(int layer) const;
    int layerNormals(int layer) const;
    std::vector<LampLight> lamps() const;
    Tint ambient() const;
    ShadowArea shadowArea() const;
    int maskVersion() const;
    numen::render::Atlas mask() const;

    void tick(const Controls &controls);
    void draw(int layer, float aspect, numen::render::SpriteBatch &batch);
    std::array<float, 6> view(int layer, float aspect) const;

    std::vector<Cue> cues();
    Mix mix() const;
    void pointer(float x, float y, bool pressed, bool released);

    std::string command(const Words &words);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
