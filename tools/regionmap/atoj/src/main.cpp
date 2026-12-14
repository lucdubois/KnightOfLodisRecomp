// main.cpp: the Japanese ROM (ATOJ) on the plain gbarecomp runtime, none of
// Knight of Lodis Recomp's own code. An experiment: does the game.toml that
// regionmap translated from the USA one recompile into a game that runs?

#include "runtime.h"

int main(int argc, char** argv) {
    gbarecomp::RunOptions opts;
    opts.builtin_game_name = "Tactics Ogre Gaiden: The Knight of Lodis (Japan)";
    opts.builtin_rom_sha1 = "ec257d645c601e439f1ab34d9b598c0443aec3da";
    opts.show_fps_by_default = true;
    return gbarecomp::run_game(argc, argv, opts);
}
