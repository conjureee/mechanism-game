// Miniatury poziomów rysowane do tekstur.

#include "render/Thumbnails.h"

#include <algorithm>

#include "render/GlLoader.h"
#include "render/SceneRenderer.h"

namespace render {

namespace {

constexpr Color kThumbBackground{30, 34, 40};

}  // namespace

unsigned LevelThumbnails::texture(const std::string& id, const game::Level& level, Renderer2D& r, int width,
                                  int height, const game::Solution* solution) {
  if (const auto it = textures_.find(id); it != textures_.end()) return it->second;

  GLint previousViewport[4];
  glGetIntegerv(GL_VIEWPORT, previousViewport);
  GLuint tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  if (framebuffer_ == 0) glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  if (complete) {
    glViewport(0, 0, width, height);
    glClearColor(kThumbBackground.r / 255.f, kThumbBackground.g / 255.f, kThumbBackground.b / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    Camera2D camera;
    camera.viewportPx = {static_cast<float>(width), static_cast<float>(height)};
    const game::Zone frame = thumbnailFrame(level, solution);  // płytka: tylko obszar z częściami
    camera.center = frame.center;
    camera.pixelsPerMeter = 0.96f * std::min(width / (2.f * frame.half.x), height / (2.f * frame.half.y));
    r.begin(camera);
    drawBackdrop(r, camera, kThumbBackground);
    SceneView view;
    view.level = &level;
    view.solution = solution;
    drawScene(r, view);
    r.end();
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
  if (!complete) {
    glDeleteTextures(1, &tex);
    tex = 0;
  }
  textures_[id] = tex;
  return tex;
}

void LevelThumbnails::clear() {
  for (auto& [id, tex] : textures_) {
    if (tex != 0) glDeleteTextures(1, &tex);
  }
  textures_.clear();
  if (framebuffer_ != 0) glDeleteFramebuffers(1, &framebuffer_);
  framebuffer_ = 0;
}

}  // namespace render
