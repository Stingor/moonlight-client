// LA COPIE D'UN SET DANS LA FICHE — fenêtre dessinée hors jeu : le nom
// proposé, rogné pour tenir, la copie qui part avec le nom écrit, et le bouton
// gris au plafond des sets.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

namespace {

using ro::test_support::ArmoryProbe;
using ro::test_support::kEdgeInsetPixels;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmorySetCopyName;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

constexpr int kSmallSample = 14;
// « Set 3 » : un nom qu'aucun autre ne contient.
constexpr std::uint16_t kPlainSet = 3;
// Un nom accentué trop long, et les « é » que sa copie en garde.
constexpr int kLongAccents = 9;
constexpr int kKeptAccents = 7;
// Le pas horizontal d'un balayage qui clique.
constexpr float kClickStepPixels = 12.0F;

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

struct CopyProbe : ArmoryProbe {
  CopyProbe() : ArmoryProbe(kSmallSample, ArmoryTab::kSets) {
    Settle();
    Reopen();
  }

  // La fiche du set, ouverte comme par un clic sur sa carte, sans saisie.
  void Reopen() {
    state.open_set = kPlainSet;
    state.sheet_layer = sample.sets[kPlainSet - 1U].kind;
    state.renaming = false;
    state.copying = false;
    Settle();
  }

  // BALAIE LA LIGNE DU HAUT de la fiche et clique chaque objet survolé pour la
  // première fois, jusqu'à ce que `done` soit vrai. `after_miss` remet la
  // fiche après un clic qui ne l'a pas rendu vrai.
  std::optional<ArmoryWindowAction> ClickHeader(
      const std::function<bool(const ArmoryWindowAction&)>& done,
      const std::function<void()>& after_miss) {
    const ImGuiWindow& sheet = Sheet();
    const float least_x = sheet.Pos.x + kEdgeInsetPixels;
    const float most_x = sheet.Pos.x + sheet.Size.x - kEdgeInsetPixels;
    const float top = sheet.Pos.y + 2.0F;
    const float bottom = top + ImGui::GetFrameHeightWithSpacing();
    std::vector<ImGuiID> clicked;
    for (float y = top; y < bottom; y += kSweepStepPixels) {
      for (float x = least_x; x < most_x; x += kClickStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        const ImGuiID hovered = GImGui->HoveredId;
        if (hovered == 0 || std::ranges::find(clicked, hovered) != clicked.end()) {
          continue;
        }
        clicked.push_back(hovered);
        const ArmoryWindowAction action = Click();
        if (done(action)) {
          return action;
        }
        after_miss();
      }
    }
    return std::nullopt;
  }
};

}  // namespace

TEST_CASE("Copie d'un set : « <nom> (copie) », le nom rogné pour tenir en 24 octets",
          "[ui][armory]") {
  CHECK(ArmorySetCopyName("Chasse") == "Chasse (copie)");
  CHECK(ArmorySetCopyName("  Chasse  ") == "Chasse (copie)");
  // Seize octets de nom, et les huit du suffixe.
  CHECK(ArmorySetCopyName("ABCDEFGHIJKLMNOPQRSTUVWX") == "ABCDEFGHIJKLMNOP (copie)");
  // La coupe ne garde pas le blanc qui la finirait.
  CHECK(ArmorySetCopyName("ABCDEFGHIJKLMNO PQRS") == "ABCDEFGHIJKLMNO (copie)");
  // Ni la moitié d'un caractère : « a » puis neuf « é » de deux octets, coupés
  // au seizième octet, qui tombe au milieu du huitième « é ».
  const auto accented = [](int count) {
    std::string name = "a";
    for (int rank = 0; rank < count; ++rank) {
      name += "é";
    }
    return name;
  };
  CHECK(ArmorySetCopyName(accented(kLongAccents)) == accented(kKeptAccents) + " (copie)");
  for (const std::string& name :
       {std::string("ABCDEFGHIJKLMNOPQRSTUVWX"), accented(kLongAccents)}) {
    CHECK(ArmorySetCopyName(name).size() <= ro::ui::kArmorySetNameBytes);
  }
}

TEST_CASE("Fiche d'un set : « Dupliquer » propose un nom, et la copie part avec le nom écrit",
          "[ui][armory]") {
  CopyProbe probe;
  // LE BOUTON ouvre la saisie, le nom proposé dedans.
  REQUIRE(probe
              .ClickHeader([&probe](const ArmoryWindowAction&) { return probe.state.copying; },
                           [&probe] { probe.Reopen(); })
              .has_value());
  CHECK(std::string_view(probe.state.rename) == "Set 3 (copie)");
  CHECK_FALSE(probe.state.renaming);

  // LE NOM CHANGÉ part tel qu'écrit, sans ses blancs.
  const auto start = [&probe] {
    probe.state.copying = true;
    std::snprintf(probe.state.rename, sizeof(probe.state.rename), "%s", "  Battue  ");
  };
  start();
  probe.Settle();
  const std::optional<ArmoryWindowAction> sent = probe.ClickHeader(
      [](const ArmoryWindowAction& action) { return action.verb == ArmoryVerb::kCopySet; },
      [&probe, &start] {
        probe.Reopen();
        start();
        probe.Settle();
      });
  REQUIRE(sent.has_value());
  CHECK(sent->set_no == kPlainSet);
  CHECK(sent->set_name == "Battue");
  CHECK_FALSE(probe.state.copying);
}

TEST_CASE("Fiche d'un set : au plafond des sets, « Dupliquer » reste gris", "[ui][armory]") {
  CopyProbe probe;
  probe.sample.view.set_capacity = static_cast<int>(probe.sample.view.sets.size());
  ++probe.sample.view.revision;
  probe.Reopen();
  CHECK_FALSE(probe
                  .ClickHeader([&probe](const ArmoryWindowAction&) { return probe.state.copying; },
                               [&probe] { probe.Reopen(); })
                  .has_value());

  // UNE SAISIE DÉJÀ OUVERTE ne l'envoie pas davantage.
  probe.state.copying = true;
  std::snprintf(probe.state.rename, sizeof(probe.state.rename), "%s", "Battue");
  probe.Settle();
  CHECK_FALSE(
      probe
          .ClickHeader(
              [](const ArmoryWindowAction& action) { return action.verb == ArmoryVerb::kCopySet; },
              [&probe] {
                if (!probe.state.open_set.has_value()) {
                  probe.Reopen();
                }
                probe.state.copying = true;
                probe.Settle();
              })
          .has_value());
}
