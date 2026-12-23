#include "../check.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

using numen::testing::check;

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: numen_asset_budget_tests <examples folder>\n");
        return 2;
    }
    const std::filesystem::path examples = argv[1];
    check(std::filesystem::is_directory(examples), "the examples folder exists");
    std::uintmax_t total = 0;
    int files = 0;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(examples)) {
        if (!entry.is_regular_file()) continue;
        bool inAssets = false;
        for (const auto &part : std::filesystem::relative(entry.path(), examples).parent_path())
            if (part == "assets") inAssets = true;
        if (!inAssets || entry.path().filename() == ".DS_Store") continue;
        total += entry.file_size();
        ++files;
    }
    std::printf("example assets: %d files, %ju bytes\n", files, total);
    check(total < 8000000, "all example assets together stay under 8 MB, so every detail is computed rather than stored");
    return numen::testing::finish("asset budget");
}
