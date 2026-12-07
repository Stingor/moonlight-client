// LES SETS DE L'ARMURERIE, dessinés hors jeu sur des vues d'essai.
//
// Ce qui se vérifie sans écran : le nom d'un set rogné au caractère ; le bilan
// d'un set, son geste et son résumé ; la grille qui s'ouvre la première, triée,
// filtrée par la recherche ; le bouton de chaque carte ; la carte qui crée un
// set et son plafond ; la fiche, ses gestes, son renommage, sa suppression
// confirmée, ses étages ; une pièce glissée sur une place, jusque depuis
// l'onglet Pièces ; une pièce ôtée ; à 60 sets et 3 000 pièces, seules les
// cartes visibles se posent ; et en trois langues, aucun texte ne manque.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::FrenchAfter;
using ro::test_support::kArmoryViewport;
using ro::test_support::kDragTravelPixels;
using ro::test_support::kEdgeInsetPixels;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetGesture;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr int kFullSample = 3000;
constexpr int kFullSets = 60;
// DES SETS DONT LE NOM NE SE LIT DANS AUCUN AUTRE : « Set 1 » est dans « Set 12 ».
// Le premier tient une arme à deux mains et une pièce portée ; le quatrième est
// fait pour un autre job ; le cinquième est un set Costume.
constexpr std::uint16_t kFirstSet = 1;
constexpr std::uint16_t kPlainSet = 3;
constexpr const char* kPlainSetName = "Set 3";
constexpr std::uint16_t kOtherJobSet = 4;
constexpr const char* kOtherJobSetName = "Set 4";
constexpr std::uint16_t kCostumeSet = 5;
constexpr const char* kCostumeSetName = "Set 5";
constexpr std::uint16_t kSecondSet = 2;
// Les pièces de la petite armurerie qu'on glisse : l'arme rangée à deux mains,
// et le costume.
constexpr std::uint32_t kTwoHandedPiece = 2;
constexpr std::uint32_t kCostumePiece = 8;
// Les places de l'étage Costume : trois coiffes et la cape.
constexpr std::size_t kCostumePlaceCount = 4;
// Le pas horizontal d'un balayage qui clique.
constexpr float kClickStepPixels = 12.0F;
constexpr float kDropStepPixels = 20.0F;
// Les images qu'une pièce traînée passe sur un onglet pour l'ouvrir : plus
// de sept dixièmes de seconde.
constexpr int kTabHoldFrames = 50;

struct SetsProbe : ArmoryProbe {
  explicit SetsProbe(int piece_count = kSmallSample,
                     int set_count = ro::test_support::kSampleSetCount)
      : ArmoryProbe(piece_count, ArmoryTab::kSets, set_count) {}

  // La fenêtre enfant de l'onglet Sets : `##grille` ou `##fiche`.
  [[nodiscard]] static const ImGuiWindow& Child(std::string_view name) {
    const ImGuiWindow* found = nullptr;
    for (const ImGuiWindow* window : GImGui->Windows) {
      if (window->ParentWindow != nullptr && window->WasActive &&
          std::string_view(window->Name).find(name) != std::string_view::npos) {
        found = window;
      }
    }
    REQUIRE(found != nullptr);
    return *found;
  }

  // PROMÈNE LA SOURIS sur le rectangle, ligne par ligne, et clique chaque objet
  // qu'elle survole pour la première fois, jusqu'à ce que `done` soit vrai.
  // `after_miss` se joue après chaque clic qui ne l'a pas rendu vrai.
  std::optional<ArmoryWindowAction> ClickEach(
      const std::function<bool(const ArmoryWindowAction&)>& done, ImVec2 least, ImVec2 most,
      const std::function<void()>& after_miss = {}) {
    std::vector<ImGuiID> clicked;
    for (float y = least.y; y < most.y; y += kSweepStepPixels) {
      for (float x = least.x; x < most.x; x += kClickStepPixels) {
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
        // Le sélecteur qu'ouvre un clic sur une place couvrirait le balayage.
        if (std::exchange(state.picker.place, std::nullopt).has_value()) {
          static_cast<void>(Frame());
        }
        if (after_miss) {
          after_miss();
        }
      }
    }
    return std::nullopt;
  }

  std::optional<ArmoryWindowAction> ClickVerb(ArmoryVerb wanted, const ImGuiWindow& area,
                                              const std::function<void()>& after_miss = {}) {
    return ClickEach([wanted](const ArmoryWindowAction& action) { return action.verb == wanted; },
                     Inside(area).first, Inside(area).second, after_miss);
  }

  // Le rectangle d'une fenêtre, sans ses bords.
  [[nodiscard]] static std::pair<ImVec2, ImVec2> Inside(const ImGuiWindow& window) {
    return {ImVec2(window.Pos.x + kEdgeInsetPixels, window.Pos.y + 2.0F),
            ImVec2(window.Pos.x + window.Size.x - kEdgeInsetPixels,
                   window.Pos.y + window.Size.y - 2.0F)};
  }

  // Ouvre la fiche d'un set, comme un clic sur sa carte, et la laisse se poser.
  void Open(std::uint16_t set_no) {
    state.open_set = set_no;
    state.sheet_layer = sample.sets[set_no - 1U].kind;
    Settle();
  }
};

// UNE SOURCE DE PIÈCE, comme une ligne de l'onglet Pièces, dans une fenêtre à
// part.
struct PieceSource {
  ImVec2 at{0.0F, 0.0F};
  ro::ui::ArmoryPieceDrag carried;

  void Draw() {
    ImGui::SetNextWindowPos(ImVec2(kArmoryViewport.width_px - 200.0F, 40.0F));
    ImGui::Begin("pieces_d_essai", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Button("piece");
    at = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5F,
                (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5F);
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(ro::ui::kArmoryPieceDragPayload, &carried, sizeof(carried));
      ImGui::TextUnformatted("piece");
      ImGui::EndDragDropSource();
    }
    ImGui::End();
  }
};

// La souris, pièce en main, balaie la fiche : rend les cibles distinctes qui
// l'ont acceptée, et laisse la souris sur la dernière.
[[nodiscard]] std::vector<ImGuiID> SweepTargets(ArmoryProbe& probe) {
  const ImGuiWindow& sheet = SetsProbe::Child("##fiche");
  const auto [least, most] = SetsProbe::Inside(sheet);
  std::vector<ImGuiID> accepted;
  std::optional<ImVec2> last;
  for (float y = least.y; y < most.y; y += kSweepStepPixels) {
    for (float x = least.x; x < most.x; x += kDropStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      const ImGuiID target = GImGui->DragDropAcceptIdCurr;
      if (target == 0) {
        continue;
      }
      last = ImVec2(x, y);
      if (std::ranges::find(accepted, target) == accepted.end()) {
        accepted.push_back(target);
      }
    }
  }
  if (last.has_value()) {
    static_cast<void>(probe.MoveTo(*last));
  }
  return accepted;
}

// Libère la main gauche d'un set général : l'arme à deux mains peut y venir.
void FreeLeftHand(ro::test_support::ArmorySample& sample, std::uint16_t set_no) {
  sample.owned_sets.at(set_no - 1U).places.at(ro::ui::kArmoryShieldPlace).piece_no.reset();
}

// Tire la pièce de la source, balaie la fiche, et la lâche sur la dernière
// place qui l'a acceptée. Rend l'intention et le compte des places qui
// l'acceptaient.
[[nodiscard]] std::pair<ArmoryWindowAction, std::size_t> DropOnSheet(SetsProbe& probe,
                                                                     PieceSource& source) {
  probe.also = [&source] { source.Draw(); };
  probe.Settle();
  ImGuiIO& io = ImGui::GetIO();
  static_cast<void>(probe.MoveTo(source.at));
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(source.at.x - kDragTravelPixels, source.at.y)));
  REQUIRE(ImGui::GetDragDropPayload() != nullptr);
  const std::vector<ImGuiID> accepted = SweepTargets(probe);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  const ArmoryWindowAction dropped = probe.Frame();
  probe.also = nullptr;
  return {dropped, accepted.size()};
}

// Le milieu de l'onglet d'ouverture de la barre de la fenêtre : le premier.
[[nodiscard]] std::optional<ImVec2> FirstTabCenter() {
  ImGuiContext& context = *GImGui;
  for (int rank = 0; rank < context.TabBars.GetMapSize(); ++rank) {
    const ImGuiTabBar* bar = context.TabBars.TryGetMapData(rank);
    if (bar == nullptr || bar->Tabs.Size < 2) {
      continue;
    }
    const ImGuiTabItem* first = &bar->Tabs[0];
    for (const ImGuiTabItem& tab : bar->Tabs) {
      if (tab.Offset < first->Offset) {
        first = &tab;
      }
    }
    return ImVec2(bar->BarRect.Min.x + first->Offset + first->Width * 0.5F,
                  (bar->BarRect.Min.y + bar->BarRect.Max.y) * 0.5F);
  }
  return std::nullopt;
}

// La recherche telle qu'un lecteur la ferait, sans la fonction essayée.
[[nodiscard]] bool SetMentions(const ro::test_support::ArmorySample& sample,
                               const ArmorySetView& set, std::string_view needle) {
  bool found = ro::core::AsciiContainsFolded(set.name, needle);
  for (const ArmorySetPlaceView& place : set.places) {
    if (!place.piece_no.has_value()) {
      continue;
    }
    const auto piece =
        std::ranges::find(sample.pieces, *place.piece_no, &ArmoryPieceView::piece_no);
    if (piece == sample.pieces.end()) {
      continue;
    }
    found = found || ro::core::AsciiContainsFolded(piece->name, needle);
    for (const std::string_view card : piece->cards) {
      found = found || ro::core::AsciiContainsFolded(card, needle);
    }
    for (const std::string_view option : piece->options) {
      found = found || ro::core::AsciiContainsFolded(option, needle);
    }
  }
  return found;
}

// Les places des pièces faites à la main, un bit au rang de chaque place.
constexpr std::uint16_t kWeaponPlace = 1U << 1U;
constexpr std::uint16_t kArmorPlace = 1U << 4U;
constexpr std::uint16_t kShieldPlace = 1U << 5U;
constexpr std::uint16_t kAccessoryPlaces = (1U << 3U) | (1U << 7U);
constexpr std::uint16_t kCostumeTopAndMiddle = (1U << 8U) | (1U << 9U);

// UNE ARMURERIE FAITE À LA MAIN, toute portable ici : arme à deux mains,
// bouclier et costume rangés, armure portée, accessoire sur Lyra.
struct HandMade {
  std::array<ArmoryPieceView, 5> pieces{};
  std::array<ArmorySetPlaceView, 5> places{};
  std::array<ArmorySetPlaceView, 1> costume_places{};
  std::array<ArmorySetPlaceView, 1> worn_places{};
  ro::ui::ArmoryView view;
  ro::ui::ArmoryWindowState state;
  ArmorySetView set;
  ArmorySetView costume;
  ArmorySetView worn;

  HandMade() {
    const auto piece = [this](std::size_t rank, ArmoryFamily family, ArmoryPlace place) {
      pieces[rank].piece_no = static_cast<std::uint32_t>(rank + 1);
      pieces[rank].family = family;
      pieces[rank].place = place;
      pieces[rank].wearable_here = true;
    };
    piece(0, ArmoryFamily::kWeapon, ArmoryPlace::kStored);
    pieces[0].two_handed = true;
    pieces[0].general_places = kWeaponPlace;
    piece(1, ArmoryFamily::kArmor, ArmoryPlace::kOnMe);
    pieces[1].worn = true;
    pieces[1].general_places = kArmorPlace;
    piece(2, ArmoryFamily::kAccessory, ArmoryPlace::kElsewhere);
    pieces[2].holder = ro::test_support::kSampleHolder;
    pieces[2].general_places = kAccessoryPlaces;
    piece(3, ArmoryFamily::kShield, ArmoryPlace::kStored);
    pieces[3].general_places = kShieldPlace;
    piece(4, ArmoryFamily::kCostume, ArmoryPlace::kStored);
    pieces[4].costume_places = kCostumeTopAndMiddle;
    places = {ArmorySetPlaceView{.place = 1, .piece_no = 1U}, ArmorySetPlaceView{.place = 5},
              ArmorySetPlaceView{.place = 4, .piece_no = 2U},
              ArmorySetPlaceView{.place = 3, .piece_no = 3U}, ArmorySetPlaceView{.place = 9}};
    costume_places = {
        ArmorySetPlaceView{.layer = ArmoryLayer::kCostume, .place = 8, .piece_no = 5U}};
    worn_places = {ArmorySetPlaceView{.place = 4, .piece_no = 2U}};
    view.pieces = pieces;
    view.character_name = ro::test_support::kSampleCharacter;
    view.revision = 1;
    set = ArmorySetView{.set_no = 1, .name = "Build", .job = "Sniper", .places = places};
    costume = ArmorySetView{
        .set_no = 2, .name = "Look", .kind = ArmoryLayer::kCostume, .places = costume_places};
    worn = ArmorySetView{.set_no = 3, .name = "Farm", .places = worn_places};
    ro::ui::RefreshArmoryPieceIndex(state, view);
  }

  [[nodiscard]] std::string Summary(const ArmorySetView& shown) const {
    return ro::ui::ArmorySetSummary(shown, ro::ui::TallyArmorySet(state, view, shown), view);
  }
};

}  // namespace

TEST_CASE("Armurerie : le nom d'un set se rogne sans couper un caractère", "[ui][armory]") {
  CHECK(ro::ui::ClampArmorySetName("  Set MVP  ") == "Set MVP");
  CHECK(ro::ui::ClampArmorySetName(std::string(30, 'a')) == std::string(24, 'a'));
  // « é » fait deux octets : le vingt-quatrième tomberait au milieu.
  CHECK(ro::ui::ClampArmorySetName(std::string(23, 'a') + "é") == std::string(23, 'a'));
  CHECK(ro::ui::ClampArmorySetName(std::string(22, 'a') + "é") == std::string(22, 'a') + "é");
  CHECK(ro::ui::ClampArmorySetName("   ").empty());
}

TEST_CASE("Armurerie : le bilan d'un set, son geste et son résumé", "[ui][armory]") {
  HandMade made;
  const ro::ui::ArmorySetTally tally = ro::ui::TallyArmorySet(made.state, made.view, made.set);
  // L'arme à deux mains tient le bouclier : sa place ne compte pas.
  CHECK(ro::ui::ArmoryShieldHeld(made.state, made.view, made.set));
  CHECK(tally.stored == 1);
  CHECK(tally.on_me == 1);
  CHECK(tally.worn == 1);
  CHECK(tally.elsewhere == 1);
  CHECK(tally.free_places == 1);
  CHECK(tally.layer_pieces[0] == 3);
  REQUIRE(tally.holders.size() == 1);
  CHECK(tally.holders[0].first == ro::test_support::kSampleHolder);
  CHECK(ro::ui::ArmorySetGestureOf(made.set, tally) == ArmorySetGesture::kWear);
  CHECK(made.Summary(made.set) == "2 sur 3 prêtes · 1 sur Lyra · 1 place libre");
  CHECK(ro::ui::ArmorySetCounts(tally) == "1 rangée · 1 sur moi · 1 sur Lyra · 1 place libre");

  SECTION("un autre job : prendre sans porter") {
    made.set.wearable_here = false;
    CHECK(ro::ui::ArmorySetGestureOf(made.set, tally) == ArmorySetGesture::kTake);
    CHECK(made.Summary(made.set) == "Sniper · pas pour Aldric");
  }
  SECTION("porté en ce moment : ranger") {
    const auto worn = ro::ui::TallyArmorySet(made.state, made.view, made.worn);
    CHECK(worn.WornWhole());
    CHECK(ro::ui::ArmorySetGestureOf(made.worn, worn) == ArmorySetGesture::kStore);
    CHECK(made.Summary(made.worn) == "Porté en ce moment");
  }
  SECTION("tout rangé, et un set Costume tout rangé") {
    made.costume.kind = ArmoryLayer::kGeneral;
    CHECK(made.Summary(made.costume) == "Tout est rangé");
    CHECK(ro::ui::ArmorySetCounts(ro::ui::TallyArmorySet(made.state, made.view, made.costume)) ==
          "1 rangée");
    made.costume.kind = ArmoryLayer::kCostume;
    CHECK(made.Summary(made.costume) == "Costume · tout est rangé");
  }
  SECTION("un set vide") {
    made.costume.places = {};
    CHECK(made.Summary(made.costume) == "Set vide");
  }
}

TEST_CASE("Armurerie : la fenêtre s'ouvre sur la grille des sets", "[ui][armory]") {
  SetsProbe probe;
  probe.state.tab_request.reset();
  probe.Settle();
  CHECK(probe.state.tab == ArmoryTab::kSets);
  REQUIRE(probe.state.set_order.size() == probe.sample.sets.size());
  for (std::size_t line = 1; line < probe.state.set_order.size(); ++line) {
    const auto before = static_cast<std::size_t>(probe.state.set_order[line - 1]);
    const auto after = static_cast<std::size_t>(probe.state.set_order[line]);
    CHECK(probe.sample.sets[before].order < probe.sample.sets[after].order);
  }
  CHECK_FALSE(probe.state.mannequins_drawn.empty());

  SECTION("la recherche lit le nom d'un set") {
    probe.Search(ro::test_support::kSampleFirstSet);
    REQUIRE(probe.state.set_order.size() == 1);
    CHECK(probe.sample.sets[static_cast<std::size_t>(probe.state.set_order[0])].set_no ==
          kFirstSet);
  }
  SECTION("la recherche lit les pièces d'un set") {
    for (const std::string_view needle : {std::string_view("Raydric"), std::string_view("Ring")}) {
      probe.Search(needle);
      const auto expected = std::ranges::count_if(probe.sample.sets, [&](const ArmorySetView& set) {
        return SetMentions(probe.sample, set, needle);
      });
      REQUIRE(expected > 0);
      CHECK(probe.state.set_order.size() == static_cast<std::size_t>(expected));
    }
  }
  SECTION("un clic sur la carte ouvre la fiche à l'étage du set") {
    for (const auto& [name, set_no] :
         {std::pair{kPlainSetName, kPlainSet}, std::pair{kCostumeSetName, kCostumeSet}}) {
      probe.state.open_set.reset();
      probe.Search(name);
      const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##grille"));
      REQUIRE(
          probe
              .ClickEach(
                  [&probe](const ArmoryWindowAction&) { return probe.state.open_set.has_value(); },
                  least, most)
              .has_value());
      CHECK(probe.state.open_set == set_no);
      CHECK(probe.state.sheet_layer == probe.sample.sets[set_no - 1U].kind);
    }
  }
}

TEST_CASE("Armurerie : le bouton d'une carte suit l'état du set", "[ui][armory]") {
  SetsProbe probe;
  const auto card_gesture = [&probe](const char* name, ArmoryVerb wanted) {
    probe.Search(name);
    return probe.ClickVerb(wanted, SetsProbe::Child("##grille"),
                           [&probe] { probe.state.open_set.reset(); });
  };
  SECTION("prendre et porter, avec la case D9") {
    std::optional<ArmoryWindowAction> action = card_gesture(kPlainSetName, ArmoryVerb::kWearSet);
    REQUIRE(action.has_value());
    CHECK(action->set_no == kPlainSet);
    CHECK(action->store_replaced);
    probe.state.store_replaced = false;
    action = card_gesture(kPlainSetName, ArmoryVerb::kWearSet);
    REQUIRE(action.has_value());
    CHECK_FALSE(action->store_replaced);
  }
  SECTION("un set d'un autre job se prend") {
    const std::optional<ArmoryWindowAction> action =
        card_gesture(kOtherJobSetName, ArmoryVerb::kTakeSet);
    REQUIRE(action.has_value());
    CHECK(action->set_no == kOtherJobSet);
  }
  SECTION("un set porté se range") {
    probe.sample.Wear(kPlainSet);
    const std::optional<ArmoryWindowAction> action =
        card_gesture(kPlainSetName, ArmoryVerb::kStoreSet);
    REQUIRE(action.has_value());
    CHECK(action->set_no == kPlainSet);
  }
  SECTION("une commande en vol grise le bouton") {
    probe.sample.sets[kPlainSet - 1U].pending = true;
    CHECK_FALSE(card_gesture(kPlainSetName, ArmoryVerb::kWearSet).has_value());
  }
}

TEST_CASE("Armurerie : la carte Nouveau set, et son plafond", "[ui][armory]") {
  SetsProbe probe;
  probe.Search("introuvable");
  REQUIRE(probe.state.set_order.empty());
  const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##grille"));
  const auto created = [&](bool from_worn) {
    return probe.ClickEach(
        [from_worn](const ArmoryWindowAction& action) {
          return action.verb == ArmoryVerb::kCreateSet && action.from_worn == from_worn;
        },
        least, most);
  };
  CHECK(created(true).has_value());
  CHECK(created(false).has_value());
  probe.sample.view.set_capacity = static_cast<int>(probe.sample.sets.size());
  CHECK_FALSE(created(true).has_value());
  CHECK_FALSE(created(false).has_value());
}

TEST_CASE("Armurerie : la fiche d'un set", "[ui][armory]") {
  SetsProbe probe;
  probe.Open(kFirstSet);
  const auto reopen = [&probe] {
    if (!probe.state.open_set.has_value()) {
      probe.Open(kFirstSet);
    }
  };

  SECTION("ses trois gestes") {
    for (const ArmoryVerb verb :
         {ArmoryVerb::kWearSet, ArmoryVerb::kTakeSet, ArmoryVerb::kStoreSet}) {
      CAPTURE(static_cast<int>(verb));
      const std::optional<ArmoryWindowAction> action =
          probe.ClickVerb(verb, SetsProbe::Child("##fiche"), reopen);
      REQUIRE(action.has_value());
      CHECK(action->set_no == kFirstSet);
    }
  }
  SECTION("le retour vers la grille") {
    const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##fiche"));
    REQUIRE(
        probe
            .ClickEach(
                [&probe](const ArmoryWindowAction&) { return !probe.state.open_set.has_value(); },
                least, most)
            .has_value());
  }
  SECTION("le renommage, rogné") {
    const auto start = [&probe] {
      probe.state.renaming = true;
      std::snprintf(probe.state.rename, sizeof(probe.state.rename), "%s", "  Nouveau nom  ");
    };
    start();
    probe.Settle();
    const std::optional<ArmoryWindowAction> action =
        probe.ClickVerb(ArmoryVerb::kRenameSet, SetsProbe::Child("##fiche"), [&] {
          reopen();
          if (!probe.state.renaming) {
            start();
          }
        });
    REQUIRE(action.has_value());
    CHECK(action->set_no == kFirstSet);
    CHECK(action->set_name == "Nouveau nom");
    CHECK_FALSE(probe.state.renaming);
  }
  SECTION("la suppression se confirme") {
    const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##fiche"));
    REQUIRE(probe
                .ClickEach(
                    [&probe](const ArmoryWindowAction&) {
                      return GImGui->OpenPopupStack.Size > 0 &&
                             !probe.state.picker.place.has_value();
                    },
                    least, most, reopen)
                .has_value());
    static_cast<void>(probe.Frame());
    const ImGuiWindow* box = GImGui->OpenPopupStack.back().Window;
    REQUIRE(box != nullptr);
    // « Supprimer » est le bouton de gauche ; « Annuler » refermerait la boîte.
    const ImVec2 least_box(box->Pos.x + kEdgeInsetPixels, box->Pos.y);
    const ImVec2 most_box(box->Pos.x + box->Size.x * 0.5F, box->Pos.y + box->Size.y);
    const std::optional<ArmoryWindowAction> action = probe.ClickEach(
        [](const ArmoryWindowAction& shown) { return shown.verb == ArmoryVerb::kDeleteSet; },
        least_box, most_box);
    REQUIRE(action.has_value());
    CHECK(action->set_no == kFirstSet);
  }
  SECTION("l'étage Costume") {
    const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##fiche"));
    REQUIRE(probe
                .ClickEach(
                    [&probe](const ArmoryWindowAction&) {
                      return probe.state.sheet_layer == ArmoryLayer::kCostume;
                    },
                    least, most, reopen)
                .has_value());
  }
  SECTION("une pièce s'ôte de sa place") {
    const ImGuiWindow& sheet = SetsProbe::Child("##fiche");
    const auto [least, most] = SetsProbe::Inside(sheet);
    std::optional<std::uint32_t> held;
    ImVec2 at(0.0F, 0.0F);
    for (float y = least.y; y < most.y && !held.has_value(); y += kSweepStepPixels) {
      at = ImVec2(least.x + kDragTravelPixels, y);
      held = probe.MoveTo(at).hovered_piece;
    }
    REQUIRE(held.has_value());
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    const std::optional<ArmoryWindowAction> action = probe.ClickEach(
        [](const ArmoryWindowAction& shown) { return shown.verb == ArmoryVerb::kClearPlace; },
        ImVec2(at.x + 4.0F, at.y + 2.0F), ImVec2(at.x + 60.0F, at.y + 120.0F));
    REQUIRE(action.has_value());
    CHECK(action->set_no == kFirstSet);
    const ArmorySetPlaceView* place =
        ro::ui::FindArmorySetPlace(probe.sample.sets[0], action->layer, action->place);
    REQUIRE(place != nullptr);
    CHECK(place->piece_no == held);
  }
}

TEST_CASE("Armurerie : une pièce glissée sur une place compose le set", "[ui][armory]") {
  SetsProbe probe;
  PieceSource source;
  SECTION("une arme ne vise que la place de l'arme") {
    FreeLeftHand(probe.sample, kSecondSet);
    probe.Open(kSecondSet);
    source.carried = {.piece_no = kTwoHandedPiece, .item_id = kTwoHandedPiece, .stored = true};
    const auto [action, targets] = DropOnSheet(probe, source);
    CHECK(targets == 1);
    CHECK(action.verb == ArmoryVerb::kSetPlace);
    CHECK(action.set_no == kSecondSet);
    CHECK(action.layer == ArmoryLayer::kGeneral);
    CHECK(action.place == ro::ui::kArmoryWeaponPlace);
    CHECK(action.piece_no == kTwoHandedPiece);
  }
  SECTION("un costume vise les quatre places de l'étage Costume") {
    probe.Open(kSecondSet);
    probe.state.sheet_layer = ArmoryLayer::kCostume;
    source.carried = {.piece_no = kCostumePiece, .item_id = kCostumePiece, .stored = true};
    const auto [action, targets] = DropOnSheet(probe, source);
    CHECK(targets == kCostumePlaceCount);
    CHECK(action.verb == ArmoryVerb::kSetPlace);
    CHECK(action.layer == ArmoryLayer::kCostume);
    CHECK(action.piece_no == kCostumePiece);
  }
  SECTION("un set Costume n'offre que son étage") {
    probe.Open(kCostumeSet);
    probe.state.sheet_layer = ArmoryLayer::kGeneral;
    probe.Settle();
    CHECK(probe.state.sheet_layer == ArmoryLayer::kCostume);
    source.carried = {.piece_no = kCostumePiece, .item_id = kCostumePiece, .stored = true};
    const auto [action, targets] = DropOnSheet(probe, source);
    // La place qu'elle tient déjà n'est pas une cible.
    const auto held =
        std::ranges::count(probe.sample.owned_sets[kCostumeSet - 1U].places,
                           std::optional(kCostumePiece), &ArmorySetPlaceView::piece_no);
    CHECK(targets == kCostumePlaceCount - static_cast<std::size_t>(held));
    CHECK(probe.state.sheet_layer == ArmoryLayer::kCostume);
  }
  SECTION("à l'étage Général, un costume ne vise rien") {
    probe.Open(kSecondSet);
    source.carried = {.piece_no = kCostumePiece, .item_id = kCostumePiece, .stored = true};
    const auto [action, targets] = DropOnSheet(probe, source);
    CHECK(targets == 0);
    CHECK(action.verb == ArmoryVerb::kNothing);
  }
  SECTION("la main gauche tenue écarte l'arme à deux mains") {
    probe.Open(kSecondSet);
    source.carried = {.piece_no = kTwoHandedPiece, .item_id = kTwoHandedPiece, .stored = true};
    CHECK(DropOnSheet(probe, source).second == 0);
  }
  SECTION("bloquée, l'armurerie n'accepte rien") {
    probe.Open(kSecondSet);
    probe.sample.view.blocked = true;
    source.carried = {.piece_no = kTwoHandedPiece, .item_id = kTwoHandedPiece, .stored = true};
    const auto [action, targets] = DropOnSheet(probe, source);
    CHECK(targets == 0);
  }
}

TEST_CASE("Armurerie : de l'onglet Pièces à une place de la fiche", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  FreeLeftHand(probe.sample, kSecondSet);
  probe.state.open_set = kSecondSet;
  probe.Search("Blade 2");
  const std::optional<ImVec2> row = probe.FindRow(kTwoHandedPiece);
  REQUIRE(row.has_value());
  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(row->x + kDragTravelPixels, row->y)));
  REQUIRE(ImGui::GetDragDropPayload() != nullptr);
  // La pièce s'attarde sur l'onglet Sets : il s'ouvre sur la fiche.
  const std::optional<ImVec2> sets_tab = FirstTabCenter();
  REQUIRE(sets_tab.has_value());
  static_cast<void>(probe.MoveTo(*sets_tab));
  for (int frame = 0; frame < kTabHoldFrames; ++frame) {
    static_cast<void>(probe.Frame());
  }
  REQUIRE(probe.state.tab == ArmoryTab::kSets);

  const std::vector<ImGuiID> accepted = SweepTargets(probe);
  CHECK(accepted.size() == 1);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  const ArmoryWindowAction action = probe.Frame();
  CHECK(action.verb == ArmoryVerb::kSetPlace);
  CHECK(action.set_no == kSecondSet);
  CHECK(action.place == ro::ui::kArmoryWeaponPlace);
  CHECK(action.piece_no == kTwoHandedPiece);
}

TEST_CASE("Armurerie : à 60 sets, seules les cartes visibles se posent", "[ui][armory]") {
  SetsProbe small(kFullSample, 6);
  small.Settle();
  const int small_vertices = ImGui::GetDrawData()->TotalVtxCount;
  SetsProbe full(kFullSample, kFullSets);
  full.Settle();
  const int full_vertices = ImGui::GetDrawData()->TotalVtxCount;
  REQUIRE(full.state.set_order.size() == static_cast<std::size_t>(kFullSets));
  CHECK(full.state.mannequins_drawn.size() < static_cast<std::size_t>(kFullSets));
  // Dix fois plus de sets, et pas même deux fois plus de dessin.
  CHECK(full_vertices < 2 * small_vertices);
}

TEST_CASE("Armurerie : les sets en trois langues, sans texte manquant", "[ui][armory]") {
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
    // Chaque résumé, chaque compte, chaque place, chaque geste.
    HandMade made;
    static_cast<void>(made.Summary(made.set));
    static_cast<void>(made.Summary(made.costume));
    // L'étage et le genre Costume se disent comme le filtre des pièces.
    if (std::string_view(code) == "es") {
      CHECK(std::string_view(made.Summary(made.costume)).starts_with("Trajes · "));
    }
    static_cast<void>(made.Summary(made.worn));
    made.set.wearable_here = false;
    static_cast<void>(made.Summary(made.set));
    made.set.job = {};
    static_cast<void>(made.Summary(made.set));
    made.view.character_name = {};
    static_cast<void>(made.Summary(made.set));
    made.set.job = "Sniper";
    static_cast<void>(made.Summary(made.set));
    made.costume.places = {};
    static_cast<void>(made.Summary(made.costume));
    made.pieces[3].place = ArmoryPlace::kStored;
    made.places[1].piece_no = 4U;
    made.places[0].piece_no.reset();
    made.places[4].piece_no = 1U;
    static_cast<void>(
        ro::ui::ArmorySetCounts(ro::ui::TallyArmorySet(made.state, made.view, made.set)));
    made.set.kind = ArmoryLayer::kCostume;
    made.set.wearable_here = true;
    static_cast<void>(made.Summary(made.set));
    const std::array<ArmorySetPlaceView, 1> stored_only = {
        ArmorySetPlaceView{.place = ro::ui::kArmoryShieldPlace, .piece_no = 4U}};
    const ArmorySetView all_stored{.set_no = 4, .name = "Rang", .places = stored_only};
    static_cast<void>(made.Summary(all_stored));
    static_cast<void>(
        ro::ui::ArmorySetCounts(ro::ui::TallyArmorySet(made.state, made.view, all_stored)));
    for (std::uint8_t place = 0; place < ro::ui::kArmoryPlaceCount; ++place) {
      static_cast<void>(ro::ui::ArmoryPlaceLabel(place));
    }

    // La grille, la carte bloquée, la fiche de chaque sorte de set.
    SetsProbe probe(kFullSample, kFullSets);
    probe.sample.view.blocked = true;
    probe.sample.view.notice = "verdict";
    probe.Settle();
    static_cast<void>(probe.MoveTo(ImVec2(SetsProbe::Child("##grille").Pos.x + kDragTravelPixels,
                                          SetsProbe::Child("##grille").Pos.y + kDragTravelPixels)));
    probe.sample.view.blocked = false;
    probe.sample.Wear(kPlainSet);
    // Une pièce que la vue ne connaît pas, et un set dont toutes les pièces
    // sont sorties.
    probe.sample.owned_sets[kOtherJobSet - 1U].places[0].piece_no = 1U << 20U;
    for (const ArmorySetPlaceView& place : probe.sample.owned_sets[kSecondSet - 1U].places) {
      if (place.piece_no.has_value()) {
        ArmoryPieceView* piece = probe.sample.Piece(*place.piece_no);
        piece->place = ArmoryPlace::kElsewhere;
        piece->holder = ro::test_support::kSampleHolder;
      }
    }
    ++probe.sample.view.revision;
    for (const std::uint16_t set_no : {kFirstSet, kSecondSet, kOtherJobSet, kCostumeSet}) {
      probe.Open(set_no);
    }
    // L'infobulle d'une place tenue, puis son menu ; un clic ailleurs le
    // referme.
    probe.Open(kFirstSet);
    {
      const auto [least, most] = SetsProbe::Inside(SetsProbe::Child("##fiche"));
      bool over_place = false;
      for (float y = least.y; y < most.y && !over_place; y += kSweepStepPixels) {
        over_place = probe.MoveTo(ImVec2(least.x + kDragTravelPixels, y)).hovered_piece.has_value();
      }
      REQUIRE(over_place);
      static_cast<void>(probe.Click(ImGuiMouseButton_Right));
      static_cast<void>(probe.Frame());
      REQUIRE(GImGui->OpenPopupStack.Size > 0);
      static_cast<void>(probe.MoveTo(ImVec2(kEdgeInsetPixels, kEdgeInsetPixels)));
      static_cast<void>(probe.Click());
    }
    probe.state.sheet_layer = ArmoryLayer::kGeneral;
    probe.state.renaming = true;
    probe.Settle();
    probe.state.delete_asked = true;
    probe.Settle();
    // La grille vide, celle qui ne répond pas, celle qui arrive encore, et le
    // plafond.
    probe.state.open_set.reset();
    probe.state.renaming = false;
    probe.sample.view.set_capacity = static_cast<int>(probe.sample.sets.size());
    probe.Search("introuvable");
    SetsProbe empty(0, 0);
    empty.sample.view.loading = true;
    empty.Settle();
    const std::vector<std::string> missing = ro::core::MissingTexts();
    for (const std::string& text : missing) {
      UNSCOPED_INFO(text);
    }
    CHECK(missing.empty());
  }
}
