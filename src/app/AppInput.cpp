// Obsługa wejścia: mysz, klawiatura, skróty edytora i kamery.

#include "app/App.h"
#include "app/AppDetail.h"

#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include "core/Format.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "game/Runner.h"
#include "game/Snap.h"
#include "game/Validate.h"
#include "render/GlLoader.h"
#include "render/SceneRenderer.h"
#include "render/Visuals.h"
#include "ui/Panels.h"
#include "ui/Plots.h"
#include "ui/Theme.h"

namespace app {

using namespace detail;

void App::handleEvent(const SDL_Event& e) {
  syncBoardMirror();
  ImGui_ImplSDL3_ProcessEvent(&e);
  const bool uiMouse = ImGui::GetIO().WantCaptureMouse;
  const bool uiKeys = ImGui::GetIO().WantCaptureKeyboard;
  switch (e.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      quit_ = true;
      break;
    case SDL_EVENT_KEY_DOWN:
      if (uiKeys || e.key.repeat) break;
      if (e.key.key == SDLK_F11) {
        const bool fullscreen = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
        SDL_SetWindowFullscreen(window_, !fullscreen);
      } else if (e.key.key == SDLK_HOME) {
        mode_ == Mode::Guide ? fitGuideCamera() : fitCameraToLevel();
      } else if (mode_ == Mode::Menu) {
        if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) leaveToSelect();
        if (e.key.key == SDLK_F3) enterSandboxSelect();
        if (e.key.key == SDLK_F4) enterDemoSelect();
        if (e.key.key == SDLK_F5) enterGuide();
        if (e.key.key == SDLK_ESCAPE) quit_ = true;
      } else if (mode_ == Mode::LevelSelect) {
        if (e.key.key == SDLK_ESCAPE) mode_ = Mode::Menu;
        if (e.key.key >= SDLK_1 && e.key.key <= SDLK_9) openCampaignLevel(e.key.key - SDLK_1);
      } else if (mode_ == Mode::SandboxSelect) {
        if (e.key.key == SDLK_ESCAPE) mode_ = Mode::Menu;
        if (e.key.key == SDLK_1) openSandbox(game::SandboxKind::Board);
        if (e.key.key == SDLK_2) openSandbox(game::SandboxKind::Empty);
        if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) openSandbox(uiState_.sandboxKind);
        if (e.key.key == SDLK_Z) {
          setSandboxSupply(uiState_.sandboxSupply == game::SandboxSupply::Dc12V ? game::SandboxSupply::Ac9V
                                                                                 : game::SandboxSupply::Dc12V);
        }
      } else if (mode_ == Mode::Guide) {
        if (e.key.key == SDLK_ESCAPE) {
          if (!guideSearch_.empty()) {
            guideSearch_.clear();  // Esc czyści wyszukiwarkę jak w palecie, drugi Esc wraca do menu
          } else {
            sim_.reset();
            mode_ = Mode::Menu;
          }
        }
        if (e.key.key >= SDLK_1 && e.key.key <= SDLK_9) {
          const std::vector<std::string> parts = game::guideParts(guideSearch_);
          const size_t i = static_cast<size_t>(e.key.key - SDLK_1);
          if (i < parts.size()) openGuidePart(parts[i]);
        }
        if (e.key.key == SDLK_Q || e.key.key == SDLK_E) setGuideSlider(static_cast<int>(guideIndex_) + (e.key.key == SDLK_E ? 1 : -1));
      } else if (mode_ == Mode::DemoSelect) {
        if (e.key.key == SDLK_ESCAPE) mode_ = Mode::Menu;
        if (e.key.key >= SDLK_1 && e.key.key <= SDLK_9) openDemo(static_cast<size_t>(e.key.key - SDLK_1));
      } else if (resultShown() && (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)) {
        if (variantChecker_) return;  // „Sprawdzam warianty…”, wynik jeszcze nieznany
        const auto i = campaignIndex();
        const bool next = goal_.achieved() && !variantsFailed_ && inCampaign_ && i && *i + 1 < levelIds_.size();
        handleResultCommand(next ? ui::ResultCommand::Next : ui::ResultCommand::Menu);
      } else if (resultShown() && e.key.key == SDLK_ESCAPE) {
        handleResultCommand(ui::ResultCommand::Menu);
      } else if (e.key.key == SDLK_SPACE) {
        mode_ == Mode::Run ? stopRun() : startRun();
      } else if (e.key.key == SDLK_TAB && level_.board && (mode_ == Mode::Build || mode_ == Mode::Run)) {
        boardBottom_ = !boardBottom_;  // góra / spód płytki
      } else if (e.key.key == SDLK_F3 && level_.sandbox && !demo_ && (mode_ == Mode::Build || mode_ == Mode::Run)) {
        enterSandboxSelect();  // z sandboxa z powrotem do wyboru Płytka / Pusta przestrzeń
      } else if (demo_) {
        // pokaz: klawisze budowy (Esc, Delete, R, Q / E, 1-9) nic nie robią
      } else if (mode_ == Mode::Build && e.key.key == SDLK_ESCAPE) {
        if (!editor_->search().empty()) editor_->setSearch({});  // Esc czyści wyszukiwarkę, narzędzie zostaje
        else editor_->cancel();
      } else if (mode_ == Mode::Build && e.key.key == SDLK_DELETE) {
        editor_->deleteSelected();
      } else if (mode_ == Mode::Build && e.key.key == SDLK_R) {
        editor_->rotate();
      } else if (mode_ == Mode::Build && (e.key.key == SDLK_Q || e.key.key == SDLK_E)) {
        editor_->stepPlaceParam(e.key.key == SDLK_E ? +1 : -1);
      } else if (mode_ == Mode::Build && e.key.key >= SDLK_1 && e.key.key <= SDLK_9) {
        editor_->selectPaletteItem(e.key.key - SDLK_1);  // n-ty wiersz palety (części, przewód)
      }
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      if (!uiMouse && e.button.button == SDL_BUTTON_LEFT) {
        editor_->setMetersPerPixel(1.f / camera_.pixelsPerMeter);
        const Vec2 world = camera_.screenToWorld({e.button.x * pixelScale_, e.button.y * pixelScale_});
        if (mode_ == Mode::Build && demo_) editor_->selectAt(world);  // pokaz: tylko zaznaczenie, nic się nie stawia
        if (mode_ == Mode::Build && !demo_) editor_->click(world);
        if (mode_ == Mode::Run) pickInRun(world);
        if (mode_ == Mode::Run && sim_) {  // przycisk: wciśnięty, dopóki trzymasz lewy przycisk myszy
          if (const auto id = editor_->partAt(world)) {
            const game::PlacedPart* p = editor_->findPart(*id);
            const auto it = bindings_.components.find(*id);
            if (p != nullptr && p->type == "push_button" && it != bindings_.components.end()) {
              sim_->pressButton(it->second, true);
              heldButton_ = it->second;
            }
          }
        }
      }
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (e.button.button == SDL_BUTTON_LEFT && heldButton_) {
        if (sim_) sim_->pressButton(*heldButton_, false);
        heldButton_.reset();
      }
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      if (!uiMouse) {
        cameraMovedByUser_ = true;
        camera_.zoomAt({e.wheel.mouse_x * pixelScale_, e.wheel.mouse_y * pixelScale_},
                       std::pow(1.15f, e.wheel.y));
      }
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (!uiMouse && (e.motion.state & SDL_BUTTON_RMASK)) {
        cameraMovedByUser_ = true;
        camera_.panPixels({e.motion.xrel * pixelScale_, e.motion.yrel * pixelScale_});
      }
    {
      const Vec2 world = camera_.screenToWorld({e.motion.x * pixelScale_, e.motion.y * pixelScale_});
      editor_->mouseMove(world);
      break;
    }
    default:
      break;
  }
}

}  // namespace app
