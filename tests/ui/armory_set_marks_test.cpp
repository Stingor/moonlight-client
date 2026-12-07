// LA MARQUE D'UN SET, dessinée hors jeu : la palette, dix teintes nommées et
// distinctes, et le rang zéro ou inconnu qui n'en est aucune — un rang inconnu
// que « Aucune » efface ; son choix dans le menu d'une carte et dans la fiche,
// qui garde le verrou ; sans l'organisation, ni menu ni bouton ; les gestes
// fermés, rien ne part.

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSample = 40;
constexpr int kTwoSets = 2;
// Le set 1, dernier de la grille ; une teinte, le bleu, qu'il porte.
constexpr std::uint16_t kMarked = 1;
constexpr std::uint8_t kBlue = static_cast<std::uint8_t>(ro::ui::ArmorySetHue::kBlue);
// Un rang qu'aucune palette de ce client ne connaît.
constexpr std::uint8_t kForeignHue = 42;
// Le balayage d'un menu : à cette distance de son bord gauche.
constexpr float kMenuInsetPixels = 30.0F;
constexpr float kMenuStepPixels = 1.0F;

// Le pas horizontal du balayage de la ligne du haut de la fiche.
constexpr float kHeaderStepPixels = 12.0F;

// La fiche ouverte : la fenêtre enfant `##fiche`.
[[nodiscard]] const ImGuiWindow& Sheet() {
  const ImGuiWindow* found = nullptr;
  for (const ImGuiWindow* window : GImGui->Windows) {
    if (window->ParentWindow != nullptr && window->WasActive &&
        std::string_view(window->Name).find("##fiche") != std::string_view::npos) {
      found = window;
    }
  }
  REQUIRE(found != nullptr);
  return *found;
}

// LE MENU OUVERT, s'il y en a un.
[[nodiscard]] const ImGuiWindow* OpenMenu() {
  return GImGui->OpenPopupStack.empty() ? nullptr : GImGui->OpenPopupStack.back().Window;
}

// CLIQUE DANS LE MENU OUVERT, de haut en bas, jusqu'au choix d'une marque. Il
// se mesure d'abord : à l'image où il s'ouvre, il n'a pas encore sa taille.
[[nodiscard]] std::optional<ArmoryWindowAction> ChooseInMenu(ArmoryProbe& probe) {
  probe.Settle();
  const ImGuiWindow* const menu = OpenMenu();
  REQUIRE(menu != nullptr);
  const ImVec2 least(menu->Pos.x + kMenuInsetPixels, menu->Pos.y + 2.0F);
  const ImVec2 most(least.x + kMenuStepPixels, menu->Pos.y + menu->Size.y);
  return probe.ClickUntil(ArmoryVerb::kStyleSet, least, most, kMenuStepPixels);
}

// Le set 1 marqué de bleu et verrouillé.
void MarkSet(ArmoryProbe& probe) {
  probe.sample.sets[kMarked - 1U].color = kBlue;
  probe.sample.sets[kMarked - 1U].locked = true;
  ++probe.sample.view.revision;
  probe.Settle();
}

}  // namespace

TEST_CASE("Armurerie, marques : dix teintes nommées, et aucune", "[ui][armory][organize]") {
  std::set<std::string> labels;
  std::set<ImU32> colors;
  for (std::uint8_t hue = 0; hue < ro::ui::kArmorySetHueCount; ++hue) {
    labels.emplace(ro::ui::ArmorySetHueLabel(hue));
    if (const std::optional<ImU32> color = ro::ui::ArmorySetHueColor(hue); color.has_value()) {
      colors.insert(*color);
    }
  }
  CHECK(labels.size() == ro::ui::kArmorySetHueCount);
  CHECK(colors.size() == ro::ui::kArmorySetHueCount - 1U);
  CHECK_FALSE(ro::ui::ArmorySetHueColor(0).has_value());
  // UN RANG INCONNU se montre comme aucun.
  CHECK_FALSE(ro::ui::ArmorySetHueColor(kForeignHue).has_value());
  CHECK(std::string(ro::ui::ArmorySetHueLabel(kForeignHue)) == ro::ui::ArmorySetHueLabel(0));
}

TEST_CASE("Armurerie, marques : le menu d'une carte choisit la marque, et garde le verrou",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.sample.view.organize = true;
  MarkSet(probe);
  const std::optional<ImVec2> card = probe.FindSetCard(kMarked);
  REQUIRE(card.has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));

  SECTION("une autre teinte part, le verrou tel quel") {
    // « Aucune » vient en premier : elle retire le bleu.
    const std::optional<ArmoryWindowAction> chosen = ChooseInMenu(probe);
    REQUIRE(chosen.has_value());
    CHECK(chosen->set_no == kMarked);
    CHECK(chosen->color == 0);
    CHECK(chosen->locked);
  }
  SECTION("les gestes fermés, rien ne part") {
    probe.sample.view.loading = true;
    probe.Settle();
    REQUIRE(OpenMenu() != nullptr);
    CHECK_FALSE(ChooseInMenu(probe).has_value());
  }
}

TEST_CASE("Armurerie, marques : la teinte qu'il porte déjà ne renvoie rien",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.sample.view.organize = true;
  probe.Settle();
  REQUIRE(probe.FindSetCard(kMarked).has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  // Sans marque, « Aucune » est cochée : la cliquer ferme le menu sans rien
  // envoyer, et le balayage ne trouve plus de marque à choisir.
  CHECK_FALSE(ChooseInMenu(probe).has_value());
}

TEST_CASE("Armurerie, marques : une marque inconnue s'efface par « Aucune »",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.sample.view.organize = true;
  probe.sample.sets[kMarked - 1U].color = kForeignHue;
  ++probe.sample.view.revision;
  probe.Settle();
  REQUIRE(probe.FindSetCard(kMarked).has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  // « Aucune » vient en premier, et rien n'y est coché.
  const std::optional<ArmoryWindowAction> chosen = ChooseInMenu(probe);
  REQUIRE(chosen.has_value());
  CHECK(chosen->set_no == kMarked);
  CHECK(chosen->color == 0);
}

TEST_CASE("Armurerie, marques : sans l'organisation, la carte n'a pas de menu",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.Settle();
  REQUIRE(probe.FindSetCard(kMarked).has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  CHECK(OpenMenu() == nullptr);
}

TEST_CASE("Armurerie, marques : la fiche choisit la marque par son bouton",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.sample.view.organize = true;
  MarkSet(probe);
  probe.state.open_set = kMarked;
  probe.state.sheet_layer = probe.sample.sets[kMarked - 1U].kind;
  probe.Settle();
  // LE BOUTON « MARQUE » : balayer la ligne du haut de la fiche jusqu'au menu
  // qu'il ouvre, le seul menu de cette ligne.
  const ImGuiWindow& sheet = Sheet();
  const float top = sheet.Pos.y + 2.0F;
  const float bottom = top + ImGui::GetFrameHeightWithSpacing();
  std::set<ImGuiID> clicked;
  bool opened = false;
  for (float y = top; y < bottom && !opened; y += ro::test_support::kSweepStepPixels) {
    for (float x = sheet.Pos.x + ro::test_support::kEdgeInsetPixels;
         x < sheet.Pos.x + sheet.Size.x && !opened; x += kHeaderStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      const ImGuiID hovered = GImGui->HoveredId;
      if (hovered == 0 || !clicked.insert(hovered).second) {
        continue;
      }
      static_cast<void>(probe.Click());
      opened = OpenMenu() != nullptr;
      if (!opened) {
        // Un autre bouton : la fiche se rouvre telle qu'elle était.
        probe.state.open_set = kMarked;
        probe.state.renaming = false;
        probe.state.copying = false;
        probe.Settle();
      }
    }
  }
  REQUIRE(opened);
  const std::optional<ArmoryWindowAction> chosen = ChooseInMenu(probe);
  REQUIRE(chosen.has_value());
  CHECK(chosen->set_no == kMarked);
  CHECK(chosen->color == 0);
  CHECK(chosen->locked);
}
