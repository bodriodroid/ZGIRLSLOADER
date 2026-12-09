// otter_host.cpp - see otter_host.h.
#include "otter_host.h"

#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>

// the OtterUI headers (third_party/otterui/inc)
#include "Interfaces/IRenderer.h"
#include "Interfaces/ISoundSystem.h"
#include "Otter.h"
#include "Scene.h"
#include "System.h"
#include "View.h"
// animation tables are not in the public API: the data header (third_party/otterui/src, a private include dir of this target)
#include "Data/OtterData.h"

namespace zengine {

namespace {

// IRenderer on SDL_RenderGeometry.  The runtime hands over one vertex buffer per frame (OnCommitVertexBuffer) and then batches that index into it.
class SdlRenderer final : public Otter::IRenderer {
public:
    SDL_Renderer* sdl = nullptr;
    OtterHost::TextureLoader loader;
    float ox = 0, oy = 0, scale = 1;
    int batches = 0;

    void OnLoadTexture(sint32 id, const char* path) override {
        if (!loader || !path) return;
        SDL_Texture* t = loader(path);
        if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        tex_[id] = t;
    }
    void OnUnloadTexture(sint32 id) override { tex_.erase(id); }   // the owner's cache keeps the texture
    void OnDrawBegin() override { batches = 0; }
    void OnCommitVertexBuffer(const Otter::GUIVertex* v, uint32 n) override { vb_.assign(v, v + n); }

    void OnDrawBatch(const Otter::DrawBatch& b) override {
        if (!sdl || b.mVertexCount < 3 || b.mVertexStartIndex < 0) return;
        if (static_cast<size_t>(b.mVertexStartIndex) + static_cast<size_t>(b.mVertexCount) > vb_.size()) return;
        SDL_Texture* t = nullptr;
        if (b.mTextureID != -1) {
            auto it = tex_.find(b.mTextureID);
            if (it == tex_.end() || !it->second) return;   // the texture is not on disk: draw nothing rather than a white box
            t = it->second;
        }
        verts_.resize(static_cast<size_t>(b.mVertexCount));
        for (int i = 0; i < b.mVertexCount; ++i) {
            const Otter::GUIVertex& g = vb_[static_cast<size_t>(b.mVertexStartIndex + i)];
            SDL_Vertex& o = verts_[static_cast<size_t>(i)];
            o.position.x = ox + g.mPosition.x * scale;
            o.position.y = oy + g.mPosition.y * scale;
            o.tex_coord.x = g.mTexCoord.x;
            o.tex_coord.y = g.mTexCoord.y;
            // GUIVertex colours are 0xAARRGGBB
            o.color.a = static_cast<Uint8>(g.mColor >> 24);
            o.color.r = static_cast<Uint8>(g.mColor >> 16);
            o.color.g = static_cast<Uint8>(g.mColor >> 8);
            o.color.b = static_cast<Uint8>(g.mColor);
        }
        ++batches;
        if (b.mPrimitiveType == Otter::kPrim_TriangleList) {
            SDL_RenderGeometry(sdl, t, verts_.data(), b.mVertexCount, nullptr, 0);
            return;
        }
        idx_.clear();
        const int n = b.mVertexCount;
        if (b.mPrimitiveType == Otter::kPrim_TriangleStrip) {
            for (int i = 0; i + 2 < n; ++i) {
                idx_.push_back(i);
                idx_.push_back(i + 1);
                idx_.push_back(i + 2);
            }
        } else {   // fan
            for (int i = 1; i + 1 < n; ++i) {
                idx_.push_back(0);
                idx_.push_back(i);
                idx_.push_back(i + 1);
            }
        }
        SDL_RenderGeometry(sdl, t, verts_.data(), n, idx_.data(), static_cast<int>(idx_.size()));
    }

private:
    std::unordered_map<sint32, SDL_Texture*> tex_;
    std::vector<Otter::GUIVertex> vb_;
    std::vector<SDL_Vertex> verts_;
    std::vector<int> idx_;
};

class CueSound final : public Otter::ISoundSystem {
public:
    std::vector<OtterHost::Cue> cues;
    void OnLoadSound(uint32 id, const char* path) override { names_[id] = path ? path : ""; }
    void OnUnloadSound(uint32 id) override { names_.erase(id); }
    void OnPlaySound(uint32 id, float volume) override {
        auto it = names_.find(id);
        if (it == names_.end()) return;
        cues.push_back(OtterHost::Cue{it->second, std::max(0.0f, volume) / 100.0f});
    }

private:
    std::unordered_map<uint32, std::string> names_;
};

}  // namespace

struct OtterHost::Impl {
    SdlRenderer renderer;
    CueSound sound;
    std::unique_ptr<Otter::System> system;
    Otter::Scene* scene = nullptr;
    std::string error;
    int lastBatches = 0;

    Otter::View* view(const std::string& name) const { return scene ? scene->GetView(name.c_str()) : nullptr; }
};

OtterHost::OtterHost() : p_(new Impl) {}

OtterHost::~OtterHost() {
    if (p_ && p_->system) p_->system->UnloadAllScenes();
}

bool OtterHost::init(SDL_Renderer* renderer, TextureLoader loader, int canvasW, int canvasH) {
    p_->renderer.sdl = renderer;
    p_->renderer.loader = std::move(loader);
    // System(0): no private arena, the runtime's allocations go to malloc (the arena would reserve tens of MB up front)
    p_->system.reset(new Otter::System(0));
    p_->system->SetRenderer(&p_->renderer);
    p_->system->SetSoundSystem(&p_->sound);
    p_->system->EnablePreTransformVerts(true);
    p_->system->SetResolution(static_cast<uint32>(canvasW), static_cast<uint32>(canvasH));
    return renderer != nullptr;
}

bool OtterHost::loadScene(const std::vector<uint8_t>& gbs) {
    p_->error.clear();
    if (!p_->system) {
        p_->error = "not initialised";
        return false;
    }
    unloadScene();
    Otter::Scene* sc = nullptr;
    const Otter::Result r = p_->system->LoadScene(gbs.data(), static_cast<uint32>(gbs.size()), true, &sc);
    if (r != Otter::kResult_OK || !sc) {
        p_->error = "OtterUI refused the scene (result " + std::to_string(static_cast<int>(r)) + ")";
        return false;
    }
    p_->scene = sc;
    return true;
}

void OtterHost::unloadScene() {
    if (p_->system) p_->system->UnloadAllScenes();
    p_->scene = nullptr;
    p_->sound.cues.clear();
}

bool OtterHost::hasScene() const { return p_->scene != nullptr; }

std::vector<std::string> OtterHost::viewNames() const {
    std::vector<std::string> out;
    if (!p_->scene) return out;
    const uint32 n = p_->scene->GetNumViews();
    for (uint32 i = 0; i < n; ++i)
        if (Otter::View* v = p_->scene->GetView(i)) out.push_back(v->GetName() ? v->GetName() : "");
    return out;
}

bool OtterHost::hasView(const std::string& view) const { return p_->view(view) != nullptr; }

bool OtterHost::activateView(const std::string& view) {
    return p_->scene && p_->view(view) && p_->scene->ActivateView(view.c_str()) == Otter::kResult_OK;
}

bool OtterHost::deactivateView(const std::string& view) {
    return p_->scene && p_->view(view) && p_->scene->DeactivateView(view.c_str()) == Otter::kResult_OK;
}

void OtterHost::deactivateAll() {
    if (!p_->scene) return;
    const uint32 n = p_->scene->GetNumViews();
    for (uint32 i = 0; i < n; ++i) p_->scene->DeactivateView(i);
}

std::vector<std::string> OtterHost::animationNames(const std::string& view) const {
    std::vector<std::string> out;
    Otter::View* v = p_->view(view);
    if (!v) return out;
    // the public API plays animations by name or index but does not list them: the names come from the view's data
    const Otter::ViewData* vd = static_cast<const Otter::ViewData*>(v->GetData());
    const Otter::AnimationListData* list = vd ? vd->GetAnimationListData() : nullptr;
    if (!list) return out;
    for (uint32 i = 0; i < list->mNumAnimations; ++i) {
        const Otter::AnimationData* a = list->GetAnimation(i);
        if (a) out.push_back(reinterpret_cast<const char*>(a->mName));
    }
    return out;
}

bool OtterHost::playAnimation(const std::string& view, const std::string& anim) {
    Otter::View* v = p_->view(view);
    return v && v->PlayAnimation(anim.c_str()) != 0;
}

int OtterHost::animationLength(const std::string& view, const std::string& anim) const {
    Otter::View* v = p_->view(view);
    return v ? static_cast<int>(v->GetAnimationLength(anim.c_str())) : 0;
}

void OtterHost::update(float frames) {
    if (p_->system && frames > 0) p_->system->Update(frames);
}

void OtterHost::draw(float originX, float originY, float scale) {
    if (!p_->system || !p_->scene) return;
    p_->renderer.ox = originX;
    p_->renderer.oy = originY;
    p_->renderer.scale = scale;
    p_->system->Draw();
    p_->lastBatches = p_->renderer.batches;
}

std::vector<OtterHost::Cue> OtterHost::takeCues() {
    std::vector<Cue> out;
    out.swap(p_->sound.cues);
    return out;
}

int OtterHost::lastBatchCount() const { return p_->lastBatches; }
const std::string& OtterHost::error() const { return p_->error; }

}  // namespace zengine
