#pragma once

// LE BANC DU MENU D'UN LIEN : un vrai contexte ImGui, sans GPU, que les essais
// du menu partagent.

#include <cstdint>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/chat_link.h"
#include "ro/ui/ui_context.h"

namespace chat_link_menu_bench {

using ro::ui::ChatLinkAsk;
using ro::ui::ChatLinkGesture;
using ro::ui::ChatLinkKind;
using ro::ui::MvpLinkMenuFacts;
using ro::ui::PlayerLinkRefusals;

inline constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
inline constexpr float kFrameSeconds = 1.0F / 60.0F;
inline constexpr const char* kMenuId = "menu_lien";
inline constexpr std::uint32_t kBaphomet = 1039;
inline constexpr std::uint32_t kToken = 4;
// Où le menu s'ouvre, puis le balayage qui cherche une entrée.
inline constexpr ImVec2 kOpenAt(100.0F, 100.0F);
inline constexpr float kSweepStepPixels = 3.0F;
inline constexpr float kSweepInsetPixels = 30.0F;
inline constexpr int kSettleFrames = 3;

// UN MENU DE LIEN QUI TOURNE : un vrai contexte ImGui, sans GPU. Ce que ses
// fenêtres écrivent — entrées et infobulles — se relit dans `logged`.
struct MenuBench {
  ro::ui::UiContext ui;
  ChatLinkKind kind = ChatLinkKind::kMvp;
  std::uint32_t item_id = kBaphomet;
  std::string label = "[MVP: Baphomet (prt_maze03)]";
  const PlayerLinkRefusals* refusals = nullptr;
  const MvpLinkMenuFacts* facts = nullptr;
  ro::ui::NaviSearchMenuFacts navi;
  const ro::ui::ChatUrlFacts* url = nullptr;
  bool staff_warp = false;
  ro::ui::ItemLinkFacts link_facts;
  bool open_asked = true;
  std::string logged;
  ChatLinkAsk answered;

  ChatLinkAsk Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ImGui::LogToBuffer();
    ImGui::Begin("banc_lien");
    if (open_asked) {
      ImGui::OpenPopup(kMenuId);
      open_asked = false;
    }
    const ChatLinkAsk asked = ro::ui::DrawChatLinkMenu(
        kMenuId, kind, item_id, kToken, label, link_facts, refusals, facts, navi, url, staff_warp);
    ImGui::End();
    logged = ImGui::GetCurrentContext()->LogBuffer.c_str();
    ImGui::LogFinish();
    ui.EndFrame();
    if (asked.gesture != ChatLinkGesture::kNothing) {
      answered = asked;
    }
    return asked;
  }

  // Ouvre le menu sous la souris et le laisse se poser.
  void Open() {
    ImGui::GetIO().AddMousePosEvent(kOpenAt.x, kOpenAt.y);
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
    REQUIRE_FALSE(GImGui->OpenPopupStack.empty());
  }

  [[nodiscard]] bool Shows(std::string_view text) const {
    return logged.find(text) != std::string::npos;
  }
  // `first` est écrit avant `second`.
  [[nodiscard]] bool Before(std::string_view first, std::string_view second) const {
    const std::size_t at_first = logged.find(first);
    const std::size_t at_second = logged.find(second);
    return at_first != std::string::npos && at_second != std::string::npos && at_first < at_second;
  }

  // Survole les entrées de haut en bas jusqu'à `label` — ou, grisée, jusqu'à
  // ce que `seen` paraisse.
  bool Hover(const char* entry, const char* seen = nullptr) {
    ImGuiWindow* menu = GImGui->OpenPopupStack.back().Window;
    REQUIRE(menu != nullptr);
    const ImGuiID wanted = menu->GetID(entry);
    const float x = menu->Pos.x + kSweepInsetPixels;
    for (float y = menu->Pos.y; y < menu->Pos.y + menu->Size.y; y += kSweepStepPixels) {
      ImGui::GetIO().AddMousePosEvent(x, y);
      static_cast<void>(Frame());
      static_cast<void>(Frame());
      if ((seen == nullptr && GImGui->HoveredId == wanted) || (seen != nullptr && Shows(seen))) {
        return true;
      }
    }
    return false;
  }

  void Click() {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    static_cast<void>(Frame());
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
  }
};

}  // namespace chat_link_menu_bench
