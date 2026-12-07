// L'ONGLET JOURNAL DE L'ARMURERIE, dessiné hors jeu : les gestes d'ensemble se
// replient sous leur en-tête, qui les suit dans la liste ; un en-tête encore
// absent laisse chaque ligne seule. « Actualiser » et « Plus anciennes »
// rendent leur verbe, et se grisent pendant une lecture ; sans organisation
// servie, l'onglet ne se montre pas.

#include "ro/ui/armory_journal.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryJournalView;
using ro::ui::ArmoryLogGroup;
using ro::ui::ArmoryLogLineView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 6;
constexpr int kOneSet = 1;
constexpr float kSweepStepPixels = 6.0F;
constexpr float kButtonStepPixels = 12.0F;
// Les actions du serveur : un dépôt, le dépôt groupé qui en porte, un
// renommage.
constexpr std::uint8_t kDeposit = 1;
constexpr std::uint8_t kDepositMany = 50;
constexpr std::uint8_t kRename = 11;
constexpr std::string_view kMemberWords = "membre-du-groupe";
constexpr std::string_view kHeadWords = "en-tete-du-groupe";
constexpr std::string_view kAloneWords = "ligne-seule";

[[nodiscard]] ArmoryLogLineView Line(std::uint64_t cursor, std::uint8_t action, std::uint8_t cause,
                                     std::string_view words = {}) {
  return ArmoryLogLineView{
      .cursor = cursor, .action = action, .cause = cause, .words = std::string(words)};
}

// DEUX DÉPÔTS que porte leur en-tête, plus ancien qu'eux ; puis un renommage.
[[nodiscard]] std::vector<ArmoryLogLineView> GroupedPage() {
  return {Line(9, kDeposit, kDepositMany, kMemberWords), Line(8, kDeposit, kDepositMany),
          Line(7, kDepositMany, 0, kHeadWords), Line(6, kRename, 0, kAloneWords)};
}

struct JournalProbe : ArmoryProbe {
  ArmoryJournalView journal;

  explicit JournalProbe(bool shown = true)
      : ArmoryProbe(kSmallSample, ArmoryTab::kJournal, kOneSet) {
    sample.view.organize = true;
    journal.lines = GroupedPage();
    journal.read = true;
    journal.more = true;
    sample.view.journal = shown ? &journal : nullptr;
    Settle();
  }

  // LE TEXTE QUE L'IMAGE ÉCRIT. ⚠ Le journal d'ImGui ouvre de lui-même les
  // nœuds qu'il traverse, sauf à une profondeur nulle : sans elle, un nœud
  // replié ne le resterait pas.
  [[nodiscard]] std::string LoggedFrame() {
    ui.BeginFrame(viewport, ro::test_support::kArmoryFrameSeconds);
    ImGui::LogToBuffer(0);
    static_cast<void>(ro::ui::DrawArmoryWindow(state, sample.view, art));
    std::string logged = GImGui->LogBuffer.c_str();
    ImGui::LogFinish();
    ui.EndFrame();
    return logged;
  }

  // CHAQUE ÉLÉMENT DE L'ONGLET, cliqué une fois, l'onglet rouvert après
  // chaque clic, jusqu'à ce que `done` dise vrai ; les verbes rendus.
  template <typename Done>
  std::set<ArmoryVerb> ClickEach(Done done) {
    std::set<ArmoryVerb> verbs;
    std::set<ImGuiID> clicked;
    const ImGuiWindow& window = Window();
    const float bottom = window.Pos.y + window.Size.y;
    const float right = window.Pos.x + window.Size.x;
    // SOUS LA BARRE DES ONGLETS : un clic n'y change pas d'onglet.
    const float top = window.DC.CursorStartPos.y + ImGui::GetFrameHeightWithSpacing();
    for (float y = top; y < bottom; y += kSweepStepPixels) {
      for (float x = window.Pos.x + kEdgeInsetPixels; x < right; x += kButtonStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        const ImGuiID hovered = GImGui->HoveredId;
        if (hovered == 0 || !clicked.insert(hovered).second) {
          continue;
        }
        verbs.insert(Click().verb);
        state.open = true;
        state.tab_request = ArmoryTab::kJournal;
        Settle();
        if (done()) {
          return verbs;
        }
      }
    }
    return verbs;
  }
};

}  // namespace

TEST_CASE("Armurerie, journal : un geste d'ensemble se replie sous son en-tête",
          "[ui][armory][journal]") {
  const std::vector<ArmoryLogLineView> lines = GroupedPage();
  const std::vector<ArmoryLogGroup> groups = ro::ui::ArmoryLogGroupsOf(lines);
  REQUIRE(groups.size() == 2);
  CHECK(groups[0].head == 2);
  CHECK(groups[0].first == 0);
  CHECK(groups[0].count == 2);
  CHECK(groups[1].head == 3);
  CHECK(groups[1].count == 0);
}

TEST_CASE("Armurerie, journal : sans son en-tête, chaque ligne reste seule",
          "[ui][armory][journal]") {
  SECTION("l'en-tête viendra avec la page suivante") {
    const std::vector<ArmoryLogLineView> lines = {Line(9, kDeposit, kDepositMany),
                                                  Line(8, kDeposit, kDepositMany)};
    const std::vector<ArmoryLogGroup> groups = ro::ui::ArmoryLogGroupsOf(lines);
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].count == 0);
    CHECK(groups[1].head == 1);
    CHECK(groups[1].count == 0);
  }
  SECTION("la ligne qui suit n'est pas leur en-tête") {
    const std::vector<ArmoryLogLineView> lines = {Line(9, kDeposit, kDepositMany),
                                                  Line(8, kRename, 0)};
    const std::vector<ArmoryLogGroup> groups = ro::ui::ArmoryLogGroupsOf(lines);
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].head == 0);
    CHECK(groups[0].count == 0);
    CHECK(groups[1].head == 1);
  }
}

TEST_CASE("Armurerie, journal : l'en-tête se montre, ses lignes à son ouverture",
          "[ui][armory][journal]") {
  JournalProbe probe;
  REQUIRE(probe.state.tab == ArmoryTab::kJournal);
  const std::string before = probe.LoggedFrame();
  CHECK(before.find(kHeadWords) != std::string::npos);
  CHECK(before.find(kAloneWords) != std::string::npos);
  CHECK(before.find(kMemberWords) == std::string::npos);
  bool unfolded = false;
  static_cast<void>(probe.ClickEach([&probe, &unfolded] {
    unfolded = probe.LoggedFrame().find(kMemberWords) != std::string::npos;
    return unfolded;
  }));
  CHECK(unfolded);
}

TEST_CASE("Armurerie, journal : Actualiser et Plus anciennes", "[ui][armory][journal]") {
  JournalProbe probe;
  SECTION("rendent leur verbe") {
    const std::set<ArmoryVerb> verbs = probe.ClickEach([] { return false; });
    CHECK(verbs.contains(ArmoryVerb::kLogRefresh));
    CHECK(verbs.contains(ArmoryVerb::kLogOlder));
  }
  SECTION("se grisent pendant une lecture, qui se dit") {
    probe.journal.asking = true;
    CHECK(probe.LoggedFrame().find("Lecture du journal") != std::string::npos);
    const std::set<ArmoryVerb> verbs = probe.ClickEach([] { return false; });
    CHECK_FALSE(verbs.contains(ArmoryVerb::kLogRefresh));
    CHECK_FALSE(verbs.contains(ArmoryVerb::kLogOlder));
  }
  SECTION("sans lignes plus anciennes, pas de bouton") {
    probe.journal.more = false;
    const std::set<ArmoryVerb> verbs = probe.ClickEach([] { return false; });
    CHECK(verbs.contains(ArmoryVerb::kLogRefresh));
    CHECK_FALSE(verbs.contains(ArmoryVerb::kLogOlder));
  }
  SECTION("lu et vide, il le dit") {
    probe.journal.lines.clear();
    CHECK(probe.LoggedFrame().find("Le journal est vide.") != std::string::npos);
  }
}

TEST_CASE("Armurerie, journal : sans organisation servie, pas d'onglet", "[ui][armory][journal]") {
  JournalProbe probe(false);
  CHECK(probe.state.tab != ArmoryTab::kJournal);
}
