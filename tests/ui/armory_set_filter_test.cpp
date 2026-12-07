// LA CASE « PORTABLES PAR… » DE LA GRILLE DES SETS, dessinée hors jeu.
//
// Ce qui se vérifie : cochée d'usine, elle écarte les sets d'un autre job et
// compte ceux qu'elle cache ; un clic sur elle les rend tous ; la recherche
// s'y ajoute, et ce que la case seule cache se compte encore.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;

namespace {

constexpr int kSmallSample = 14;
// « Set 4 » est fait pour le « Paladin » : un set sur quatre de l'échantillon.
constexpr std::string_view kOtherJobSetName = "Set 4";
constexpr std::uint16_t kOtherJobSet = 4;
// La bande au-dessus de la grille où se pose la case, et le pas d'un balayage.
constexpr float kBoxBandPixels = 40.0F;
constexpr float kClickStepPixels = 8.0F;

struct FilterProbe : ArmoryProbe {
  FilterProbe() : ArmoryProbe(kSmallSample, ArmoryTab::kSets) {
    // LE JOB DE L'ÉCHANTILLON : ses sets du « Paladin » ne sont pas du job.
    for (std::size_t rank = 0; rank < sample.sets.size(); ++rank) {
      sample.sets[rank].job_here = sample.owned_sets[rank].job != ro::test_support::kSampleOtherJob;
    }
  }

  [[nodiscard]] std::vector<std::uint16_t> Shown() const {
    std::vector<std::uint16_t> shown;
    for (const int rank : state.set_order) {
      shown.push_back(sample.sets[static_cast<std::size_t>(rank)].set_no);
    }
    return shown;
  }

  [[nodiscard]] int OtherJobCount() const {
    int count = 0;
    for (const ArmorySetView& set : sample.sets) {
      count += set.job_here ? 0 : 1;
    }
    return count;
  }

  // CLIQUE LA CASE : la bande juste au-dessus de la grille, balayée de bas en
  // haut jusqu'à ce qu'un clic la renverse. Plus haut viennent la recherche et
  // les onglets, qu'un clic changerait.
  bool ClickBox() {
    const ImGuiWindow* grid = nullptr;
    for (const ImGuiWindow* window : GImGui->Windows) {
      if (window->ParentWindow != nullptr && window->WasActive &&
          std::string_view(window->Name).find("##grille") != std::string_view::npos) {
        grid = window;
      }
    }
    REQUIRE(grid != nullptr);
    const bool before = state.sets_wearable_only;
    const float bottom = grid->Pos.y;
    const float left = grid->Pos.x;
    const float right = grid->Pos.x + grid->Size.x;
    for (float y = bottom - 1.0F; y > bottom - kBoxBandPixels; y -= kSweepStepPixels) {
      for (float x = left; x < right; x += kClickStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        if (GImGui->HoveredId == 0) {
          continue;
        }
        static_cast<void>(Click());
        if (state.sets_wearable_only != before) {
          Settle();
          return true;
        }
      }
    }
    return false;
  }
};

}  // namespace

TEST_CASE("Armurerie : la grille ne montre d'abord que les sets du job", "[ui][armory]") {
  FilterProbe probe;
  REQUIRE(probe.state.sets_wearable_only);
  probe.Settle();
  const int other_jobs = probe.OtherJobCount();
  REQUIRE(other_jobs > 0);
  CHECK(probe.state.set_order.size() ==
        probe.sample.sets.size() - static_cast<std::size_t>(other_jobs));
  CHECK(probe.state.set_order_hidden == other_jobs);
  for (const std::uint16_t set_no : probe.Shown()) {
    CHECK(probe.sample.sets[set_no - 1U].job_here);
  }

  SECTION("un clic sur la case les rend tous") {
    REQUIRE(probe.ClickBox());
    CHECK_FALSE(probe.state.sets_wearable_only);
    CHECK(probe.state.set_order.size() == probe.sample.sets.size());
    CHECK(probe.state.set_order_hidden == 0);
  }
  SECTION("un autre job refait la grille, la révision des pièces telle quelle") {
    // UN COSTUME ENFILÉ : aucun job ne se lit, et tous les sets en sont.
    for (ArmorySetView& set : probe.sample.sets) {
      set.job_here = true;
    }
    ++probe.sample.view.sets_revision;
    probe.Settle();
    CHECK(probe.state.set_order.size() == probe.sample.sets.size());
    CHECK(probe.state.set_order_hidden == 0);
  }
  SECTION("la recherche s'y ajoute, et la case compte ce qu'elle seule cache") {
    probe.Search(kOtherJobSetName);
    CHECK(probe.state.set_order.empty());
    CHECK(probe.state.set_order_hidden == 1);
    probe.state.sets_wearable_only = false;
    probe.Settle();
    REQUIRE(probe.state.set_order.size() == 1);
    CHECK(probe.Shown().front() == kOtherJobSet);
  }
}
