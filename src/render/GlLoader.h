// Minimalny loader OpenGL 3.3.

#pragma once

// Minimalny loader OpenGL 3.3: funkcje 1.1 pochodzą z opengl32, resztę ładujemy przez
// SDL_GL_GetProcAddress. Typy wskaźników i stałe z nagłówków SDL (SDL_opengl_glext.h).

#include <SDL3/SDL_opengl.h>

#define MECHANIZM_GL_FUNCTIONS(X)                                      \
  X(PFNGLCREATESHADERPROC, glCreateShader)                             \
  X(PFNGLSHADERSOURCEPROC, glShaderSource)                             \
  X(PFNGLCOMPILESHADERPROC, glCompileShader)                           \
  X(PFNGLGETSHADERIVPROC, glGetShaderiv)                               \
  X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)                     \
  X(PFNGLDELETESHADERPROC, glDeleteShader)                             \
  X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                           \
  X(PFNGLATTACHSHADERPROC, glAttachShader)                             \
  X(PFNGLLINKPROGRAMPROC, glLinkProgram)                               \
  X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                             \
  X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)                   \
  X(PFNGLUSEPROGRAMPROC, glUseProgram)                                 \
  X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)                 \
  X(PFNGLUNIFORM1FPROC, glUniform1f)                                   \
  X(PFNGLUNIFORM2FPROC, glUniform2f)                                   \
  X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                       \
  X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                       \
  X(PFNGLGENBUFFERSPROC, glGenBuffers)                                 \
  X(PFNGLBINDBUFFERPROC, glBindBuffer)                                 \
  X(PFNGLBUFFERDATAPROC, glBufferData)                                 \
  X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)       \
  X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)               \
  X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor)               \
  X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced)               \
  X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                       \
  X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                       \
  X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)             \
  X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)         \
  X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)

#define MECHANIZM_GL_DECLARE(type, name) extern type name;
MECHANIZM_GL_FUNCTIONS(MECHANIZM_GL_DECLARE)
#undef MECHANIZM_GL_DECLARE

namespace render {
bool loadGl();  // po utworzeniu kontekstu; false gdy brakuje którejś funkcji
}
