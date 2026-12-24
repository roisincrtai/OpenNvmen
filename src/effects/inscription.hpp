#pragma once

#include "math.hpp"

#include <string>
#include <vector>

namespace numen::effects {

struct Facet {
    std::vector<Vec2> outline;
    float light = 1;
};

struct InscriptionRecipe {
    float height = 1;
    float tracking = 0.14f;
    float thick = 0.135f;
    float thin = 0.075f;
    float serif = 0.045f;
    float depth = 0.62f;
};

std::string romanised(const std::string &text);
float inscribedWidth(const std::string &text, const InscriptionRecipe &recipe);
std::vector<Facet> inscribe(const std::string &text, const InscriptionRecipe &recipe);

}
