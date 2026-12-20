#pragma once
// The ambient life's own files (coop\assets\living\): the props' models and textures and the IFP
// of their walks (Busy Pedestrians), the urban fauna's models and textures (Rats at the trash can, Birds). Nothing goes
// into gta3.img or the model tables: each is a clump of our own read from memory as OwnSkins reads a skin (its textures
// read into a CTxdStore slot made current, the slot emptied after, the textures held by the clump's materials), drawn
// on a person's bone (PedAmbientBehavior) or on its own (Fauna), never an object of the world. The IFP is block LIVING
// at the end of the animation table (anim::LoadTailBlock).
#include <cstddef>
#include <cstdint>

#include "shared/game/Game.h"

namespace coop::living {

enum Prop : uint8_t { BRIEFCASE, HANDBAG, SHOPPING, NEWSPAPER, COFFEE, CUP, BOTTLE, CIGARETTE, UMBRELLA, TOOLBOX, PROP_KINDS };
// The urban fauna's frames (Rats at the trash can, Birds: ArtemQa146): no IFP, each pose its own model, swapped as the
// original's scripts swap them. A rat walks with two; a bird pecks with three (SIT) and beats its wings with three (FLY).
enum Critter : uint8_t { RAT_1, RAT_2, BIRD_SIT_1, BIRD_SIT_2, BIRD_SIT_3, BIRD_FLY_1, BIRD_FLY_2, BIRD_FLY_3, CRITTER_KINDS };

constexpr const char* kAnimBlock = "LIVING";  // WalkSmoke, Walk2, RainRight

// Reads what is not read yet, once per game run (a file that failed is not tried again). Call in a frame of the game,
// out of a cutscene. False: no prop could be read (the folder is missing).
bool LoadAssets();
// The game closes (RenderWare still up): the clumps destroyed, their textures with them
void FreeAssets();
bool AnimsReady();  // block LIVING is in memory
// One of the models of that kind (seed picks among them), null when none was read
void* PropClump(Prop kind, uint32_t seed);
void* CritterClump(Critter frame);  // null when it was not read
// Draws a clump at the matrix (world space, may be scaled), in the lighting set for the entity being drawn
void DrawClump(void* clump, const game::CMatrix& m);

struct AssetStats {
    int models = 0, critters = 0, txds = 0;
    size_t bytes = 0;  // read from disc
};
AssetStats Stats();

}  // namespace coop::living
