//
//  CustomSeatPass.hpp
//  SeatCanvas
//
//  Created by king on 2026/1/9.
//

#ifndef CustomSeatPass_hpp
#define CustomSeatPass_hpp

#include "core/renderer/BaseMapZoneVertex.hpp"
#include "core/renderer/SeatInstanceData.hpp"
#include "core/renderer/pass/CustomRenderPass.hpp"
#include "core/renderer/pass/Uniform.hpp"

#include <array>
#include <tgfx/core/Matrix.h>

namespace kk::renderer {
class UniformData;
class CustomSeatPass : public CustomRenderPass {
  public:
    CustomSeatPass();
    virtual ~CustomSeatPass();

    void updateUVOffset(const std::vector<float> &uvOffset);
    void updateSeats(std::vector<SeatInstanceData> &&seats);

    void clearSeats();

    bool hasData() const;
    void setAtlasTexture(std::shared_ptr<tgfx::Texture> texture);
    void setSeatSize(float seatSize);

    virtual bool onDraw(tgfx::CommandEncoder *encoder, const SeatCanvasCoreRendererState *state) override;
    virtual std::shared_ptr<tgfx::Image> outputImage() override;

  protected:
    virtual void onResetGPUResources() override;
    virtual std::string onBuildVertexShader() const override;

    virtual std::string onBuildFragmentShader() const override;
    virtual std::vector<tgfx::VertexBufferLayout> vertexBufferLayouts() const override;
    virtual std::vector<tgfx::BindingEntry> uniformBlocks() const override;
    std::vector<tgfx::BindingEntry> textureSamplers() const override;

    bool updateMVPMatrix(const SeatCanvasCoreRendererState *state);

    bool prepareRenderTexture(tgfx::GPU *gpu, int width, int height);
    bool preparePipeline(tgfx::GPU *gpu);
    bool prepareSampler(tgfx::GPU *gpu);
    bool prepareBuffer(tgfx::GPU *gpu);
    bool prepareBaseQuadBuffer(tgfx::GPU *gpu);
    bool updateInstanceBuffer(tgfx::GPU *gpu);
    bool updateUBOBuffer();

  private:
    static constexpr size_t MAX_UV_RECT_COUNT = 100;

    struct {
        bool avaiable : 1;
        bool dirtyInstanceBuffer : 1;
    } bitFields = {};

    std::array<float, MAX_UV_RECT_COUNT * 4> uvRects = {};
    std::vector<SeatInstanceData> seats = {};
    tgfx::Matrix mvpMatrix = {tgfx::Matrix::I()};
    float seatSize = {36.0f};

    std::unique_ptr<UniformData> uniformData = {nullptr};
    std::shared_ptr<tgfx::GPUBuffer> baseQuadVBO = {nullptr};
    std::shared_ptr<tgfx::GPUBuffer> instanceBuffer = {nullptr};
    std::shared_ptr<tgfx::GPUBuffer> uboBuffer = {nullptr};
    std::shared_ptr<tgfx::RenderPipeline> pipeline = {nullptr};
    std::shared_ptr<tgfx::Image> textureImage = {nullptr};
    std::shared_ptr<tgfx::Texture> renderTexture = {nullptr};
    std::shared_ptr<tgfx::Texture> atlasTexture = {nullptr};
    std::shared_ptr<tgfx::Sampler> sampler = {nullptr};

    tgfx::Attribute position;
    tgfx::Attribute textureCoord;
    tgfx::Attribute positionOffset;
    tgfx::Attribute rotation;
    tgfx::Attribute textureCoordIndex;

    Uniform mvpUniform;
    Uniform textureCoordRectsUniform;
    Uniform seatHalfSizeUniform;
};
};  // namespace kk::renderer

#endif /* CustomSeatPass_hpp */
