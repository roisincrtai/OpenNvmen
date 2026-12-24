#pragma once

#include "state.hpp"

#include <deque>
#include <memory>

namespace tidewick {

struct World {
    rnd::Atlas tiles{2048, 2048, 2};
    rnd::Atlas actors{2048, 2048, 2};
    rnd::Atlas props{2048, 2048, 2};
    rnd::Atlas cast{4096, 2048, 1};
    rnd::Atlas mask{256, 144, 0};
    Vec2 maskLow;
    int maskVersion = 0;
    std::uint64_t maskSum = 0;
    bool gpuLighting = true;
    bool heroHidden = false;
    Random fx{977};
    mutable bool deferring = false;
    std::unique_ptr<rnd::Atlas> scenery;
    std::array<std::vector<std::uint8_t>, 5> normals;
    bool normalsMade = false;
    Frames frames;
    int sceneryLevel = -1;
    int sceneryVersion = 0;

    Phase phase = Phase::Title;
    Phase before = Phase::Playing;
    int level = 0;
    LevelPlan plan;
    phys::TileGrid grid;
    std::vector<int> depth;
    std::vector<int> variant;
    std::vector<Material> material;
    std::vector<Vec2> hidden;
    std::vector<float> reveal;
    phys::PlatformerController hero;
    phys::Solids solids;
    std::vector<Lamp> lamps;
    std::vector<Vial> vials;
    std::vector<Enemy> enemies;
    std::vector<Ring> rings;
    std::vector<Decor> decor;
    std::vector<Vent> vents;
    std::vector<Vec2> crates;
    std::vector<Vec2> dripSources;
    std::vector<float> seaWalls;
    std::vector<Drip> drips;
    int heroSeq = 0, heroFrame = 0, heroPrev = 0;
    float heroBlend = 0;
    Vec2 goal;
    Vec2 start;
    Vec2 respawn;
    Vec2 powerAt;
    bool powerTaken = true;
    Rope rope;
    Boss boss;

    bool hasCoat = false, hasHook = false, hasLantern = false;
    bool gliding = false;
    int score = 0, lives = 3, collected = 0, totalVials = 0, litLamps = 0, deaths = 0, stomps = 0;
    int nextLife = 100;
    float levelTime = 0;
    float totalTime = 0;
    float timer = 0;
    float invulnerable = 0;
    float clock = 0;
    float stride = 0;
    float lastStride = 0;
    bool wasGrounded = false;
    float fallSpeed = 0;
    float flapTimer = 0;
    bool jumpHeld = false, hookHeld = false, pauseHeld = false, confirmHeld = false, upHeld = false, downHeld = false, backHeld = false, sideHeld = false;
    float kindle = 0;
    float squashX = 1, squashY = 1;
    std::string event;
    std::string banner;
    float bannerTime = 0;

    rnd::Camera2D camera;
    float aspect = 16.0f / 9.0f;
    Random rng{7};
    rnd::Particles2D spray{1600, 3};
    rnd::Particles2D embers{600, 5};
    rnd::Particles2D steam{500, 9};
    std::vector<Streak> streaks;
    std::vector<Fog> fog;
    Bolt bolt;
    float flash = 0;
    float nextStrike = 4;
    float wind = 0;
    float gust = 0;
    std::vector<Pending> pending;
    std::vector<Cue> queue;
    std::deque<std::string> heard;
    float ambientTimer = 0;
    float bellTimer = 6;
    float hornTimer = 18;

    int menu = 0;
    int chosen = 0;
    std::vector<MenuItem> items;
    Vec2 pointer{-10, -10};
    bool pointerSeen = false;
    bool quit = false;
    float titleClock = 0;
    float endingClock = 0;

    World();
    void paintScenery(int index);
    void load(int index, bool fresh);
    void spawn(bool afterDeath = false);
    void reset();
    void begin(int index);

    void tick(const Controls &c);
    void play(const Controls &c);
    void glide(const Controls &c);
    void swing(const Controls &c, bool hookPressed);
    void throwRope(bool aimed, Vec2 aim);
    void releaseRope(bool boost);
    void enemiesStep();
    void bossStep();
    void weather();
    void lightning();
    void particles();
    void animate();
    const char *animationName() const;
    void buildMask();
    bool gpuLit(int layer) const;
    void dripping();
    float visibility(Vec2 from, Vec2 to) const;
    void drawParticles(rnd::SpriteBatch &batch, const rnd::Particles2D &system, const std::vector<Light> &list, bool lit) const;
    void drawRain(rnd::SpriteBatch &batch, Vec2 parallax, int count, float length, float width, float alpha, std::uint32_t seed) const;
    void hurt(bool water);
    void dying();
    void clearing();
    void ending();
    void menus(const Controls &c);
    void choose(int index);
    void buildMenu();
    void click(Vec2 hud);

    void cue(const std::string &name, Vec2 at, float volume = 1, bool spatial = true, float near = 8, float far = 80);
    void footstep(bool heavy);
    Material groundMaterial() const;
    Material materialAt(int c, int r) const;
    bool solidAt(int c, int r) const;
    float surfaceBelow(float x, float y) const;
    std::vector<Light> lights() const;
    Rgba lightAt(Vec2 p, const std::vector<Light> &list) const;
    Vec2 grip() const { return hero.body.position + Vec2{0, 1.45f}; }
    phys::Box2 heroBox() const { return hero.body.box(); }
    float waterY(float x) const;

    void draw(int layer, float aspect, rnd::SpriteBatch &batch);
    void drawHud(rnd::SpriteBatch &batch);
    float text(rnd::SpriteBatch &batch, const std::string &words, Vec2 at, float height, Rgba colour, float align) const;
    std::array<float, 6> view(int layer, float aspect) const;
    float hudWidth() const { return 9 * aspect; }

    std::string status() const;
    std::string heroJson() const;
    std::string worldJson() const;
    std::string bossJson() const;
    std::string command(const Words &words);
    Mix mix() const;
};

std::string jsonText(const std::string &s);
std::string pair(Vec2 p);

}
