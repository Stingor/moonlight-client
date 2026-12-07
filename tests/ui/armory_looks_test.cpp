// LA COLLECTION DE LOOKS, quatrième onglet de l'armurerie, dessinée hors jeu
// sur des vues d'essai.
//
// Ce qui se vérifie sans écran : le bilan et les paliers ; l'onglet caché tant
// que la vue ne porte pas la collection ; à 3 500 looks, la recherche, les
// filtres et leurs comptes, les trois tris ; seules les vignettes visibles se
// posent, et seuls les looks à sprite se relèvent ; la silhouette d'un look
// manquant, pantin ou icône ; l'infobulle et le menu, qui n'émettent que des
// intentions de consultation ; et en trois langues, aucun texte ne manque.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::FrenchAfter;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryLookOwnership;
using ro::ui::ArmoryLookSlot;
using ro::ui::ArmoryLookSort;
using ro::ui::ArmoryLooksView;
using ro::ui::ArmoryLookTierView;
using ro::ui::ArmoryLookView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kFullCatalog = 3500;
constexpr int kSmallCatalog = 60;
constexpr int kPieceCount = 14;
// Les objets de costume commencent ici ; les icônes ont leurs propres
// textures, au-delà.
constexpr std::uint32_t kFirstItem = 19'000;
constexpr std::uint32_t kIconTextureBase = 1U << 20U;
// Un look sur trois est acquis, un sur dix est une cape, un sur vingt-cinq n'a
// pas de sprite (le deuxième d'abord), un pantin sur deux est peint.
constexpr int kAcquiredEvery = 3;
constexpr int kGarmentEvery = 10;
constexpr int kBareEvery = 25;
constexpr int kBareRemainder = 1;
constexpr int kPaintedEvery = 2;
// Les paliers du serveur, dans le désordre où il pourrait les envoyer.
constexpr std::array<int, 10> kThresholds = {250, 1, 2500, 25, 1000, 10, 100, 2000, 50, 500};
constexpr float kVignetteWidth = 96.0F;
constexpr float kVignetteHeight = 128.0F;
constexpr float kIconPixels = 24.0F;
// Le pas d'un balayage qui cherche une vignette, plus court qu'une vignette.
constexpr float kTileStepPixels = 17.0F;
// Les comptes attendus de la collection de 3 500.
constexpr int kFullAcquired = 1167;
constexpr int kFullMissing = kFullCatalog - kFullAcquired;
constexpr int kGarments = 350;
constexpr int kGarmentsAcquired = 117;
constexpr int kHeads = kFullCatalog - kGarments;
constexpr int kHeadsAcquired = kFullAcquired - kGarmentsAcquired;
constexpr int kTiersReached = 8;
constexpr int kNextThreshold = 2000;
// Le look cherché par son nom.
constexpr int kSearchedRank = 123;
// Les rangs de la première rangée : acquis peint, sans sprite, manquant peint.
constexpr int kAcquiredRank = 0;
constexpr int kBareRank = 1;
constexpr int kMissingRank = 2;

[[nodiscard]] std::uint32_t ItemOf(int rank) {
  return kFirstItem + static_cast<std::uint32_t>(rank);
}

// UNE COLLECTION D'ESSAI. ⚠ NI COPIABLE NI DÉPLAÇABLE : la vue pointe dans ses
// propres textes.
//
// Le look de rang `i` est représenté par l'objet `kFirstItem + i` et s'appelle
// « Look 0i » sur quatre chiffres — aucun nom ne se lit dans un autre. Il est
// une cape une fois sur dix, acquis une fois sur trois ; une fois sur
// vingt-cinq il n'a pas de sprite et montre son icône ; sinon son pantin est
// peint une fois sur deux.
struct LookSample {
  explicit LookSample(int count) {
    names.reserve(static_cast<std::size_t>(count));
    for (int rank = 0; rank < count; ++rank) {
      std::array<char, 32> name = {};
      std::snprintf(name.data(), name.size(), "Look %04d", rank);
      names.emplace_back(name.data());
    }
    for (int rank = 0; rank < count; ++rank) {
      ArmoryLookView look;
      look.item_id = ItemOf(rank);
      look.name = names[static_cast<std::size_t>(rank)];
      look.slot = rank % kGarmentEvery == 0 ? ArmoryLookSlot::kGarment : ArmoryLookSlot::kHead;
      look.acquired = rank % kAcquiredEvery == 0;
      look.has_sprite = rank % kBareEvery != kBareRemainder;
      look.icon = ro::ui::SkinImage{.id = static_cast<ImTextureID>(kIconTextureBase + look.item_id),
                                    .width = kIconPixels,
                                    .height = kIconPixels};
      if (look.has_sprite && rank % kPaintedEvery == 0) {
        look.vignette = ro::ui::SkinImage{.id = static_cast<ImTextureID>(look.item_id),
                                          .width = kVignetteWidth,
                                          .height = kVignetteHeight};
      }
      looks.push_back(look);
    }
    tier_names.reserve(kThresholds.size());
    for (const int threshold : kThresholds) {
      std::array<char, 32> name = {};
      std::snprintf(name.data(), name.size(), "Palier %d", threshold);
      tier_names.emplace_back(name.data());
    }
    for (std::size_t rank = 0; rank < kThresholds.size(); ++rank) {
      tiers.push_back(ArmoryLookTierView{.threshold = kThresholds[rank],
                                         .name = tier_names[rank],
                                         .reward = rank % 2 == 0 ? "Un titre" : ""});
    }
    view.looks = looks;
    view.tiers = tiers;
    view.revision = 1;
  }
  LookSample(const LookSample&) = delete;
  LookSample& operator=(const LookSample&) = delete;
  LookSample(LookSample&&) = delete;
  LookSample& operator=(LookSample&&) = delete;
  ~LookSample() = default;

  std::vector<std::string> names;
  std::vector<std::string> tier_names;
  std::vector<ArmoryLookView> looks;
  std::vector<ArmoryLookTierView> tiers;
  ArmoryLooksView view;
};

// LA FENÊTRE SUR L'ONGLET LOOKS, et la souris qui cherche une vignette.
struct LooksProbe : ArmoryProbe {
  explicit LooksProbe(int count) : ArmoryProbe(kPieceCount, ArmoryTab::kLooks), collection(count) {
    sample.view.looks = &collection.view;
  }

  [[nodiscard]] static ImGuiWindow& Grid() {
    ImGuiWindow* found = nullptr;
    for (ImGuiWindow* window : GImGui->Windows) {
      if (window->ParentWindow != nullptr && window->WasActive &&
          std::string_view(window->Name).find("##grille_looks") != std::string_view::npos) {
        found = window;
      }
    }
    REQUIRE(found != nullptr);
    return *found;
  }

  // Balaie la grille jusqu'à survoler la vignette voulue ; la souris y reste.
  std::optional<ImVec2> FindTile(std::uint32_t item_id) {
    const ImRect inside = Grid().InnerClipRect;
    for (float y = inside.Min.y + 1.0F; y < inside.Max.y; y += kTileStepPixels) {
      for (float x = inside.Min.x + 1.0F; x < inside.Max.x; x += kTileStepPixels) {
        if (MoveTo(ImVec2(x, y)).hovered_look == item_id) {
          return ImVec2(x, y);
        }
      }
    }
    return std::nullopt;
  }

  // Promène la souris de haut en bas entre le haut de la fenêtre et la grille,
  // au milieu : elle passe sur les filtres et sur la barre des paliers.
  void SweepHeader() {
    const ImGuiWindow& window = Window();
    const float x = window.Pos.x + window.Size.x * 0.5F;
    const float bottom = Grid().Pos.y;
    for (float y = window.Pos.y; y < bottom; y += kSweepStepPixels) {
      static_cast<void>(MoveTo(ImVec2(x, y)));
    }
  }

  [[nodiscard]] const ArmoryLookView& OrderLook(std::size_t line) const {
    return collection.looks[static_cast<std::size_t>(state.looks.order[line])];
  }

  LookSample collection;
};

// LES COULEURS DES SOMMETS dessinés avec cette texture à la dernière image.
[[nodiscard]] std::vector<ImU32> TintsOf(std::uint32_t texture) {
  std::vector<ImU32> tints;
  const ImDrawData* const data = ImGui::GetDrawData();
  REQUIRE(data != nullptr);
  for (const ImDrawList* list : data->CmdLists) {
    for (const ImDrawCmd& command : list->CmdBuffer) {
      // ⚠ L'ATLAS DE LA POLICE n'a pas d'identifiant hors d'un vrai rendu : on
      // ne lit que les textures posées par identifiant.
      if (command.UserCallback != nullptr || command.TexRef._TexData != nullptr ||
          command.TexRef._TexID != static_cast<ImTextureID>(texture)) {
        continue;
      }
      for (unsigned element = 0; element < command.ElemCount; ++element) {
        const ImDrawIdx index = list->IdxBuffer[static_cast<int>(command.IdxOffset + element)];
        tints.push_back(list->VtxBuffer[static_cast<int>(command.VtxOffset + index)].col);
      }
    }
  }
  return tints;
}

[[nodiscard]] bool AllTinted(const std::vector<ImU32>& tints, ImU32 wanted) {
  return !tints.empty() &&
         std::ranges::all_of(tints, [wanted](ImU32 tint) { return tint == wanted; });
}

}  // namespace

TEST_CASE("Looks : un palier d'un seul look se dit au singulier", "[ui][armory][looks]") {
  const ro::ui::ArmoryLookTierView first{.threshold = 1, .name = "Novice"};
  const ro::ui::ArmoryLookTierView later{.threshold = 25, .name = "Amateur"};
  CHECK(ro::ui::ArmoryLookTierCountLabel(first) == "1 costume");
  CHECK(ro::ui::ArmoryLookTierCountLabel(later) == "25 costumes");
  CHECK(ro::ui::ArmoryLookNextTierLabel(first, 0) ==
        "Prochain palier : Novice, à 1 costume (encore 1)");
  CHECK(ro::ui::ArmoryLookNextTierLabel(later, 3) ==
        "Prochain palier : Amateur, à 25 costumes (encore 22)");
}

TEST_CASE("Looks : les colonnes de l'infobulle des paliers tiennent dans leur borne",
          "[ui][armory][looks]") {
  constexpr ro::ui::ArmoryTierColumns kNatural{.count = 90.0F, .name = 140.0F, .reward = 300.0F};
  constexpr float kGap = 8.0F;
  constexpr float kWide = 1000.0F;
  constexpr float kNarrow = 400.0F;
  constexpr float kTight = 260.0F;
  // Large : chaque colonne garde sa largeur.
  const ro::ui::ArmoryTierColumns wide = ro::ui::ArmoryTierColumnsWithin(kNatural, kGap, kWide);
  CHECK(wide.count == kNatural.count);
  CHECK(wide.name == kNatural.name);
  CHECK(wide.reward == kNatural.reward);
  // Étroite : la récompense prend le reste, et la ligne remplit la borne.
  const ro::ui::ArmoryTierColumns narrow = ro::ui::ArmoryTierColumnsWithin(kNatural, kGap, kNarrow);
  CHECK(narrow.count == kNatural.count);
  CHECK(narrow.count + narrow.name + narrow.reward + 2.0F * kGap == kNarrow);
  // Trop étroite : le nom et la récompense se partagent le reste, à parts
  // égales, et la ligne remplit encore la borne.
  const ro::ui::ArmoryTierColumns tight = ro::ui::ArmoryTierColumnsWithin(kNatural, kGap, kTight);
  const float shared = kTight - kNatural.count - 2.0F * kGap;
  CHECK(tight.name == shared * ro::ui::kArmoryTierColumnShare);
  CHECK(tight.reward == shared * ro::ui::kArmoryTierColumnShare);
  CHECK(tight.count + tight.name + tight.reward + 2.0F * kGap == kTight);
  // Un nom long et une récompense courte : la récompense garde sa largeur, le
  // nom prend le reste et passe à la ligne.
  constexpr ro::ui::ArmoryTierColumns kLongNamed{.count = 90.0F, .name = 400.0F, .reward = 50.0F};
  const ro::ui::ArmoryTierColumns long_named =
      ro::ui::ArmoryTierColumnsWithin(kLongNamed, kGap, kNarrow);
  CHECK(long_named.reward == kLongNamed.reward);
  CHECK(long_named.count + long_named.name + long_named.reward + 2.0F * kGap == kNarrow);
}

TEST_CASE("Looks : l'infobulle des paliers ne rogne rien, à aucune échelle ni taille d'écran",
          "[ui][armory][looks]") {
  constexpr std::string_view kLongName =
      "Le Grand Couturier de la garde-robe des mille et une nuits";
  constexpr std::string_view kLongReward =
      "500 points, et le titre « Mille visages de la haute couture moonlight »";
  constexpr ImU32 kReachedColor = IM_COL32(214, 170, 60, 255);
  // Les écrans de l'essai, et l'échelle la plus petite qu'on y essaie.
  struct Screen {
    ro::ui::Viewport viewport;
    float least_scale = 0.0F;
  };
  constexpr std::array<Screen, 2> kScreens = {
      Screen{.viewport = ro::test_support::kArmoryViewport,
             .least_scale = ro::ui::kSmallestInterfaceScale},
      Screen{.viewport = {.width_px = 1024.0F, .height_px = 768.0F}, .least_scale = 1.0F}};
  for (const Screen& screen : kScreens) {
    for (const float scale :
         {ro::ui::kSmallestInterfaceScale, 1.0F, 1.5F, ro::ui::kLargestInterfaceScale}) {
      if (scale < screen.least_scale) {
        continue;
      }
      INFO("écran " << screen.viewport.width_px << " ; échelle " << scale);
      LooksProbe probe(kFullCatalog);
      probe.viewport = screen.viewport;
      for (ArmoryLookTierView& tier : probe.collection.tiers) {
        tier.name = kLongName;
        tier.reward = kLongReward;
      }
      probe.ui.SetInterfaceScale(scale);
      probe.Settle();
      // La barre des paliers est au-dessus de la grille : la première bulle
      // haute d'une ligne par palier, en descendant, est la sienne. La souris
      // reste dans l'écran, même si la fenêtre en sort.
      const ImGuiWindow& window = ArmoryProbe::Window();
      const float right = std::min(window.Pos.x + window.Size.x, screen.viewport.width_px);
      const float bottom = std::min(window.Pos.y + window.Size.y, screen.viewport.height_px);
      const float x = (window.Pos.x + right) * 0.5F;
      const ImGuiWindow* tooltip = nullptr;
      for (float y = window.Pos.y; y < bottom && tooltip == nullptr; y += kSweepStepPixels) {
        static_cast<void>(probe.MoveTo(ImVec2(x, y)));
        const ImGuiWindow* shown = ImGui::FindWindowByName("##Tooltip_00");
        // La hauteur d'une ligne de la bulle, à son échelle à elle.
        if (shown != nullptr && shown->Active &&
            shown->ContentSize.y >= static_cast<float>(kThresholds.size()) * shown->FontRefSize) {
          tooltip = shown;
        }
      }
      REQUIRE(tooltip != nullptr);
      // RIEN N'EST ROGNÉ : ce que le texte occupe tient entre les marges.
      CAPTURE(tooltip->ContentSize.x, tooltip->Size.x, tooltip->WindowPadding.x);
      CHECK(tooltip->ContentSize.x + 2.0F * tooltip->WindowPadding.x <= tooltip->Size.x + 1.0F);
      CHECK(tooltip->Size.x <= ImGui::GetIO().DisplaySize.x);
      // Le palier atteint garde sa couleur.
      const bool reached_drawn =
          std::ranges::any_of(tooltip->DrawList->VtxBuffer,
                              [](const ImDrawVert& vertex) { return vertex.col == kReachedColor; });
      CHECK(reached_drawn);
    }
  }
}

TEST_CASE("Looks : le jargon du jeu reste en anglais, comme dans l'Inventory",
          "[ui][armory][looks]") {
  // Les places d'un set où se posent les trois étages de la tête.
  constexpr std::uint8_t kHeadBotPlace = 0;
  constexpr std::uint8_t kHeadTopPlace = 8;
  constexpr std::uint8_t kHeadMidPlace = 9;
  CHECK(std::string_view(ro::ui::ArmoryLookSlotLabel(ArmoryLookSlot::kHead)) == "Headgear");
  CHECK(std::string_view(ro::ui::ArmoryLookSlotFilterLabel(ArmoryLookSlot::kHead)) == "Headgears");
  CHECK(std::string_view(ro::ui::ArmoryPlaceLabel(kHeadTopPlace)) == "Head top");
  CHECK(std::string_view(ro::ui::ArmoryPlaceLabel(kHeadMidPlace)) == "Head mid");
  CHECK(std::string_view(ro::ui::ArmoryPlaceLabel(kHeadBotPlace)) == "Head bot");
}

TEST_CASE("Looks : le bilan, les paliers et la recherche", "[ui][armory][looks]") {
  const LookSample sample(kFullCatalog);
  const ro::ui::ArmoryLookTally tally = ro::ui::TallyArmoryLooks(sample.looks);
  CHECK(tally.total == kFullCatalog);
  CHECK(tally.acquired == kFullAcquired);
  CHECK(tally.slot_total == std::array<int, 2>{kHeads, kGarments});
  CHECK(tally.slot_acquired == std::array<int, 2>{kHeadsAcquired, kGarmentsAcquired});

  // Des paliers dans le désordre : les atteints se comptent, le prochain est
  // le plus bas des autres.
  const ro::ui::ArmoryLookTierProgress now =
      ro::ui::ArmoryLookTierProgressOf(sample.tiers, kFullAcquired);
  CHECK(now.reached == kTiersReached);
  REQUIRE(now.next != nullptr);
  CHECK(now.next->threshold == kNextThreshold);
  const ro::ui::ArmoryLookTierProgress none = ro::ui::ArmoryLookTierProgressOf(sample.tiers, 0);
  CHECK(none.reached == 0);
  REQUIRE(none.next != nullptr);
  CHECK(none.next->threshold == 1);
  // Un palier pile atteint compte.
  CHECK(ro::ui::ArmoryLookTierProgressOf(sample.tiers, 1).reached == 1);
  const ro::ui::ArmoryLookTierProgress all =
      ro::ui::ArmoryLookTierProgressOf(sample.tiers, kFullCatalog);
  CHECK(all.reached == static_cast<int>(kThresholds.size()));
  CHECK(all.next == nullptr);
  CHECK(ro::ui::ArmoryLookTierProgressOf({}, kFullAcquired).next == nullptr);

  const ArmoryLookView& searched = sample.looks[kSearchedRank];
  CHECK(ro::ui::ArmoryLookMatches(searched, "look 0123"));
  CHECK(ro::ui::ArmoryLookMatches(searched, ""));
  CHECK_FALSE(ro::ui::ArmoryLookMatches(searched, "Look 0124"));
}

TEST_CASE("Looks : l'onglet ne se montre que si la vue porte la collection",
          "[ui][armory][looks]") {
  ArmoryProbe bare(kPieceCount, ArmoryTab::kLooks);
  bare.Settle();
  CHECK(bare.state.tab != ArmoryTab::kLooks);
  CHECK_FALSE(bare.state.looks.tab_drawn);
  CHECK(bare.state.looks.vignettes_drawn.empty());

  LooksProbe probe(kSmallCatalog);
  probe.Settle();
  CHECK(probe.state.tab == ArmoryTab::kLooks);
  CHECK(probe.state.looks.tab_drawn);
  CHECK_FALSE(probe.state.looks.vignettes_drawn.empty());

  // La collection retirée de la vue : l'onglet disparaît, et le relevé le dit
  // pour que les pantins se libèrent.
  probe.sample.view.looks = nullptr;
  probe.Settle();
  CHECK(probe.state.tab != ArmoryTab::kLooks);
  CHECK_FALSE(probe.state.looks.tab_drawn);
  CHECK(probe.state.looks.vignettes_drawn.empty());

  // Revenue, puis la fenêtre fermée : rien ne se dessine.
  probe.sample.view.looks = &probe.collection.view;
  probe.state.tab_request = ArmoryTab::kLooks;
  probe.Settle();
  REQUIRE(probe.state.looks.tab_drawn);
  probe.state.open = false;
  static_cast<void>(probe.Frame());
  CHECK_FALSE(probe.state.looks.tab_drawn);
  CHECK(probe.state.looks.vignettes_drawn.empty());
}

TEST_CASE("Looks : à 3 500 looks, la recherche, les filtres, leurs comptes et les tris",
          "[ui][armory][looks]") {
  LooksProbe probe(kFullCatalog);
  probe.Settle();
  ro::ui::ArmoryLooksState& looks = probe.state.looks;
  REQUIRE(looks.order.size() == static_cast<std::size_t>(kFullCatalog));
  CHECK(looks.ownership_counts == std::array<int, 3>{kFullCatalog, kFullAcquired, kFullMissing});
  CHECK(looks.slot_total == std::array<int, 2>{kHeads, kGarments});
  CHECK(looks.slot_acquired == std::array<int, 2>{kHeadsAcquired, kGarmentsAcquired});
  // Par nom, d'usine.
  for (std::size_t line = 1; line < looks.order.size(); ++line) {
    CHECK(probe.OrderLook(line - 1).name < probe.OrderLook(line).name);
  }

  SECTION("Les manquants, puis les capes seules") {
    looks.ownership = ArmoryLookOwnership::kMissing;
    probe.Settle();
    CHECK(looks.order.size() == static_cast<std::size_t>(kFullMissing));
    CHECK(std::ranges::none_of(looks.order, [&probe](int rank) {
      return probe.collection.looks[static_cast<std::size_t>(rank)].acquired;
    }));
    // Les comptes d'acquisition ne regardent pas leur propre filtre.
    CHECK(looks.ownership_counts == std::array<int, 3>{kFullCatalog, kFullAcquired, kFullMissing});

    looks.slot = ArmoryLookSlot::kGarment;
    probe.Settle();
    CHECK(looks.order.size() == static_cast<std::size_t>(kGarments - kGarmentsAcquired));
    CHECK(looks.ownership_counts ==
          std::array<int, 3>{kGarments, kGarmentsAcquired, kGarments - kGarmentsAcquired});
    // Ceux des emplacements ne regardent pas l'emplacement choisi.
    CHECK(looks.slot_total == std::array<int, 2>{kHeads, kGarments});
    for (std::size_t line = 0; line < looks.order.size(); ++line) {
      CHECK(probe.OrderLook(line).slot == ArmoryLookSlot::kGarment);
    }
  }

  SECTION("La recherche commune aux onglets") {
    probe.Search("look 0123");
    REQUIRE(looks.order.size() == 1);
    CHECK(probe.OrderLook(0).item_id == ItemOf(kSearchedRank));
    CHECK(looks.slot_total == std::array<int, 2>{1, 0});
    // Le bilan et les paliers, eux, ne regardent pas la recherche.
    CHECK(looks.tally.acquired == kFullAcquired);
    CHECK(looks.tally.total == kFullCatalog);
    probe.Search("introuvable");
    CHECK(looks.order.empty());
    CHECK(looks.vignettes_drawn.empty());
  }

  SECTION("Les coiffes, puis les capes") {
    looks.sort = ArmoryLookSort::kSlot;
    probe.Settle();
    for (std::size_t line = 0; line < looks.order.size(); ++line) {
      CHECK(probe.OrderLook(line).slot == (line < static_cast<std::size_t>(kHeads)
                                               ? ArmoryLookSlot::kHead
                                               : ArmoryLookSlot::kGarment));
      if (line > 0 && probe.OrderLook(line - 1).slot == probe.OrderLook(line).slot) {
        CHECK(probe.OrderLook(line - 1).name < probe.OrderLook(line).name);
      }
    }
  }

  SECTION("Les acquis d'abord") {
    looks.sort = ArmoryLookSort::kAcquiredFirst;
    probe.Settle();
    for (std::size_t line = 0; line < looks.order.size(); ++line) {
      CHECK(probe.OrderLook(line).acquired == (line < static_cast<std::size_t>(kFullAcquired)));
      if (line > 0 && probe.OrderLook(line - 1).acquired == probe.OrderLook(line).acquired) {
        CHECK(probe.OrderLook(line - 1).name < probe.OrderLook(line).name);
      }
    }
  }
}

TEST_CASE("Looks : à 3 500 looks, seules les vignettes visibles se posent", "[ui][armory][looks]") {
  LooksProbe small(kSmallCatalog);
  small.Settle();
  const int small_vertices = ImGui::GetDrawData()->TotalVtxCount;
  LooksProbe full(kFullCatalog);
  full.Settle();
  const int full_vertices = ImGui::GetDrawData()->TotalVtxCount;
  const std::vector<std::uint32_t>& drawn = full.state.looks.vignettes_drawn;
  REQUIRE_FALSE(drawn.empty());
  CHECK(drawn.size() < static_cast<std::size_t>(kSmallCatalog));
  // Soixante fois plus de looks, et pas même deux fois plus de dessin.
  CHECK(full_vertices < 2 * small_vertices);
  // Ce sont les premiers looks à sprite de l'ordre, dans l'ordre : un look sans
  // sprite n'a pas de pantin à peindre.
  std::vector<std::uint32_t> expected;
  for (std::size_t line = 0; expected.size() < drawn.size(); ++line) {
    if (full.OrderLook(line).has_sprite) {
      expected.push_back(full.OrderLook(line).item_id);
    }
  }
  CHECK(drawn == expected);
  CHECK(std::ranges::find(drawn, ItemOf(kBareRank)) == drawn.end());

  // La grille défilée jusqu'au bout : la dernière se pose, la première non.
  ImGui::SetScrollY(&LooksProbe::Grid(), LooksProbe::Grid().ScrollMax.y);
  full.Settle();
  CHECK(std::ranges::find(drawn, full.OrderLook(kFullCatalog - 1).item_id) != drawn.end());
  CHECK(std::ranges::find(drawn, full.OrderLook(0).item_id) == drawn.end());
  CHECK(drawn.size() < static_cast<std::size_t>(kSmallCatalog));
}

TEST_CASE("Looks : un look manquant se montre en silhouette, pantin ou icône",
          "[ui][armory][looks]") {
  LooksProbe probe(kSmallCatalog);
  probe.Settle();
  // Acquis : le pantin tel quel.
  CHECK(AllTinted(TintsOf(ItemOf(kAcquiredRank)), IM_COL32_WHITE));
  // Manquant : le même pantin, au teint de la silhouette.
  CHECK(AllTinted(TintsOf(ItemOf(kMissingRank)), ro::ui::kArmoryLookSilhouetteTint));
  // Sans sprite et manquant : l'icône, assombrie de même ; aucun pantin.
  CHECK(
      AllTinted(TintsOf(kIconTextureBase + ItemOf(kBareRank)), ro::ui::kArmoryLookSilhouetteTint));
  CHECK(TintsOf(kIconTextureBase + ItemOf(kMissingRank)).empty());
  // Le teint ne garde aucune couleur : la forme seule, assombrie.
  CHECK((ro::ui::kArmoryLookSilhouetteTint & 0x00FFFFFFU) == 0U);

  // Acquis à leur tour : pantin et icône reprennent leurs couleurs.
  probe.collection.looks[kMissingRank].acquired = true;
  probe.collection.looks[kBareRank].acquired = true;
  ++probe.collection.view.revision;
  probe.Settle();
  CHECK(AllTinted(TintsOf(ItemOf(kMissingRank)), IM_COL32_WHITE));
  CHECK(AllTinted(TintsOf(kIconTextureBase + ItemOf(kBareRank)), IM_COL32_WHITE));
}

TEST_CASE("Looks : l'infobulle et le menu ne font que consulter", "[ui][armory][looks]") {
  LooksProbe probe(kSmallCatalog);
  probe.Settle();
  const std::uint32_t target = ItemOf(kAcquiredRank);
  REQUIRE(probe.FindTile(target).has_value());
  // Un clic sur la vignette ne demande rien.
  const ArmoryWindowAction clicked = probe.Click();
  CHECK(clicked.verb == ArmoryVerb::kNothing);
  CHECK(clicked.hovered_look == target);

  // Le clic droit ouvre son menu, qui tient la vignette.
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  // Un menu tout juste ouvert se mesure à l'image suivante.
  static_cast<void>(probe.Frame());
  CHECK(probe.state.looks.held_look == target);
  REQUIRE_FALSE(GImGui->OpenPopupStack.empty());
  const ImGuiWindow* const menu = GImGui->OpenPopupStack.back().Window;
  REQUIRE(menu != nullptr);
  // « Décrire » se cherche par le bas : « Voir la pièce », sous elle, est
  // grisée pour un look dont aucune pièce n'est dans l'armurerie.
  std::optional<ArmoryWindowAction> described;
  const float x = menu->Pos.x + menu->Size.x * 0.5F;
  for (float y = menu->Pos.y + menu->Size.y - 1.0F; y > menu->Pos.y; y -= kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(x, y)));
    // UNE ENTRÉE DE MENU RÉPOND AU RELÂCHER, sans verbe : les deux images se
    // lisent, `Merged` ne garderait que celle de l'appui.
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    const ArmoryWindowAction pressed = probe.Frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    const ArmoryWindowAction released = probe.Frame();
    CHECK(pressed.verb == ArmoryVerb::kNothing);
    CHECK(released.verb == ArmoryVerb::kNothing);
    if (released.describe_id != 0 || pressed.describe_id != 0) {
      described = released.describe_id != 0 ? released : pressed;
      break;
    }
  }
  REQUIRE(described.has_value());
  CHECK(described->describe_id == target);
}

TEST_CASE("Looks : « Voir la pièce » ouvre l'onglet Pièces sur son nom", "[ui][armory][looks]") {
  constexpr std::string_view kPieceName = "Costume Chapeau";
  LooksProbe probe(kSmallCatalog);
  ArmoryLookView& look = probe.collection.looks[static_cast<std::size_t>(kAcquiredRank)];
  look.piece_where = ro::ui::ArmoryLookPieceWhere::kStored;
  look.piece_name = kPieceName;
  // LE FILTRE DE FAMILLE QUI CACHERAIT LE COSTUME : une autre famille, ou
  // « Équipements », qui les cache tous.
  SECTION("sous une autre famille") { probe.state.family = ro::ui::ArmoryFamily::kWeapon; }
  SECTION("sous « Équipements »") { probe.state.equipment_only = true; }
  probe.state.wearable_only = true;
  probe.Settle();
  REQUIRE(probe.FindTile(look.item_id).has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  static_cast<void>(probe.Frame());
  REQUIRE_FALSE(GImGui->OpenPopupStack.empty());
  const ImGuiWindow* const menu = GImGui->OpenPopupStack.back().Window;
  REQUIRE(menu != nullptr);
  // Sa dernière entrée : on la cherche par le bas.
  const float x = menu->Pos.x + menu->Size.x * 0.5F;
  for (float y = menu->Pos.y + menu->Size.y - 1.0F;
       y > menu->Pos.y && !probe.state.tab_request.has_value(); y -= kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(x, y)));
    static_cast<void>(probe.Click());
  }
  REQUIRE(probe.state.tab_request == ArmoryTab::kPieces);
  CHECK(std::string_view(probe.state.search) == kPieceName);
  CHECK_FALSE(probe.state.family.has_value());
  CHECK_FALSE(probe.state.equipment_only);
  CHECK_FALSE(probe.state.wearable_only);
}

TEST_CASE("Looks : l'infobulle d'un costume replie ses lignes, sans rien rogner",
          "[ui][armory][looks]") {
  LooksProbe probe(kSmallCatalog);
  ArmoryLookView& look = probe.collection.looks[static_cast<std::size_t>(kAcquiredRank)];
  look.piece_where = ro::ui::ArmoryLookPieceWhere::kStored;
  look.piece_name = "Costume Chapeau";
  probe.Settle();
  REQUIRE(probe.FindTile(look.item_id).has_value());
  static_cast<void>(probe.Frame());
  const ImGuiWindow* tooltip = nullptr;
  for (const ImGuiWindow* window : GImGui->Windows) {
    if ((window->Flags & ImGuiWindowFlags_Tooltip) != 0 && window->Active) {
      tooltip = window;
    }
  }
  REQUIRE(tooltip != nullptr);
  // Ce que le texte demande tient dans ce que la bulle montre.
  CHECK(tooltip->ContentSizeIdeal.x + 2.0F * tooltip->WindowPadding.x <= tooltip->Size.x + 1.0F);
}

TEST_CASE("Looks : « Ranger tous les costumes » range les costumes de l'Inventory",
          "[ui][armory][looks]") {
  const std::vector<std::uint16_t> costume_slots = {4, 9, 12};
  LooksProbe probe(kSmallCatalog);
  probe.sample.view.organize = true;
  probe.sample.view.unworn_costume_slots = costume_slots;
  // Balaie la ligne des filtres, de gauche à droite : le bouton précède le tri.
  const auto sweep = [&probe] {
    probe.Settle();
    const ImGuiWindow& window = ArmoryProbe::Window();
    const float bottom = LooksProbe::Grid().Pos.y;
    for (float y = window.Pos.y; y < bottom; y += kSweepStepPixels) {
      for (float x = window.Pos.x + 1.0F; x < window.Pos.x + window.Size.x; x += kTileStepPixels) {
        static_cast<void>(probe.MoveTo(ImVec2(x, y)));
        if (const ro::ui::ArmoryWindowAction action = probe.Click();
            action.verb == ro::ui::ArmoryVerb::kDepositMany) {
          return action;
        }
      }
    }
    return ro::ui::ArmoryWindowAction{};
  };
  SECTION("le dépôt groupé de leurs places") {
    const ro::ui::ArmoryWindowAction action = sweep();
    REQUIRE(action.verb == ro::ui::ArmoryVerb::kDepositMany);
    CHECK(std::ranges::equal(action.entries, costume_slots));
  }
  SECTION("grisé sans costume à ranger") {
    probe.sample.view.unworn_costume_slots = {};
    CHECK(sweep().verb == ro::ui::ArmoryVerb::kNothing);
  }
  SECTION("grisé sans le geste groupé du serveur") {
    probe.sample.view.organize = false;
    CHECK(sweep().verb == ro::ui::ArmoryVerb::kNothing);
  }
}

TEST_CASE("Looks : la collection en trois langues, sans texte manquant", "[ui][armory][looks]") {
  const FrenchAfter french_after;
  const std::filesystem::path folder =
      std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "lang";
  REQUIRE(std::filesystem::exists(folder / "en.txt"));
  for (const char* const code : {"fr", "en", "es"}) {
    CAPTURE(code);
    if (std::string_view(code) == "fr") {
      ro::core::UseFrench();
    } else {
      REQUIRE(ro::core::LoadLanguage(folder / (std::string(code) + ".txt"), code).has_value());
    }
    LooksProbe probe(kFullCatalog);
    probe.Settle();
    // Les infobulles d'un acquis, d'un manquant, d'un look sans sprite, d'une
    // cape, et celle des paliers ; puis le menu.
    for (const int rank : {kAcquiredRank, kMissingRank, kBareRank, kGarmentEvery}) {
      CAPTURE(rank);
      REQUIRE(probe.FindTile(ItemOf(rank)).has_value());
    }
    probe.SweepHeader();
    REQUIRE(probe.FindTile(ItemOf(kAcquiredRank)).has_value());
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    static_cast<void>(probe.Frame());
    // Chaque tri, chaque filtre.
    for (const ArmoryLookSort sort : {ArmoryLookSort::kSlot, ArmoryLookSort::kAcquiredFirst}) {
      probe.state.looks.sort = sort;
      probe.Settle();
    }
    probe.state.looks.ownership = ArmoryLookOwnership::kAcquired;
    probe.state.looks.slot = ArmoryLookSlot::kGarment;
    probe.Settle();
    // Tous les paliers atteints, puis aucun palier.
    const std::array<ArmoryLookTierView, 2> reached = {probe.collection.tiers[1],
                                                       probe.collection.tiers[5]};
    probe.collection.view.tiers = reached;
    probe.Settle();
    probe.SweepHeader();
    probe.collection.view.tiers = {};
    probe.Settle();
    // Sans réponse à la recherche, puis un catalogue qui arrive, puis vide.
    probe.Search("introuvable");
    LooksProbe empty(0);
    empty.collection.view.loading = true;
    empty.Settle();
    empty.collection.view.loading = false;
    empty.Settle();
    const std::vector<std::string> missing = ro::core::MissingTexts();
    for (const std::string& text : missing) {
      UNSCOPED_INFO(text);
    }
    CHECK(missing.empty());
  }
}
