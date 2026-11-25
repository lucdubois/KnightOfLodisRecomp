// main.cpp: the USA ROM (ATOE) on the plain gbarecomp runtime, none of Knight
// of Lodis Recomp's own code: the partner of ../atoj for side-by-side runs.
// It compiles KnightOfLodisRecomp/generated as it is (its hooks stay
// unregistered, so the game runs stock).

#include "runtime.h"

int main(int argc, char** argv) {
    gbarecomp::RunOptions opts;
    opts.builtin_game_name = "Tactics Ogre: The Knight of Lodis";
    opts.builtin_rom_sha1 = "85a46320a31f16f5c6dda27fc094edd078dbe43d";
    opts.show_fps_by_default = true;
    return gbarecomp::run_game(argc, argv, opts);
}
