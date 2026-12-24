#include "state.hpp"

namespace tidewick {

namespace {

struct Builder {
    LevelPlan &plan;

    Builder(LevelPlan &p, int columns, int rows) : plan(p) {
        plan.columns = columns;
        plan.rows = rows;
        plan.cells.assign(std::size_t(rows), std::string(std::size_t(columns), ' '));
    }
    void put(int x, int y, char c) {
        if (x < 0 || y < 0 || x >= plan.columns || y >= plan.rows) return;
        plan.cells[std::size_t(y)][std::size_t(x)] = c;
    }
    void fill(int x0, int x1, int y0, int y1, char c) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) put(x, y, c);
    }
    void row(int x0, int x1, int y, char c) { fill(x0, x1, y, y + 1, c); }
    void vials(int x0, int x1, int y) {
        for (int x = x0; x < x1; ++x) put(x, y, 'o');
    }
    void arc(int x0, int x1, int y, int height) {
        int n = x1 - x0;
        for (int i = 0; i < n; ++i) {
            float t = n > 1 ? float(i) / float(n - 1) : 0.5f;
            put(x0 + i, y + int(std::lround(4 * t * (1 - t) * float(height))), 'o');
        }
    }
    void house(int x0, int x1, int top) {
        fill(x0, x1, 0, top - 2, 'B');
        fill(x0, x1, top - 2, top, 'S');
    }
};

LevelPlan quay() {
    LevelPlan p;
    p.name = "THE QUAY";
    p.water = 2;
    p.power = Power::Coat;
    p.music = 1;
    p.ambient = {0.4f, 0.45f, 0.58f, 1};
    p.rain = 0.7f;
    p.wind = 0.35f;
    p.storm = 0.45f;
    p.gutters = true;
    Builder b(p, 172, 22);
    b.fill(0, 30, 0, 5, '#');
    b.put(2, 5, '1');
    b.put(8, 5, '2');
    b.put(15, 5, '3');
    b.put(22, 5, '1');
    b.put(3, 5, 'P');
    b.put(6, 5, 'L');
    b.put(24, 5, 'L');
    b.vials(9, 14, 6);
    b.put(12, 5, 'r');
    b.put(17, 5, 'k');
    b.put(18, 5, 'k');
    b.put(18, 6, 'k');
    b.put(18, 8, 'o');
    b.put(17, 7, 'o');
    b.put(22, 6, 'c');
    b.put(28, 5, 'd');
    b.put(30, 0, 'b');
    b.put(31, 0, 'e');
    b.fill(33, 60, 2, 5, '=');
    b.put(40, 5, 'L');
    b.row(44, 49, 6, '-');
    b.vials(44, 49, 8);
    b.put(37, 5, 'n');
    b.put(52, 6, 'c');
    b.arc(54, 59, 6, 2);
    b.put(61, 0, 'e');
    b.fill(63, 92, 0, 5, '#');
    b.put(64, 5, '2');
    b.put(78, 5, '1');
    b.put(66, 5, 'L');
    b.fill(69, 70, 5, 6, '#');
    b.fill(70, 77, 5, 7, '#');
    b.put(74, 7, '*');
    b.vials(70, 74, 8);
    b.put(82, 6, 'c');
    b.fill(84, 86, 5, 7, '#');
    b.fill(86, 92, 5, 9, 'B');
    b.put(89, 9, 'L');
    b.arc(93, 101, 7, 2);
    b.put(96, 0, 'e');
    b.put(99, 0, 'e');
    b.put(94, 0, 'b');
    b.fill(102, 142, 0, 5, '#');
    for (int i = 0; i < 6; ++i) b.put(103 + i * 6, 5, char('1' + (i % 3)));
    b.put(106, 5, 'L');
    b.put(126, 5, 'L');
    b.row(112, 118, 6, '-');
    b.row(118, 123, 8, '-');
    b.vials(112, 118, 8);
    b.vials(118, 123, 10);
    b.put(110, 6, 'c');
    b.put(124, 6, 'c');
    b.put(135, 6, 'c');
    b.put(130, 5, 'n');
    b.put(132, 5, 'r');
    b.put(140, 5, 'd');
    b.put(143, 0, 'e');
    b.fill(146, 172, 0, 5, '#');
    b.put(147, 5, '3');
    b.put(153, 5, '2');
    b.put(150, 5, 'L');
    b.vials(152, 158, 6);
    b.put(162, 5, 'G');
    b.fill(169, 172, 5, 22, 'B');
    return p;
}

LevelPlan rooftops() {
    LevelPlan p;
    p.name = "THE SLATE ROOFS";
    p.water = 0;
    p.power = Power::Hook;
    p.music = 2;
    p.ambient = {0.39f, 0.44f, 0.57f, 1};
    p.rain = 0.8f;
    p.wind = 0.6f;
    p.storm = 0.55f;
    Builder b(p, 186, 24);
    b.house(0, 15, 9);
    b.put(2, 9, 'P');
    b.put(5, 9, 'L');
    b.put(8, 9, '*');
    b.fill(12, 14, 9, 11, 'B');
    b.put(12, 11, 'x');
    b.put(19, 14, 'O');
    b.house(24, 38, 9);
    b.put(27, 9, 'L');
    b.vials(28, 33, 10);
    b.fill(34, 36, 9, 11, 'B');
    b.put(34, 11, 'x');
    b.put(31, 12, 'm');
    b.house(42, 62, 7);
    b.put(45, 7, 'L');
    b.row(47, 54, 8, '_');
    b.vials(47, 54, 10);
    b.put(55, 10, 'm');
    b.put(65, 12, 'O');
    b.put(69, 13, 'O');
    b.house(72, 92, 9);
    b.put(76, 9, 'L');
    b.fill(80, 82, 9, 11, 'B');
    b.put(80, 11, 'x');
    b.fill(86, 88, 9, 11, 'B');
    b.put(86, 11, 'x');
    b.arc(82, 86, 10, 2);
    b.put(84, 13, 'm');
    b.house(95, 110, 11);
    b.put(98, 11, 'L');
    b.vials(100, 108, 12);
    b.house(110, 128, 8);
    b.put(118, 11, 'm');
    b.put(124, 10, 'm');
    b.vials(113, 118, 9);
    b.put(132, 13, 'O');
    b.put(137, 13, 'O');
    b.house(140, 160, 9);
    b.put(144, 9, 'L');
    b.row(150, 157, 10, '_');
    b.vials(150, 157, 12);
    b.put(158, 12, 'm');
    b.house(164, 186, 9);
    b.put(167, 9, 'L');
    b.vials(170, 176, 10);
    b.put(178, 9, 'G');
    b.fill(184, 186, 9, 24, 'B');
    return p;
}

LevelPlan cannery() {
    LevelPlan p;
    p.name = "THE CANNERY";
    p.water = 2;
    p.power = Power::Lantern;
    p.music = 3;
    p.ambient = {0.28f, 0.31f, 0.39f, 1};
    p.rain = 0.55f;
    p.wind = 0.3f;
    p.storm = 0.6f;
    p.machines = true;
    p.gutters = true;
    Builder b(p, 180, 22);
    b.fill(0, 20, 0, 5, 'M');
    b.put(2, 5, 'P');
    b.put(4, 5, 'L');
    b.put(7, 5, '*');
    b.put(10, 5, 'T');
    b.put(13, 9, 'p');
    b.put(16, 5, 'v');
    b.row(22, 29, 4, 'h');
    b.put(25, 0, 'e');
    b.vials(22, 29, 6);
    b.fill(30, 52, 0, 5, 'M');
    b.put(34, 5, 'L');
    b.vials(36, 41, 6);
    b.put(40, 5, 'w');
    b.put(44, 5, 'C');
    b.row(47, 52, 6, '_');
    b.fill(52, 70, 0, 9, 'B');
    b.put(55, 9, 'L');
    b.put(60, 12, 'm');
    b.vials(58, 65, 10);
    b.put(64, 9, 'T');
    b.row(71, 80, 8, 'h');
    b.put(75, 13, 'O');
    b.vials(71, 80, 10);
    b.put(76, 0, 'e');
    b.fill(80, 104, 0, 5, 'M');
    b.put(83, 5, 'L');
    b.put(86, 5, 'v');
    b.put(90, 5, 'w');
    b.put(96, 5, 'v');
    b.put(98, 5, 'T');
    b.vials(87, 95, 6);
    b.put(92, 9, 'p');
    b.row(104, 108, 6, '_');
    b.row(108, 112, 8, '_');
    b.row(112, 116, 10, '_');
    b.put(110, 13, 'm');
    b.put(107, 0, 'e');
    b.fill(116, 140, 0, 11, 'B');
    b.put(121, 11, 'L');
    b.put(130, 11, 'w');
    b.vials(124, 129, 12);
    b.put(134, 11, 'T');
    b.row(141, 150, 10, 'h');
    b.put(145, 15, 'O');
    b.vials(141, 150, 12);
    b.fill(150, 180, 0, 5, 'M');
    b.put(153, 5, 'L');
    b.put(156, 5, 'C');
    b.put(160, 5, 'w');
    b.put(165, 9, 'm');
    b.put(166, 5, 'v');
    b.vials(161, 166, 6);
    b.put(172, 5, 'G');
    b.fill(178, 180, 5, 22, 'B');
    return p;
}

LevelPlan cliffs() {
    LevelPlan p;
    p.name = "THE CLIFF STAIR";
    p.water = 2;
    p.power = Power::None;
    p.music = 4;
    p.ambient = {0.37f, 0.42f, 0.54f, 1};
    p.rain = 0.95f;
    p.wind = 0.85f;
    p.storm = 0.85f;
    Builder b(p, 190, 26);
    b.fill(0, 18, 0, 5, 'R');
    b.put(2, 5, 'P');
    b.put(6, 5, 'L');
    b.put(14, 6, 'c');
    b.vials(8, 13, 6);
    b.fill(18, 24, 0, 7, 'R');
    b.fill(24, 30, 0, 9, 'R');
    b.put(26, 9, 'i');
    b.row(30, 44, 8, '=');
    b.put(37, 0, 'e');
    b.put(41, 0, 'e');
    b.vials(32, 42, 10);
    b.fill(44, 60, 0, 10, 'R');
    b.put(47, 10, 'L');
    b.put(54, 11, 'c');
    b.put(50, 10, '0');
    b.put(65, 15, 'O');
    b.arc(61, 69, 11, 3);
    b.put(64, 0, 'e');
    b.fill(70, 88, 0, 10, 'R');
    b.put(73, 10, 'L');
    b.put(80, 10, 'w');
    b.vials(83, 87, 11);
    b.fill(88, 96, 0, 8, 'R');
    b.fill(96, 104, 0, 6, 'R');
    b.put(98, 6, '9');
    b.put(106, 0, 'e');
    b.fill(108, 130, 0, 6, 'R');
    b.put(111, 6, 'L');
    b.put(115, 7, 'c');
    b.put(124, 7, 'c');
    b.vials(117, 123, 7);
    b.fill(130, 134, 0, 8, 'R');
    b.fill(134, 138, 0, 10, 'R');
    b.fill(138, 150, 0, 12, 'R');
    b.put(141, 12, 'L');
    b.put(146, 15, 'm');
    b.put(155, 16, 'O');
    b.arc(151, 159, 13, 2);
    b.put(155, 0, 'e');
    b.fill(160, 190, 0, 12, 'R');
    b.put(163, 12, 'L');
    b.put(170, 12, 'w');
    b.put(176, 15, 'm');
    b.vials(165, 169, 13);
    b.put(184, 12, 'G');
    b.fill(188, 190, 12, 26, 'R');
    return p;
}

LevelPlan lighthouse() {
    LevelPlan p;
    p.name = "THE LIGHTHOUSE";
    p.water = 2;
    p.power = Power::None;
    p.music = 5;
    p.ambient = {0.36f, 0.4f, 0.52f, 1};
    p.rain = 1.0f;
    p.wind = 0.9f;
    p.storm = 1.0f;
    p.boss = true;
    Builder b(p, 46, 24);
    b.fill(0, 44, 0, 5, '#');
    b.fill(0, 1, 5, 24, 'R');
    b.fill(44, 46, 0, 24, 'R');
    b.put(1, 5, 'H');
    b.put(3, 5, 'G');
    b.put(7, 5, 'L');
    b.put(9, 5, 'P');
    b.put(15, 11, 'O');
    b.put(25, 11, 'O');
    b.put(35, 11, 'O');
    b.put(22, 0, 'Z');
    b.put(40, 5, 'i');
    b.put(41, 5, 'i');
    b.put(42, 5, 'd');
    return p;
}

}

int levelCount() { return 5; }

LevelPlan buildLevel(int index) {
    switch (index) {
    case 0: return quay();
    case 1: return rooftops();
    case 2: return cannery();
    case 3: return cliffs();
    default: return lighthouse();
    }
}

}
