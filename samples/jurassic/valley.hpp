#pragma once

#include "mesh.hpp"
#include "stride.hpp"
#include "terrain.hpp"

#include <array>
#include <memory>
#include <vector>

namespace jurassic {

enum class Plant { Conifer, Sapling, TreeFern, Cycad, Fern, Horsetail, Boulder, Log };

inline constexpr int kPlants = 8;
inline constexpr int kLevels = 3;

nvmen::render::MeshData plant(Plant kind, std::uint32_t seed, int level);
nvmen::render::MeshData wood(Plant kind, std::uint32_t seed);
nvmen::render::SurfaceMaps bark(std::uint32_t seed);

struct Growth {
    Plant kind = Plant::Fern;
    int variant = 0;
    Vec3 place;
    float turn = 0;
    float size = 1;
    float lean = 0;
};

float riverAt(float z);
float riverWidth(float z);

struct Beat {
    float time = 0;
    float speed = 0;
    float look = 0;
    float bow = 0;
    float jaw = 0;
    float crouch = 0;
    float alarm = 0;
    float lean = 0;
};

enum class Call { None, Boom, Roar, Growl, Honk, Grunt };

struct Voice {
    float time = 0;
    int actor = 0;
    Call call = Call::None;
    float power = 1;
};

struct Actor {
    Kind kind = Kind::Allosaurus;
    std::shared_ptr<Walker> walker;
    std::vector<Beat> beats;
    std::shared_ptr<const Track> track;

    Bearing at(float time) const;
};

struct Tread {
    Vec3 place;
    float weight = 1;
    int kind = 0;
    int actor = 0;
    float speed = 0;
};

struct Eye {
    Vec3 place;
    Vec3 target;
    float lens = 0.8f;
    float roll = 0;
    int shot = 0;
    float into = 0;
};

class Valley {
public:
    explicit Valley(float detail = 1);

    const nvmen::procedural::Heightfield &ground() const { return *ground_; }
    const nvmen::procedural::Heightfield &distant() const { return *distant_; }
    nvmen::procedural::Heightfield nearLand() const { return *ground_; }
    nvmen::procedural::Heightfield farLand() const { return *distant_; }
    std::vector<Growth> growth() const { return growth_; }
    std::vector<Vec3> places(Plant kind, int variant) const;

    int actors() const { return static_cast<int>(actors_.size()); }
    const Actor &actor(int k) const { return actors_[static_cast<std::size_t>(k)]; }
    Kind kindOf(int k) const { return actor(k).kind; }
    float sizeOf(int k) const { return actor(k).walker->size(); }
    void pose(float time);
    Eye eye(float time) const;
    nvmen::render::MeshData soft(int actor, int level) const;
    nvmen::render::MeshData hard(int actor, int level) const;
    Vec3 middle(int actor) const;
    Vec3 mouth(int actor) const;
    std::vector<Tread> treads(float before, float after) const;
    int shots() const;
    float shotStart(int k) const;
    std::vector<Voice> voices() const { return voices_; }
    float length() const;

private:
    void shape();
    void grow();
    void cast(float detail);
    Vec3 spot(int actor, Vec3 offset, float time) const;

    std::shared_ptr<nvmen::procedural::Heightfield> ground_;
    std::shared_ptr<nvmen::procedural::Heightfield> distant_;
    std::vector<Growth> growth_;
    std::vector<Actor> actors_;
    std::vector<Voice> voices_;
    std::array<std::vector<std::shared_ptr<const Beast>>, kKinds> coats_;
};

}
