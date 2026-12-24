// Before a car is drawn (0x6D0E60) CCarFXRenderer::RemapDirt (0x5D5DB0) puts the texture of its level of dirt, one of 16
// made at the start from "vehiclegrunge256" (0x5D5BC0), on its model's dirt materials (CVehicleModelInfo +0x230). That list
// is empty for every car of gta_sa.exe 1.0 US, so all of them had the whole texture on whatever their level said. Here the
// materials are found as a model gets its clump: its cars' clumps are clones of that one and share them.
#include "entities/car-dirt/CarDirt.h"

#include <cstring>
#include <unordered_map>
#include <vector>

#include "shared/lib/core/Core.h"
#include "shared/lib/memory/Memory.h"

namespace coop::cardirt {

namespace {
using namespace game;

constexpr uintptr_t kDirtTextures = 0xC02BD0;  // CCarFXRenderer::ms_aDirtTextures, 0 clean .. 15

struct Model {
    std::vector<void*> materials;
    int shown = -1;  // the level they have now
};
std::unordered_map<void*, Model> g_models;  // by the model's info; made anew each time the model is loaded

void* __cdecl OnMaterial(void* material, void* data) {
    auto* texture = Field<const char*>(material, 0x00);
    if (texture && !_stricmp(texture + 0x10, "vehiclegrunge256")) ((Model*)data)->materials.push_back(material);  // RwTexture::name
    return material;
}
void* __cdecl OnAtomic(void* atomic, void* data) {
    if (void* geometry = Field<void*>(atomic, 0x18)) Call<0x74C790>(geometry, &OnMaterial, data);  // RpGeometryForAllMaterials
    return atomic;
}

using SetClumpFn = void(__fastcall*)(void*, void*, void*);
SetClumpFn g_origSetClump = nullptr;
void __fastcall HookSetClump(void* modelInfo, void* edx, void* clump) {
    Model m;
    if (clump) Call<0x749B70>(clump, &OnAtomic, &m);  // RpClumpForAllAtomics; before the game takes its extras out of it
    g_models[modelInfo] = std::move(m);
    g_origSetClump(modelInfo, edx, clump);
}

using RemapDirtFn = void(__cdecl*)(void*, uint32_t);
RemapDirtFn g_origRemapDirt = nullptr;
void __cdecl HookRemapDirt(void* modelInfo, uint32_t level) {
    g_origRemapDirt(modelInfo, level);
    auto it = g_models.find(modelInfo);
    if (it == g_models.end() || it->second.shown == (int)level || level > 15) return;
    void* texture = Ref<void*>(kDirtTextures + level * 4);
    if (!texture) return;
    for (void* material : it->second.materials) Call<0x74DBC0>(material, texture);  // RpMaterialSetTexture
    it->second.shown = (int)level;
}

class CarDirt : public Module {
public:
    const char* Name() const override { return "CarDirt"; }
    void OnInstallHooks() override {
        mem::HookFn(0x4C95C0, &HookSetClump, &g_origSetClump, "CVehicleModelInfo::SetClump");
        mem::HookFn(0x5D5DB0, &HookRemapDirt, &g_origRemapDirt, "CCarFXRenderer::RemapDirt");
    }
} g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

bool Shows(CVehicle* v) {
    auto it = v ? g_models.find(ModelInfoOf(v->ModelIndex())) : g_models.end();
    return it != g_models.end() && !it->second.materials.empty();
}

}  // namespace coop::cardirt
