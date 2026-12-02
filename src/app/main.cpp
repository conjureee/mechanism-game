// Punkt wejścia gry: parsuje opcje i uruchamia App.
//   mechanizm [--level plik.json]

#include <cstdio>
#include <string>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "app/App.h"

int main(int argc, char** argv) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
#endif
  app::Options opt;  // bez --level gra startuje w menu
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--level" && i + 1 < argc) {
      opt.level = argv[++i];
    } else {
      std::printf("Nieznany argument: %s\n", arg.c_str());
      return 2;
    }
  }
  SDL_SetMainReady();
  return app::App(opt).run();
}
