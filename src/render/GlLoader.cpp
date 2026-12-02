// Ładowanie funkcji OpenGL 3.3.

#include "render/GlLoader.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_video.h>

#define MECHANIZM_GL_DEFINE(type, name) type name = nullptr;
MECHANIZM_GL_FUNCTIONS(MECHANIZM_GL_DEFINE)
#undef MECHANIZM_GL_DEFINE

namespace render {

bool loadGl() {
  bool ok = true;
#define MECHANIZM_GL_LOAD(type, name)                                    \
  name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name));           \
  if (name == nullptr) {                                                 \
    SDL_Log("Brak funkcji OpenGL: %s", #name);                           \
    ok = false;                                                          \
  }
  MECHANIZM_GL_FUNCTIONS(MECHANIZM_GL_LOAD)
#undef MECHANIZM_GL_LOAD
  return ok;
}

}  // namespace render
