// Renderer 2D: shader kształtów (SDF) i rysowanie instancjami.

#include "render/Renderer2D.h"

#include <SDL3/SDL_log.h>

#include <cmath>
#include <cstddef>

#include "render/GlLoader.h"

namespace render {

namespace {

constexpr float kBox = 0.f, kCircle = 1.f, kRing = 2.f, kCapsule = 3.f, kGear = 4.f;

const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec2 iCenter;
layout(location = 2) in vec2 iHalf;
layout(location = 3) in float iAngle;
layout(location = 4) in float iKind;
layout(location = 5) in float iParam;
layout(location = 6) in float iExtra;
layout(location = 7) in vec4 iColor;
uniform vec2 uCamCenter;
uniform float uPpm;
uniform vec2 uViewport;
uniform vec2 uMirror;  // x' = uMirror.x·x + uMirror.y (lustro płytki od spodu; bez lustra (1, 0))
out vec2 vLocal;
flat out vec2 vHalf;
flat out float vKind, vParam, vExtra;
flat out vec4 vColor;
void main() {
  vec2 h = iHalf + vec2(1.5 / uPpm);  // margines na wygładzenie krawędzi
  vec2 local = aCorner * h;
  float c = cos(iAngle), s = sin(iAngle);
  vec2 world = iCenter + vec2(c * local.x - s * local.y, s * local.x + c * local.y);
  world.x = uMirror.x * world.x + uMirror.y;
  gl_Position = vec4((world - uCamCenter) * uPpm / (uViewport * 0.5), 0.0, 1.0);
  vLocal = local;
  vHalf = iHalf;
  vKind = iKind;
  vParam = iParam;
  vExtra = iExtra;
  vColor = iColor;
}
)";

const char* kFragmentShader = R"(#version 330 core
in vec2 vLocal;
flat in vec2 vHalf;
flat in float vKind, vParam, vExtra;
flat in vec4 vColor;
uniform float uPpm;
out vec4 fragColor;

float sdf(vec2 p) {
  if (vKind < 0.5) {            // prostokąt; vParam = promień zaokrąglenia rogów
    vec2 q = abs(p) - vHalf + vParam;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vParam;
  }
  if (vKind < 1.5) return length(p) - vHalf.x;                                    // koło
  if (vKind < 2.5) return abs(length(p) - (vHalf.x - vParam * 0.5)) - vParam * 0.5;  // pierścień
  if (vKind < 3.5) {            // kapsuła wzdłuż osi X
    vec2 q = vec2(max(abs(p.x) - (vHalf.x - vHalf.y), 0.0), p.y);
    return length(q) - vHalf.y;
  }
  // koło zębate: vParam = liczba zębów z, vExtra = promień podziałowy R, moduł m = 2R/z;
  // głowa zęba 0,9 m nad kołem podziałowym, stopa 1,1 m pod nim; zarys trapezowy
  float z = vParam, R = vExtra, m = 2.0 * R / z;
  float rTip = R + 0.9 * m, rRoot = R - 1.1 * m;
  float r = length(p);
  float t = abs(fract(atan(p.y, p.x) * z / 6.2831853 + 0.5) - 0.5);  // 0 = środek zęba
  float w = mix(0.30, 0.16, clamp((r - rRoot) / (rTip - rRoot), 0.0, 1.0));
  float tooth = max((t - w) * 6.2831853 * r / z, r - rTip);
  return min(r - rRoot, tooth);
}

void main() {
  float alpha = clamp(0.5 - sdf(vLocal) * uPpm, 0.0, 1.0);  // wygładzona krawędź, szeroka na piksel
  if (alpha <= 0.0) discard;
  fragColor = vec4(vColor.rgb, vColor.a * alpha);
}
)";

const char* kTriangleVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec4 aColor;
uniform vec2 uCamCenter;
uniform float uPpm;
uniform vec2 uViewport;
uniform vec2 uMirror;
out vec4 vColor;
void main() {
  vec2 p = vec2(uMirror.x * aPos.x + uMirror.y, aPos.y);
  gl_Position = vec4((p - uCamCenter) * uPpm / (uViewport * 0.5), 0.0, 1.0);
  vColor = aColor;
}
)";

const char* kTriangleFragmentShader = R"(#version 330 core
in vec4 vColor;
out vec4 fragColor;
void main() { fragColor = vColor; }
)";

unsigned compile(GLenum type, const char* source) {
  const unsigned shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    SDL_Log("Błąd kompilacji shadera: %s", log);
  }
  return shader;
}

unsigned link(const char* vertexSource, const char* fragmentSource) {
  const unsigned vs = compile(GL_VERTEX_SHADER, vertexSource);
  const unsigned fs = compile(GL_FRAGMENT_SHADER, fragmentSource);
  const unsigned program = glCreateProgram();
  glAttachShader(program, vs);
  glAttachShader(program, fs);
  glLinkProgram(program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint linked = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (!linked) {
    char log[1024];
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    SDL_Log("Błąd linkowania shadera: %s", log);
    return 0;
  }
  return program;
}

}  // namespace

bool Renderer2D::init() {
  program_ = link(kVertexShader, kFragmentShader);
  triProgram_ = link(kTriangleVertexShader, kTriangleFragmentShader);
  if (program_ == 0 || triProgram_ == 0) return false;
  uTriCamCenter_ = glGetUniformLocation(triProgram_, "uCamCenter");
  uTriPpm_ = glGetUniformLocation(triProgram_, "uPpm");
  uTriMirror_ = glGetUniformLocation(triProgram_, "uMirror");
  uTriViewport_ = glGetUniformLocation(triProgram_, "uViewport");
  glGenVertexArrays(1, &triVao_);
  glBindVertexArray(triVao_);
  glGenBuffers(1, &triVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, triVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TriVertex), reinterpret_cast<const void*>(offsetof(TriVertex, x)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(TriVertex),
                        reinterpret_cast<const void*>(offsetof(TriVertex, color)));
  glBindVertexArray(0);
  uCamCenter_ = glGetUniformLocation(program_, "uCamCenter");
  uPpm_ = glGetUniformLocation(program_, "uPpm");
  uMirror_ = glGetUniformLocation(program_, "uMirror");
  uViewport_ = glGetUniformLocation(program_, "uViewport");

  const float quad[] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
  glGenVertexArrays(1, &vao_);
  glBindVertexArray(vao_);
  glGenBuffers(1, &quadVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

  glGenBuffers(1, &instanceVbo_);
  glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
  constexpr GLsizei stride = sizeof(Instance);
  const auto attrib = [&](GLuint index, GLint size, GLenum type, GLboolean norm, size_t offset) {
    glEnableVertexAttribArray(index);
    glVertexAttribPointer(index, size, type, norm, stride, reinterpret_cast<const void*>(offset));
    glVertexAttribDivisor(index, 1);
  };
  attrib(1, 2, GL_FLOAT, GL_FALSE, offsetof(Instance, cx));
  attrib(2, 2, GL_FLOAT, GL_FALSE, offsetof(Instance, hx));
  attrib(3, 1, GL_FLOAT, GL_FALSE, offsetof(Instance, angle));
  attrib(4, 1, GL_FLOAT, GL_FALSE, offsetof(Instance, kind));
  attrib(5, 1, GL_FLOAT, GL_FALSE, offsetof(Instance, param));
  attrib(6, 1, GL_FLOAT, GL_FALSE, offsetof(Instance, extra));
  attrib(7, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Instance, color));
  glBindVertexArray(0);
  return true;
}

void Renderer2D::begin(const Camera2D& camera) {
  camera_ = camera;
  instances_.clear();
  triangles_.clear();
}

void Renderer2D::push(Instance i) {
  if (tintAmount_ > 0.f) {  // przegrzanie / spalenie
    const auto m = [k = tintAmount_](uint8_t a, uint8_t b) { return static_cast<uint8_t>(a + (b - a) * k); };
    i.color = {m(i.color.r, tint_.r), m(i.color.g, tint_.g), m(i.color.b, tint_.b), i.color.a};
  }
  instances_.push_back(i);
}

void Renderer2D::box(Vec2 c, Vec2 half, float angle, Color color, float cornerRadius) {
  push({c.x, c.y, half.x * inflate_, half.y * inflate_, angle, kBox, cornerRadius * inflate_, 0.f, color});
}

void Renderer2D::circle(Vec2 c, float radius, Color color, float angle) {
  push({c.x, c.y, radius * inflate_, radius * inflate_, angle, kCircle, 0.f, 0.f, color});
}

void Renderer2D::ring(Vec2 c, float radius, float thickness, Color color) {
  push({c.x, c.y, radius * inflate_, radius * inflate_, 0.f, kRing, thickness * inflate_, 0.f, color});
}

void Renderer2D::line(Vec2 a, Vec2 b, float width, Color color) {
  width *= inflate_;
  const Vec2 d = b - a;
  const float halfLen = d.length() * 0.5f + width * 0.5f;
  const Vec2 mid = (a + b) * 0.5f;
  push({mid.x, mid.y, halfLen, width * 0.5f, std::atan2(d.y, d.x), kCapsule, 0.f, 0.f, color});
}

void Renderer2D::gear(Vec2 c, float pitchRadius, int teeth, float angle, Color color) {
  const float outer = pitchRadius * (1.f + 2.f / static_cast<float>(teeth));  // R + m
  push({c.x, c.y, outer, outer, angle, kGear, static_cast<float>(teeth), pitchRadius, color});
}

void Renderer2D::triangle(Vec2 a, Vec2 b, Vec2 c, Color color) {
  triangles_.push_back({a.x, a.y, color});
  triangles_.push_back({b.x, b.y, color});
  triangles_.push_back({c.x, c.y, color});
}

void Renderer2D::end() {
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (!triangles_.empty()) {  // warstwa spodnia
    glUseProgram(triProgram_);
    glUniform2f(uTriCamCenter_, camera_.center.x, camera_.center.y);
    glUniform1f(uTriPpm_, camera_.pixelsPerMeter);
    glUniform2f(uTriMirror_, camera_.mirrored ? -1.f : 1.f, camera_.mirrored ? 2.f * camera_.mirrorAxisX : 0.f);
    glUniform2f(uTriViewport_, camera_.viewportPx.x, camera_.viewportPx.y);
    glBindVertexArray(triVao_);
    glBindBuffer(GL_ARRAY_BUFFER, triVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(triangles_.size() * sizeof(TriVertex)), triangles_.data(),
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(triangles_.size()));
    glBindVertexArray(0);
  }
  if (instances_.empty()) {
    glUseProgram(0);
    return;
  }
  glUseProgram(program_);
  glUniform2f(uCamCenter_, camera_.center.x, camera_.center.y);
  glUniform1f(uPpm_, camera_.pixelsPerMeter);
  glUniform2f(uMirror_, camera_.mirrored ? -1.f : 1.f, camera_.mirrored ? 2.f * camera_.mirrorAxisX : 0.f);
  glUniform2f(uViewport_, camera_.viewportPx.x, camera_.viewportPx.y);
  glEnable(GL_BLEND);
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances_.size() * sizeof(Instance)),
               instances_.data(), GL_STREAM_DRAW);
  glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(instances_.size()));
  glBindVertexArray(0);
  glUseProgram(0);
}

}  // namespace render
