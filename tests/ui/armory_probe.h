#pragma once

// LA SONDE DE L'ARMURERIE : la fenêtre dessinée hors jeu sur une armurerie
// d'essai, image par image, avec une souris qu'on promène.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/render/skin_pieces.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/shortcut_bar.h"
#include "ro/ui/ui_context.h"

#include "armory_samples.h"

namespace ro::test_support {

inline constexpr ro::ui::Viewport kArmoryViewport{.width_px = 1600.0F, .height_px = 900.0F};
inline constexpr float kArmoryFrameSeconds = 1.0F / 60.0F;
inline constexpr float kArmoryPlainPiecePixels = 8.0F;
// Le pas d'un balayage de la souris, et la marge qui garde la souris dans la
// colonne de la pièce, passé celle de l'étoile.
inline constexpr float kSweepStepPixels = 3.0F;
inline constexpr float kNameInsetPixels = 60.0F;
inline constexpr float kEdgeInsetPixels = 10.0F;
// Jusqu'où, du milieu d'une ligne, chercher deux boutons empilés.
inline constexpr float kStackSpanPixels = 30.0F;
// Ce qu'un glisser parcourt avant qu'ImGui le tienne pour un glisser.
inline constexpr float kDragTravelPixels = 30.0F;

[[nodiscard]] inline ro::ui::SkinArt PlainArmoryArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{
                .id = 1, .width = kArmoryPlainPiecePixels, .height = kArmoryPlainPiecePixels});
  }
  return art;
}

// LE FRANÇAIS REVIENT EN FIN D'ESSAI, quoi qu'il arrive : la langue est un état
// du processus, que les essais suivants liraient.
struct FrenchAfter {
  FrenchAfter() = default;
  FrenchAfter(const FrenchAfter&) = delete;
  FrenchAfter& operator=(const FrenchAfter&) = delete;
  FrenchAfter(FrenchAfter&&) = delete;
  FrenchAfter& operator=(FrenchAfter&&) = delete;
  ~FrenchAfter() { ro::core::UseFrench(); }
};

// L'intention d'un clic, qui part à l'appui ou au relâcher : la seconde
// image garde ses survols, et prend l'intention de la première si elle n'en a
// pas.
[[nodiscard]] inline ro::ui::ArmoryWindowAction Merged(ro::ui::ArmoryWindowAction first,
                                                       ro::ui::ArmoryWindowAction second) {
  if (second.verb == ro::ui::ArmoryVerb::kNothing) {
    first.hovered_piece = second.hovered_piece;
    first.hovered_id = second.hovered_id;
    first.hovered_set = second.hovered_set;
    return first;
  }
  return second;
}

struct ArmoryProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = PlainArmoryArt();
  ro::ui::ArmoryWindowState state;
  ArmorySample sample;
  // L'écran de l'essai.
  ro::ui::Viewport viewport = kArmoryViewport;
  // Une autre fenêtre, dessinée dans la même image : la source d'un glisser.
  std::function<void()> also;

  ArmoryProbe(int piece_count, ro::ui::ArmoryTab tab, int set_count = kSampleSetCount)
      : sample(piece_count, set_count) {
    state.open = true;
    state.tab_request = tab;
  }

  ro::ui::ArmoryWindowAction Frame() {
    ui.BeginFrame(viewport, kArmoryFrameSeconds);
    if (also) {
      also();
    }
    ro::ui::ArmoryWindowAction action = ro::ui::DrawArmoryWindow(state, sample.view, art);
    ui.EndFrame();
    return action;
  }

  void Settle() {
    for (int frame = 0; frame < 4; ++frame) {
      static_cast<void>(Frame());
    }
  }

  ro::ui::ArmoryWindowAction MoveTo(ImVec2 at) {
    ImGui::GetIO().AddMousePosEvent(at.x, at.y);
    return Frame();
  }

  ro::ui::ArmoryWindowAction Click(ImGuiMouseButton button = ImGuiMouseButton_Left) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(button, true);
    const ro::ui::ArmoryWindowAction pressed = Frame();
    io.AddMouseButtonEvent(button, false);
    return Merged(pressed, Frame());
  }

  void Search(std::string_view wanted) {
    const std::size_t length = std::min(wanted.size(), sizeof(state.search) - 1);
    std::copy_n(wanted.data(), length, state.search);
    state.search[length] = '\0';
    Settle();
  }

  [[nodiscard]] static const ImGuiWindow& Window() {
    const ImGuiWindow* window = ImGui::FindWindowByName("###armory");
    REQUIRE(window != nullptr);
    return *window;
  }

  // Balaie la colonne de la pièce jusqu'à survoler la pièce voulue, et rend le
  // milieu de sa ligne : le bouton du geste y est centré. La souris y reste.
  std::optional<ImVec2> FindRow(std::uint32_t piece_no) {
    return FindRowWhere([piece_no](const ro::ui::ArmoryWindowAction& action) {
      return action.hovered_piece == piece_no;
    });
  }

  // LA MÊME, POUR UN OBJET DU SAC, qui n'est pas une pièce : par son objet.
  std::optional<ImVec2> FindItemRow(std::uint32_t item_id) {
    return FindRowWhere([item_id](const ro::ui::ArmoryWindowAction& action) {
      return action.hovered_id == item_id;
    });
  }

  // BALAIE LA FENÊTRE jusqu'à survoler la carte du set ; rend un point au haut
  // de la carte, où le mannequin ne porte aucun bouton. La souris y reste.
  std::optional<ImVec2> FindSetCard(std::uint16_t set_no) {
    constexpr float kCardSweepPixels = 12.0F;
    constexpr float kIntoCardPixels = 10.0F;
    const ImGuiWindow& window = Window();
    for (float y = window.Pos.y + kEdgeInsetPixels; y < window.Pos.y + window.Size.y;
         y += kCardSweepPixels) {
      for (float x = window.Pos.x + kEdgeInsetPixels; x < window.Pos.x + window.Size.x;
           x += kCardSweepPixels) {
        if (MoveTo(ImVec2(x, y)).hovered_set == set_no) {
          const ImVec2 inside(x + kIntoCardPixels, y + kIntoCardPixels);
          static_cast<void>(MoveTo(inside));
          return inside;
        }
      }
    }
    return std::nullopt;
  }

  std::optional<ImVec2> FindRowWhere(
      const std::function<bool(const ro::ui::ArmoryWindowAction&)>& over_row) {
    const ImGuiWindow& window = Window();
    const float x = window.Pos.x + kNameInsetPixels;
    std::optional<float> top;
    float y = window.Pos.y;
    for (; y < window.Pos.y + window.Size.y; y += kSweepStepPixels) {
      const bool over = over_row(MoveTo(ImVec2(x, y)));
      if (over && !top.has_value()) {
        top = y;
      } else if (!over && top.has_value()) {
        break;
      }
    }
    if (!top.has_value()) {
      return std::nullopt;
    }
    const ImVec2 middle(x, (*top + y - kSweepStepPixels) * 0.5F);
    static_cast<void>(MoveTo(middle));
    return middle;
  }

  // LE BOUTON D'UN GESTE de la ligne : `passed` boutons se dépassent d'abord.
  // Une pièce rangée montre « Prendre » et « Équiper » côte à côte, « Équiper »
  // à droite, ou l'un sous l'autre, « Équiper » dessous : dans les deux cas,
  // « Équiper » est le premier. Empilés, ils laissent le milieu de la ligne
  // libre ; on les cherche juste au-dessous, puis juste au-dessus.
  std::optional<ImVec2> FindGesture(std::uint32_t piece_no, float row_y, int passed = 0) {
    if (const std::optional<ImVec2> side = FindGestureOnLine(piece_no, row_y, passed)) {
      return side;
    }
    for (const float direction : {1.0F, -1.0F}) {
      for (float offset = kSweepStepPixels; offset <= kStackSpanPixels;
           offset += kSweepStepPixels) {
        const std::optional<ImVec2> found =
            FindGestureOnLine(piece_no, row_y + direction * offset, 0);
        if (!found.has_value()) {
          continue;
        }
        if (passed == 0) {
          return found;
        }
        --passed;
        break;
      }
    }
    return std::nullopt;
  }

  // Balaie une ligne horizontale depuis la droite : un survol de la pièce SANS
  // objet survolé est un bouton — le nom, lui, donne aussi l'objet.
  std::optional<ImVec2> FindGestureOnLine(std::uint32_t piece_no, float row_y, int passed) {
    const ImGuiWindow& window = Window();
    bool seen_button = false;
    bool on_button = false;
    for (float x = window.Pos.x + window.Size.x - kEdgeInsetPixels;
         x > window.Pos.x + kNameInsetPixels; x -= kSweepStepPixels) {
      const ro::ui::ArmoryWindowAction action = MoveTo(ImVec2(x, row_y));
      const bool over_button = action.hovered_piece == piece_no && action.hovered_id == 0;
      if (over_button && passed == 0) {
        return ImVec2(x, row_y);
      }
      if (on_button && !over_button) {
        --passed;
      }
      on_button = over_button;
      seen_button = seen_button || over_button;
      if (!seen_button && action.hovered_piece == piece_no) {
        return std::nullopt;
      }
    }
    return std::nullopt;
  }

  // CLIQUE EN BALAYANT jusqu'à ce qu'un clic rende `wanted`, dans le rectangle
  // donné, de haut en bas puis de gauche à droite. `after_miss` se joue après
  // chaque clic qui n'a pas rendu le verbe voulu — refermer ce qu'il a ouvert.
  std::optional<ro::ui::ArmoryWindowAction> ClickUntil(
      ro::ui::ArmoryVerb wanted, ImVec2 least, ImVec2 most, float step,
      const std::function<void()>& after_miss = {}) {
    for (float x = least.x; x < most.x; x += step) {
      for (float y = least.y; y < most.y; y += kSweepStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        const ro::ui::ArmoryWindowAction action = Click();
        if (action.verb == wanted) {
          return action;
        }
        if (after_miss) {
          after_miss();
        }
      }
    }
    return std::nullopt;
  }
};

// UNE SOURCE DE GLISSER COMME CELLE DE L'INVENTORY : une place du sac, dans une
// petite fenêtre à droite de l'écran.
struct ArmoryBagSource {
  std::uint16_t slot = 0;
  ro::ui::ItemHolder from = ro::ui::ItemHolder::kInventory;
  bool worn = false;
  // Ce que `app` dit de l'objet : l'armurerie le prendrait.
  bool armory_takes = true;
  // La fenêtre du sac, à cette distance du bord droit de l'écran.
  float from_right_px = 200.0F;
  // Le milieu de l'objet, une fois dessiné.
  ImVec2 at{0.0F, 0.0F};

  void Draw() {
    constexpr float kFromTopPixels = 40.0F;
    constexpr std::uint32_t kItemId = 1201;
    ImGui::SetNextWindowPos(ImVec2(kArmoryViewport.width_px - from_right_px, kFromTopPixels));
    ImGui::Begin("sac_d_essai", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Button("objet");
    at = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5F,
                (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5F);
    if (ImGui::BeginDragDropSource()) {
      const ro::ui::ItemDrag carried{.item_id = kItemId,
                                     .client_slot = slot,
                                     .from = from,
                                     .worn = worn,
                                     .armory_takes = armory_takes};
      ImGui::SetDragDropPayload(ro::ui::kItemDragPayload, &carried, sizeof(carried));
      ImGui::TextUnformatted("objet");
      ImGui::EndDragDropSource();
    }
    ImGui::End();
  }
};

// LE GLISSER DE L'OBJET COMMENCE : la souris l'agrippe, puis s'en écarte assez
// pour qu'ImGui le tienne pour un glisser.
inline void GrabFromBag(ArmoryProbe& probe, ArmoryBagSource& bag) {
  probe.also = [&bag] { bag.Draw(); };
  probe.Settle();
  static_cast<void>(probe.MoveTo(bag.at));
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(bag.at.x - kDragTravelPixels, bag.at.y)));
  REQUIRE(ImGui::GetDragDropPayload() != nullptr);
}

// L'OBJET SE LÂCHE où est la souris ; rend l'intention de cette image.
inline ro::ui::ArmoryWindowAction DropHere(ArmoryProbe& probe) {
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  const ro::ui::ArmoryWindowAction dropped = probe.Frame();
  probe.also = nullptr;
  return dropped;
}

}  // namespace ro::test_support
