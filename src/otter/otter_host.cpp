// otter_host.cpp - see otter_host.h.
#include "otter_host.h"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

// the OtterUI headers (third_party/otterui/inc)
#include "Interfaces/IRenderer.h"
#include "Interfaces/ISoundSystem.h"
#include "Otter.h"
#include "Scene.h"
#include "System.h"
#include "View.h"
#include "Control.h"
#include "Label.h"
#include "Sprite.h"
// animation tables are not in the public API: the data header (third_party/otterui/src, a private include dir of this target)
#include "Data/OtterData.h"
#include "Memory/Memory.h"

namespace zengine {

namespace {

// SDL's software renderer rasterises triangles in 24.8 fixed point with 32-bit cross products: a triangle wider than ~180 px overflows and comes out
// empty (a full-screen sprite is two 1280 x 720 triangles).  The GPU back-ends have no such limit.  On the software renderer every triangle is cut
// into quarters (midpoints, attributes interpolated) until it is small.
constexpr float kSoftMaxExtent = 120.0f;

SDL_Vertex mixVertex(const SDL_Vertex& a, const SDL_Vertex& b) {
    SDL_Vertex m;
    m.position.x = (a.position.x + b.position.x) * 0.5f;
    m.position.y = (a.position.y + b.position.y) * 0.5f;
    m.tex_coord.x = (a.tex_coord.x + b.tex_coord.x) * 0.5f;
    m.tex_coord.y = (a.tex_coord.y + b.tex_coord.y) * 0.5f;
    m.color.r = static_cast<Uint8>((a.color.r + b.color.r + 1) / 2);
    m.color.g = static_cast<Uint8>((a.color.g + b.color.g + 1) / 2);
    m.color.b = static_cast<Uint8>((a.color.b + b.color.b + 1) / 2);
    m.color.a = static_cast<Uint8>((a.color.a + b.color.a + 1) / 2);
    return m;
}

void splitTriangle(const SDL_Vertex& a, const SDL_Vertex& b, const SDL_Vertex& c, std::vector<SDL_Vertex>& out, int depth) {
    const float minX = std::min({a.position.x, b.position.x, c.position.x}), maxX = std::max({a.position.x, b.position.x, c.position.x});
    const float minY = std::min({a.position.y, b.position.y, c.position.y}), maxY = std::max({a.position.y, b.position.y, c.position.y});
    if (depth >= 7 || (maxX - minX <= kSoftMaxExtent && maxY - minY <= kSoftMaxExtent)) {
        out.push_back(a);
        out.push_back(b);
        out.push_back(c);
        return;
    }
    const SDL_Vertex ab = mixVertex(a, b), bc = mixVertex(b, c), ca = mixVertex(c, a);
    splitTriangle(a, ab, ca, out, depth + 1);
    splitTriangle(ab, b, bc, out, depth + 1);
    splitTriangle(ca, bc, c, out, depth + 1);
    splitTriangle(ab, bc, ca, out, depth + 1);
}

// IRenderer on SDL_RenderGeometry.  The runtime hands over one vertex buffer per frame (OnCommitVertexBuffer) and then batches that index into it.
class SdlRenderer final : public Otter::IRenderer {
public:
    SDL_Renderer* sdl = nullptr;
    OtterHost::TextureLoader loader;
    float ox = 0, oy = 0, scale = 1;
    int batches = 0;
    bool trace = std::getenv("ZDROID_OTTER_TRACE") != nullptr;
    bool soft = false;   // SDL's software renderer: big triangles are cut up (see splitTriangle)

    void OnLoadTexture(sint32 id, const char* path) override {
        if (!loader || !path) return;
        SDL_Texture* t = loader(path);
        if (trace) std::printf("[otter] load tex %d '%s' -> %s\n", static_cast<int>(id), path, t ? "ok" : "NOT FOUND");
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
            if (it == tex_.end() || !it->second) {   // the texture is not on disk: draw nothing rather than a white box
                if (trace) std::printf("[otter] batch tex %d SKIPPED: its texture is not loaded (verts %d)\n", static_cast<int>(b.mTextureID), b.mVertexCount);
                return;
            }
            t = it->second;
            // the owner's cache shares these textures with other drawers (GameUi sets colour / alpha / additive modes on them): the vertices carry
            // every modulation here, so start from neutral
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_SetTextureColorMod(t, 255, 255, 255);
            SDL_SetTextureAlphaMod(t, 255);
        } else {
            // untextured geometry (fades, plates) uses the renderer's own blend mode, which is "none" by default: without this a quad whose
            // alpha is 0 comes out as an opaque black rectangle
            SDL_SetRenderDrawBlendMode(sdl, SDL_BLENDMODE_BLEND);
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
        if (trace) {   // ZDROID_OTTER_TRACE=1: one line per batch (texture, vertex box, first colour, texture-coordinate box)
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
            for (const SDL_Vertex& o : verts_) {
                x0 = std::min(x0, o.position.x); y0 = std::min(y0, o.position.y); x1 = std::max(x1, o.position.x); y1 = std::max(y1, o.position.y);
                u0 = std::min(u0, o.tex_coord.x); v0 = std::min(v0, o.tex_coord.y); u1 = std::max(u1, o.tex_coord.x); v1 = std::max(v1, o.tex_coord.y);
            }
            std::printf("[otter] batch tex %d prim %d verts %d  box (%.1f,%.1f)-(%.1f,%.1f)  rgba %02x%02x%02x%02x  uv (%.3f,%.3f)-(%.3f,%.3f)\n",
                        static_cast<int>(b.mTextureID), static_cast<int>(b.mPrimitiveType), b.mVertexCount, static_cast<double>(x0), static_cast<double>(y0),
                        static_cast<double>(x1), static_cast<double>(y1), verts_[0].color.r, verts_[0].color.g, verts_[0].color.b, verts_[0].color.a,
                        static_cast<double>(u0), static_cast<double>(v0), static_cast<double>(u1), static_cast<double>(v1));
        }
        if (trace && b.mVertexCount <= 12)
            for (const SDL_Vertex& o : verts_)
                std::printf("[otter]    v (%.1f,%.1f) uv (%.3f,%.3f) rgba %02x%02x%02x%02x\n", static_cast<double>(o.position.x), static_cast<double>(o.position.y),
                            static_cast<double>(o.tex_coord.x), static_cast<double>(o.tex_coord.y), o.color.r, o.color.g, o.color.b, o.color.a);
        if (soft) {   // flatten to a triangle list, cut the big triangles, one call
            const int n = b.mVertexCount;
            soft_.clear();
            if (b.mPrimitiveType == Otter::kPrim_TriangleList) {
                for (int i = 0; i + 2 < n; i += 3) splitTriangle(verts_[static_cast<size_t>(i)], verts_[static_cast<size_t>(i + 1)], verts_[static_cast<size_t>(i + 2)], soft_, 0);
            } else if (b.mPrimitiveType == Otter::kPrim_TriangleStrip) {
                for (int i = 0; i + 2 < n; ++i) {   // (the winding flips every other triangle; SDL does not cull, so it does not matter)
                    splitTriangle(verts_[static_cast<size_t>(i)], verts_[static_cast<size_t>(i + 1)], verts_[static_cast<size_t>(i + 2)], soft_, 0);
                }
            } else {
                for (int i = 1; i + 1 < n; ++i) splitTriangle(verts_[0], verts_[static_cast<size_t>(i)], verts_[static_cast<size_t>(i + 1)], soft_, 0);
            }
            if (!soft_.empty()) SDL_RenderGeometry(sdl, t, soft_.data(), static_cast<int>(soft_.size()), nullptr, 0);
            return;
        }
        if (b.mPrimitiveType == Otter::kPrim_TriangleList) {
            const int rc = SDL_RenderGeometry(sdl, t, verts_.data(), b.mVertexCount, nullptr, 0);
            if (rc != 0 && trace) std::printf("[otter] SDL_RenderGeometry failed: %s\n", SDL_GetError());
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
    std::vector<SDL_Vertex> verts_, soft_;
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
    SDL_RendererInfo info{};
    p_->renderer.soft = renderer && SDL_GetRendererInfo(renderer, &info) == 0 && info.name && std::strcmp(info.name, "software") == 0;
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
    SDL_BlendMode prev = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(p_->renderer.sdl, &prev);
    p_->system->Draw();
    SDL_SetRenderDrawBlendMode(p_->renderer.sdl, prev);
    p_->lastBatches = p_->renderer.batches;
}

namespace {
Otter::Control* ctl(OtterHost::Ctl c) { return static_cast<Otter::Control*>(c.p); }
OtterHost::Ctl wrap(Otter::Control* c) { OtterHost::Ctl h; h.p = c; return h; }
uint32 fourcc(Otter::Control* c) {
    const Otter::ControlData* d = c ? c->GetData() : nullptr;
    return d ? d->mFourCC : 0;
}
// depth first like the runtime's own GetControl(name), but without matching the control we start from when `skipSelf`
Otter::Control* findBelow(Otter::Control* root, const char* name, bool skipSelf) {
    if (!root || !name) return nullptr;
    if (!skipSelf && std::strcmp(root->GetName(), name) == 0) return root;
    const uint32 n = root->GetNumControls();
    for (uint32 i = 0; i < n; ++i)
        if (Otter::Control* hit = findBelow(root->GetControlAtIndex(i), name, false)) return hit;
    return nullptr;
}
}  // namespace

OtterHost::Ctl OtterHost::find(const std::string& view, const std::string& name) const {
    return wrap(findBelow(p_->view(view), name.c_str(), true));
}

OtterHost::Ctl OtterHost::find(Ctl under, const std::string& name) const { return wrap(findBelow(ctl(under), name.c_str(), false)); }

namespace {
// Sprite::Clone() copies the data but assigns the texture before the copy has a parent, i.e. before it has a scene, so the copy comes out with
// no texture (SetTexture(id) needs GetScene()) and draws nothing.  Once it is in the tree the texture of its data can be assigned for real.
void restoreTextures(Otter::Control* c) {
    if (!c) return;
    if (fourcc(c) == FOURCC_GSPR) {
        Otter::Sprite* sp = static_cast<Otter::Sprite*>(c);
        const sint32 want = static_cast<const Otter::SpriteData*>(sp->GetData())->mTextureID;
        if (want != -1 && sp->GetTexture() != static_cast<uint32>(want)) sp->SetTexture(static_cast<uint32>(want));
    }
    const uint32 n = c->GetNumControls();
    for (uint32 i = 0; i < n; ++i) restoreTextures(c->GetControlAtIndex(i));
}
}  // namespace

OtterHost::Ctl OtterHost::cloneControl(Ctl src) {
    Otter::Control* c = ctl(src);
    // Sprite/Label/Group::Clone() each add the copy to the original's parent; the base Control::Clone does not exist for other kinds
    const uint32 cc = fourcc(c);
    if (!c || !c->GetParentControl() || (cc != FOURCC_GGRP && cc != FOURCC_GSPR && cc != FOURCC_GLBL)) return Ctl{};
    Otter::Control* copy = c->Clone();
    restoreTextures(copy);
    return wrap(copy);
}

bool OtterHost::moveInto(Ctl child, Ctl newParent) {
    Otter::Control *c = ctl(child), *np = ctl(newParent);
    return c && np && c != np && np->AddControl(c) == Otter::kResult_OK;   // AddControl detaches from the old parent itself
}

void OtterHost::removeControl(Ctl c) {
    Otter::Control* x = ctl(c);
    if (!x) return;
    if (Otter::Control* par = x->GetParentControl()) par->RemoveControl(x);
    OTTER_DELETE(x);
}

bool OtterHost::setEnabled(Ctl c, bool on) {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    x->Enable(on);
    return true;
}

bool OtterHost::isEnabled(Ctl c) const {
    Otter::Control* x = ctl(c);
    return x && x->IsEnabled();
}

bool OtterHost::setPosition(Ctl c, float px, float py) {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    x->SetPosition(VectorMath::Vector2(px, py));
    return true;
}

bool OtterHost::setTopLeft(Ctl c, float px, float py) {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    const VectorMath::Vector2& center = x->GetCenter();
    x->SetPosition(VectorMath::Vector2(px + center.x, py + center.y));
    return true;
}

int OtterHost::childCount(Ctl c) const {
    Otter::Control* x = ctl(c);
    return x ? static_cast<int>(x->GetNumControls()) : 0;
}

OtterHost::Ctl OtterHost::childAt(Ctl c, int index) const {
    Otter::Control* x = ctl(c);
    return (x && index >= 0 && index < static_cast<int>(x->GetNumControls())) ? wrap(x->GetControlAtIndex(static_cast<uint32>(index))) : Ctl{};
}

bool OtterHost::position(Ctl c, float& px, float& py) const {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    const VectorMath::Vector2& v = x->GetPosition();
    px = v.x;
    py = v.y;
    return true;
}

bool OtterHost::size(Ctl c, float& w, float& h) const {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    const VectorMath::Vector2& v = x->GetSize();
    w = v.x;
    h = v.y;
    return true;
}

bool OtterHost::absolutePosition(Ctl c, float& px, float& py) const {
    Otter::Control* x = ctl(c);
    if (!x) return false;
    // position - pivot at every level (what the draw does), so the answer is where the control's top-left corner really lands
    const VectorMath::Vector4 v = x->GetFullTransform() * VectorMath::Vector4(0.0f, 0.0f, 0.0f, 1.0f);
    px = v.x;
    py = v.y;
    return true;
}

bool OtterHost::isLabel(Ctl c) const { return fourcc(ctl(c)) == FOURCC_GLBL; }
bool OtterHost::isSprite(Ctl c) const { return fourcc(ctl(c)) == FOURCC_GSPR; }

bool OtterHost::setText(Ctl label, const std::string& utf8) {
    if (!isLabel(label)) return false;
    return static_cast<Otter::Label*>(ctl(label))->SetText(utf8.c_str()) == Otter::kResult_OK;
}

bool OtterHost::setLabelColor(Ctl label, uint32_t argb) {
    if (!isLabel(label)) return false;
    return static_cast<Otter::Label*>(ctl(label))->SetColor(argb) == Otter::kResult_OK;
}

bool OtterHost::setSpriteColor(Ctl sprite, uint32_t argb) {
    if (!isSprite(sprite)) return false;
    static_cast<Otter::Sprite*>(ctl(sprite))->SetColor(argb);
    return true;
}

std::vector<OtterHost::Cue> OtterHost::takeCues() {
    std::vector<Cue> out;
    out.swap(p_->sound.cues);
    return out;
}

int OtterHost::lastBatchCount() const { return p_->lastBatches; }
const std::string& OtterHost::error() const { return p_->error; }

}  // namespace zengine
