// A renderer whose image is a grey that gets lighter with each sample. It takes one sample in each frame, so that a test
// can count them, instead of using a thread. It ignores the scene, except that another camera starts the image anew.
#pragma warning(push, 0)
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/imaging/hd/aov.h>
#include <pxr/imaging/hd/camera.h>
#include <pxr/imaging/hd/renderBuffer.h>
#include <pxr/imaging/hd/renderDelegate.h>
#include <pxr/imaging/hd/renderIndex.h>
#include <pxr/imaging/hd/renderPass.h>
#include <pxr/imaging/hd/renderPassState.h>
#include <pxr/imaging/hd/rendererPlugin.h>
#include <pxr/imaging/hd/rendererPluginRegistry.h>
#include <pxr/imaging/hd/resourceRegistry.h>
#include <pxr/imaging/hd/tokens.h>
#pragma warning(pop)
#include <algorithm>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE

namespace {

constexpr int enough_samples = 40;

struct Progress {
    int samples = 0;
    bool paused = false, stopped = false;
    GfMatrix4d view{0.}, projection{0.};
    bool done() const { return stopped || samples >= enough_samples; }
};

class Buffer final : public HdRenderBuffer {
public:
    Buffer(const SdfPath& id, const Progress& progress) : HdRenderBuffer(id), progress_(progress) {}
    bool Allocate(const GfVec3i& size, HdFormat format, bool) override {
        size_ = size;
        format_ = format;
        bytes_.assign(std::size_t(size[0]) * size[1] * size[2] * HdDataSizeOfFormat(format), 0);
        return true;
    }
    unsigned int GetWidth() const override { return unsigned(size_[0]); }
    unsigned int GetHeight() const override { return unsigned(size_[1]); }
    unsigned int GetDepth() const override { return unsigned(size_[2]); }
    HdFormat GetFormat() const override { return format_; }
    bool IsMultiSampled() const override { return false; }
    void* Map() override { return bytes_.data(); }
    void Unmap() override {}
    bool IsMapped() const override { return false; }
    void Resolve() override {}
    bool IsConverged() const override { return progress_.done(); }

private:
    void _Deallocate() override { bytes_.clear(); }

    const Progress& progress_;
    GfVec3i size_{0};
    HdFormat format_ = HdFormatInvalid;
    std::vector<unsigned char> bytes_;
};

class Pass final : public HdRenderPass {
public:
    Pass(HdRenderIndex* index, const HdRprimCollection& collection, Progress& progress)
        : HdRenderPass(index, collection), progress_(progress) {}
    bool IsConverged() const override { return progress_.done(); }

private:
    void _Execute(const HdRenderPassStateSharedPtr& state, const TfTokenVector&) override {
        if (state->GetWorldToViewMatrix() != progress_.view || state->GetProjectionMatrix() != progress_.projection) {
            progress_.view = state->GetWorldToViewMatrix();
            progress_.projection = state->GetProjectionMatrix();
            progress_.samples = 0;
            progress_.stopped = false;
        }
        if (!progress_.paused && !progress_.done()) ++progress_.samples;
        const auto grey = float(progress_.samples) / enough_samples;
        for (const auto& binding : state->GetAovBindings()) {
            auto* buffer = binding.renderBuffer;
            if (!buffer || binding.aovName != HdAovTokens->color) continue;
            auto* pixels = static_cast<GfVec4f*>(buffer->Map());
            std::fill_n(pixels, std::size_t(buffer->GetWidth()) * buffer->GetHeight(), GfVec4f(grey, grey, grey, 1));
            buffer->Unmap();
        }
    }

    Progress& progress_;
};

class Delegate final : public HdRenderDelegate {
public:
    Delegate() { _PopulateDefaultSettings(GetRenderSettingDescriptors()); }

    const TfTokenVector& GetSupportedRprimTypes() const override { return none_; }
    const TfTokenVector& GetSupportedSprimTypes() const override { return cameras_; }
    const TfTokenVector& GetSupportedBprimTypes() const override { return buffers_; }
    HdResourceRegistrySharedPtr GetResourceRegistry() const override { return registry_; }
    HdRenderPassSharedPtr CreateRenderPass(HdRenderIndex* index, const HdRprimCollection& collection) override {
        return std::make_shared<Pass>(index, collection, progress_);
    }
    HdInstancer* CreateInstancer(HdSceneDelegate*, const SdfPath&) override { return nullptr; }
    void DestroyInstancer(HdInstancer*) override {}
    HdRprim* CreateRprim(const TfToken&, const SdfPath&) override { return nullptr; }
    void DestroyRprim(HdRprim*) override {}
    HdSprim* CreateSprim(const TfToken&, const SdfPath& id) override { return new HdCamera(id); }
    HdSprim* CreateFallbackSprim(const TfToken&) override { return new HdCamera(SdfPath()); }
    void DestroySprim(HdSprim* prim) override { delete prim; }
    HdBprim* CreateBprim(const TfToken&, const SdfPath& id) override { return new Buffer(id, progress_); }
    HdBprim* CreateFallbackBprim(const TfToken&) override { return new Buffer(SdfPath(), progress_); }
    void DestroyBprim(HdBprim* prim) override { delete prim; }
    void CommitResources(HdChangeTracker*) override {}

    HdAovDescriptor GetDefaultAovDescriptor(const TfToken& name) const override {
        if (name == HdAovTokens->color) return {HdFormatFloat32Vec4, false, VtValue(GfVec4f(0))};
        return {};
    }
    // One of each type that OpenUSD lists, and of the one without a sign.
    HdRenderSettingDescriptorList GetRenderSettingDescriptors() const override {
        return {{"Flag", TfToken("test:flag"), VtValue(false)},
                {"Whole number", TfToken("test:whole"), VtValue(-3)},
                {"Whole number from zero", TfToken("test:unsigned"), VtValue(5u)},
                {"Real number", TfToken("test:real"), VtValue(0.1f)},
                {"Text", TfToken("test:text"), VtValue(std::string("some text"))}};
    }
    VtDictionary GetRenderStats() const override {
        return {{HdPerfTokens->numCompletedSamples.GetString(), VtValue(progress_.samples)}};
    }

    bool IsPauseSupported() const override { return true; }
    bool Pause() override { return progress_.paused = true; }
    bool Resume() override {
        progress_.paused = false;
        return true;
    }
    bool IsStopSupported() const override { return true; }
    bool Stop(bool) override { return progress_.stopped = true; }
    bool Restart() override {
        progress_.stopped = false;
        progress_.samples = 0;
        return true;
    }

private:
    Progress progress_;
    const TfTokenVector none_, cameras_{HdPrimTypeTokens->camera}, buffers_{HdPrimTypeTokens->renderBuffer};
    HdResourceRegistrySharedPtr registry_ = std::make_shared<HdResourceRegistry>();
};

} // namespace

class KumiTestRendererPlugin final : public HdRendererPlugin {
public:
    HdRenderDelegate* CreateRenderDelegate() override { return new Delegate; }
    void DeleteRenderDelegate(HdRenderDelegate* delegate) override { delete delegate; }
    bool IsSupported(const HdRendererCreateArgsSchema&, std::string*) const override { return true; }
};

// One that OpenUSD finds but that does not work here.
class KumiUnsupportedRendererPlugin final : public HdRendererPlugin {
public:
    HdRenderDelegate* CreateRenderDelegate() override { return nullptr; }
    void DeleteRenderDelegate(HdRenderDelegate*) override {}
    bool IsSupported(const HdRendererCreateArgsSchema&, std::string* reason) const override {
        if (reason) *reason = "It is there to be refused";
        return false;
    }
};

TF_REGISTRY_FUNCTION(TfType) {
    HdRendererPluginRegistry::Define<KumiTestRendererPlugin>();
    HdRendererPluginRegistry::Define<KumiUnsupportedRendererPlugin>();
}

PXR_NAMESPACE_CLOSE_SCOPE
