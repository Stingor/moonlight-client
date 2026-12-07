// LE DÉPLACEMENT D'UN SET DANS LA GRILLE, dessinée hors jeu : une carte tirée
// et lâchée sur une autre passe devant elle ; lâchée sur la carte qui crée un
// set, elle va à la fin. Lâchée devant la carte qui la suit déjà, rien ne
// part — dans l'ordre entier des sets, celui qu'aucun filtre ne cache. Lâchée
// sur elle-même, rien ne part et sa fiche ne s'ouvre pas. Sans l'organisation,
// les gestes fermés, ou son set en vol, aucune carte ne se tire.

#include <cstdint>
#include <optional>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSample = 40;
// Quatre sets : la grille les range 4, 3, 2, 1 (`ArmorySample` les numérote
// à rebours de leur rang).
constexpr int kFourSets = 4;
constexpr int kTwoSets = 2;
// Le set que la case « Portables par… » cache, entre deux cartes montrées.
constexpr std::uint16_t kHiddenSet = 3;

[[nodiscard]] std::optional<ImVec2> FindCard(ArmoryProbe& probe, std::uint16_t set_no) {
  return probe.FindSetCard(set_no);
}

// AGRIPPE LA CARTE et l'écarte : rend vrai si le glisser a commencé.
[[nodiscard]] bool Grab(ArmoryProbe& probe, ImVec2 at) {
  static_cast<void>(probe.MoveTo(at));
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(at.x + ro::test_support::kDragTravelPixels, at.y)));
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  return carried != nullptr && carried->IsDataType(ro::ui::kArmorySetDragPayload);
}

// LÂCHE SUR `at`, survolé deux images : la cible prend la carte à la première.
ArmoryWindowAction DropAt(ArmoryProbe& probe, ImVec2 at) {
  static_cast<void>(probe.MoveTo(at));
  static_cast<void>(probe.MoveTo(at));
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  return probe.Frame();
}

}  // namespace

TEST_CASE("Armurerie, sets : une carte lâchée sur une autre passe devant elle",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kFourSets);
  probe.sample.view.organize = true;
  probe.Settle();
  const std::optional<ImVec2> first = FindCard(probe, 4);
  const std::optional<ImVec2> second = FindCard(probe, 3);
  const std::optional<ImVec2> last = FindCard(probe, 1);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  REQUIRE(last.has_value());

  SECTION("la dernière devant la première") {
    REQUIRE(Grab(probe, *last));
    // LA CIBLE L'ACCEPTE avant le lâcher : son trait d'insertion se peint.
    static_cast<void>(probe.MoveTo(*first));
    static_cast<void>(probe.MoveTo(*first));
    CHECK(GImGui->DragDropAcceptIdCurr != 0);
    const ArmoryWindowAction moved = DropAt(probe, *first);
    CHECK(moved.verb == ArmoryVerb::kMoveSet);
    CHECK(moved.set_no == 1);
    CHECK(moved.before_set_no == 4);
  }
  SECTION("devant la carte qui la suit déjà, rien ne part") {
    REQUIRE(Grab(probe, *first));
    static_cast<void>(probe.MoveTo(*second));
    static_cast<void>(probe.MoveTo(*second));
    CHECK(GImGui->DragDropAcceptIdCurr == 0);
    CHECK(DropAt(probe, *second).verb == ArmoryVerb::kNothing);
  }
  SECTION("sur elle-même, rien ne part, et sa fiche ne s'ouvre pas") {
    REQUIRE(Grab(probe, *last));
    CHECK(DropAt(probe, *last).verb == ArmoryVerb::kNothing);
    static_cast<void>(probe.Frame());
    CHECK_FALSE(probe.state.open_set.has_value());
  }
}

TEST_CASE("Armurerie, sets : une carte lâchée sur la carte « Nouveau set » va à la fin",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
  probe.sample.view.organize = true;
  probe.Settle();
  const std::optional<ImVec2> first = FindCard(probe, 2);
  const std::optional<ImVec2> last = FindCard(probe, 1);
  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  // LA CARTE NOUVELLE SUIT LA DERNIÈRE, sur la même rangée, au même pas.
  REQUIRE(first->y == last->y);
  const ImVec2 fresh(last->x + (last->x - first->x), last->y);

  SECTION("la première y va") {
    REQUIRE(Grab(probe, *first));
    const ArmoryWindowAction moved = DropAt(probe, fresh);
    CHECK(moved.verb == ArmoryVerb::kMoveSet);
    CHECK(moved.set_no == 2);
    CHECK(moved.before_set_no == 0);
  }
  SECTION("la dernière y est déjà") {
    REQUIRE(Grab(probe, *last));
    CHECK(DropAt(probe, fresh).verb == ArmoryVerb::kNothing);
  }
}

TEST_CASE("Armurerie, sets : la grille filtrée juge le lâcher sur l'ordre entier",
          "[ui][armory][organize]") {
  SECTION("devant la carte qui suit un set caché") {
    // LE SET 3 EST D'UN AUTRE JOB : la grille montre 4, 2, 1. La carte 4 lâchée
    // devant la 2 la fait passer après le 3.
    ArmoryProbe probe(kSample, ArmoryTab::kSets, kFourSets);
    probe.sample.view.organize = true;
    probe.sample.sets[kHiddenSet - 1U].job_here = false;
    ++probe.sample.view.sets_revision;
    probe.Settle();
    REQUIRE_FALSE(FindCard(probe, kHiddenSet).has_value());
    const std::optional<ImVec2> first = FindCard(probe, 4);
    const std::optional<ImVec2> after_hidden = FindCard(probe, 2);
    REQUIRE(first.has_value());
    REQUIRE(after_hidden.has_value());
    REQUIRE(Grab(probe, *first));
    const ArmoryWindowAction moved = DropAt(probe, *after_hidden);
    CHECK(moved.verb == ArmoryVerb::kMoveSet);
    CHECK(moved.set_no == 4);
    CHECK(moved.before_set_no == 2);
  }
  SECTION("sur « Nouveau set » quand le dernier est caché") {
    // LE SET 1, dernier de l'ordre, se cache : la carte « Nouveau set » prend
    // sa place, et la carte 2 qu'on y lâche passe après lui.
    ArmoryProbe probe(kSample, ArmoryTab::kSets, kTwoSets);
    probe.sample.view.organize = true;
    probe.Settle();
    const std::optional<ImVec2> fresh = FindCard(probe, 1);
    REQUIRE(fresh.has_value());
    probe.sample.sets[0].job_here = false;
    ++probe.sample.view.sets_revision;
    probe.Settle();
    REQUIRE_FALSE(FindCard(probe, 1).has_value());
    const std::optional<ImVec2> shown = FindCard(probe, 2);
    REQUIRE(shown.has_value());
    REQUIRE(Grab(probe, *shown));
    const ArmoryWindowAction moved = DropAt(probe, *fresh);
    CHECK(moved.verb == ArmoryVerb::kMoveSet);
    CHECK(moved.set_no == 2);
    CHECK(moved.before_set_no == 0);
  }
}

TEST_CASE("Armurerie, sets : sans l'organisation ou les gestes fermés, rien ne se tire",
          "[ui][armory][organize]") {
  ArmoryProbe probe(kSample, ArmoryTab::kSets, kFourSets);
  probe.Settle();
  const std::optional<ImVec2> last = FindCard(probe, 1);
  REQUIRE(last.has_value());

  SECTION("sans l'organisation") { CHECK_FALSE(Grab(probe, *last)); }
  SECTION("un set en vol") {
    probe.sample.view.organize = true;
    probe.sample.sets[0].pending = true;
    ++probe.sample.view.revision;
    probe.Settle();
    CHECK_FALSE(Grab(probe, *last));
  }
  SECTION("les gestes fermés") {
    probe.sample.view.organize = true;
    probe.sample.view.loading = true;
    probe.Settle();
    CHECK_FALSE(Grab(probe, *last));
  }
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  static_cast<void>(probe.Frame());
}
