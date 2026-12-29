#pragma once

#include "../starfarer/orchestra.hpp"
#include "../starfarer/sheet.hpp"

#include <memory>

namespace jurassic {

inline constexpr double kFilm = 206;
inline constexpr double kPassage = kFilm / 8;

std::shared_ptr<const starfarer::Sheet> firstLight();
starfarer::Orchestra players(int workers, double startSeconds);

}
