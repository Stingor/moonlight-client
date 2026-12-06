// LES EFFETS DE CHAPEAU DES PANTINS DE L'ALBUM : le pool borné de leurs
// peintres, et la teinture de leur silhouette.
//
// 🔴 CE QUE CES ESSAIS TIENNENT :
//
//   · seul un pantin posé à l'image précédente a un peintre, au plus
//     `kMostPainters`, et il s'en crée au plus `kPaintersMadePerFrame` par
//     image ; deux pantins du même look n'en ont qu'un ;
//   · le rappel que rend un peintre est celui de son look, à cette image ;
//   · un pantin qui n'est plus posé perd son peintre ; l'onglet caché, la
//     fenêtre fermée les libèrent tous ;
//   · en couleur, l'effet garde sa teinte ; en silhouette, il perd sa couleur,
//     s'assombrit et se peint en alpha ; entre les deux, il y va pas à pas.

#include "items/armory_look_effects.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::ArmoryLookEffectDye;
using moonclient::ArmoryLookEffectPainter;
using moonclient::ArmoryLookEffectPose;
using moonclient::ArmoryLookEffects;

namespace {

constexpr ro::sim::HatEffectId kWave = 23;
constexpr std::uint32_t kFirstItem = 31000;

// LES PEINTRES D'ESSAI : ils comptent leurs vivants, et rendent un rappel qui
// désigne leur look.
struct PainterCounts {
  int alive = 0;
  int advances = 0;
  int rests = 0;
  std::uint32_t last_now_ms = 0;
  ArmoryLookEffectPose last_pose;
};

void NoPaint(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {}

class CountingPainter final : public ArmoryLookEffectPainter {
 public:
  explicit CountingPainter(PainterCounts& counts) : counts_(counts) { ++counts_.alive; }
  ~CountingPainter() override { --counts_.alive; }
  CountingPainter(const CountingPainter&) = delete;
  CountingPainter& operator=(const CountingPainter&) = delete;
  CountingPainter(CountingPainter&&) = delete;
  CountingPainter& operator=(CountingPainter&&) = delete;

  [[nodiscard]] ro::ui::DollOverlay Advance(const ArmoryLookEffectPose& pose,
                                            std::uint32_t now_ms) override {
    ++counts_.advances;
    counts_.last_now_ms = now_ms;
    counts_.last_pose = pose;
    return ro::ui::DollOverlay{.paint = &NoPaint, .painter = this};
  }
  void Rest() override { ++counts_.rests; }

 private:
  PainterCounts& counts_;
};

void SeeCounting(ArmoryLookEffects& effects, PainterCounts& counts) {
  effects.SeePainterMaker([&counts]() -> std::unique_ptr<ArmoryLookEffectPainter> {
    return std::make_unique<CountingPainter>(counts);
  });
}

[[nodiscard]] ArmoryLookEffects::Drawn DrawnOf(std::uint32_t item_id) {
  constexpr float kScale = 2.0F;
  return ArmoryLookEffects::Drawn{
      .item_id = item_id, .pose = {.effect = kWave, .framing = {.scale = kScale}, .direction = 0}};
}

}  // namespace

TEST_CASE("Effets des looks : un peintre par look posé, un de plus par image",
          "[app][armory][looks]") {
  PainterCounts counts;
  ArmoryLookEffects effects;
  SeeCounting(effects, counts);
  // Deux pantins du même look : la révélation et la grille.
  const std::vector<ArmoryLookEffects::Drawn> drawn = {
      DrawnOf(kFirstItem), DrawnOf(kFirstItem), DrawnOf(kFirstItem + 1), DrawnOf(kFirstItem + 2)};
  constexpr std::uint32_t kNowMs = 5000;
  effects.Refresh(true, drawn, kNowMs);
  CHECK(effects.held() == ArmoryLookEffects::kPaintersMadePerFrame);
  CHECK(effects.OverlayOf(kFirstItem).paint != nullptr);
  CHECK(effects.OverlayOf(kFirstItem + 1).paint == nullptr);
  CHECK(counts.last_now_ms == kNowMs);
  CHECK(counts.last_pose.effect == kWave);
  effects.Refresh(true, drawn, kNowMs);
  effects.Refresh(true, drawn, kNowMs);
  CHECK(effects.held() == 3);
  CHECK(effects.made() == 3);
  CHECK(counts.alive == 3);
  // CHAQUE RAPPEL DÉSIGNE SON PEINTRE.
  CHECK(effects.OverlayOf(kFirstItem).painter != effects.OverlayOf(kFirstItem + 1).painter);
  // Tout a son peintre : chacun vit une fois par image, rien ne naît.
  const int advances = counts.advances;
  effects.Refresh(true, drawn, kNowMs);
  CHECK(counts.advances == advances + 3);
  CHECK(effects.made() == 3);

  // Le pantin du milieu quitte la grille : son peintre part.
  const std::vector<ArmoryLookEffects::Drawn> fewer = {DrawnOf(kFirstItem),
                                                       DrawnOf(kFirstItem + 2)};
  effects.Refresh(true, fewer, kNowMs);
  CHECK(effects.held() == 2);
  CHECK(counts.alive == 2);
  CHECK(effects.OverlayOf(kFirstItem + 1).paint == nullptr);

  // L'ONGLET CACHÉ LIBÈRE TOUT ; la fenêtre fermée aussi.
  effects.Refresh(false, fewer, kNowMs);
  CHECK(effects.held() == 0);
  CHECK(counts.alive == 0);
  effects.Refresh(true, fewer, kNowMs);
  REQUIRE(effects.held() == 1);
  effects.Release();
  CHECK(effects.held() == 0);
  CHECK(counts.alive == 0);
}

TEST_CASE("Effets des looks : une page entière au plus, jamais davantage", "[app][armory][looks]") {
  PainterCounts counts;
  ArmoryLookEffects effects;
  SeeCounting(effects, counts);
  constexpr std::size_t kBeyond = 5;
  std::vector<ArmoryLookEffects::Drawn> drawn;
  for (std::size_t rank = 0; rank < ArmoryLookEffects::kMostPainters + kBeyond; ++rank) {
    drawn.push_back(DrawnOf(kFirstItem + static_cast<std::uint32_t>(rank)));
  }
  for (std::size_t frame = 0; frame < drawn.size() + kBeyond; ++frame) {
    effects.Refresh(true, drawn, 0);
    CHECK(effects.held() <= ArmoryLookEffects::kMostPainters);
  }
  CHECK(effects.held() == ArmoryLookEffects::kMostPainters);
  CHECK(effects.made() == ArmoryLookEffects::kMostPainters);
  // Les premiers dessinés ont le leur ; les derniers attendent qu'une place
  // se libère.
  CHECK(effects.OverlayOf(kFirstItem).paint != nullptr);
  CHECK(effects.OverlayOf(drawn.back().item_id).paint == nullptr);
}

TEST_CASE("Effets des looks : sans peintre confié, aucun rappel", "[app][armory][looks]") {
  ArmoryLookEffects effects;
  const std::vector<ArmoryLookEffects::Drawn> drawn = {DrawnOf(kFirstItem)};
  effects.Refresh(true, drawn, 0);
  effects.Refresh(true, drawn, 0);
  CHECK(effects.held() == 0);
  CHECK(effects.OverlayOf(kFirstItem).paint == nullptr);
}

TEST_CASE("Effets des looks : la silhouette d'un effet s'assombrit sans couleur",
          "[app][armory][looks]") {
  CHECK_FALSE(ArmoryLookEffectDye(1.0F).has_value());
  const std::optional<ro::render::EffectDye> silhouette = ArmoryLookEffectDye(0.0F);
  REQUIRE(silhouette.has_value());
  CHECK(silhouette->darken);
  CHECK(silhouette->saturation_scale == 0.0F);
  CHECK(silhouette->lightness_scale < 1.0F);
  CHECK(silhouette->lightness_scale > 0.0F);
  // PENDANT LA RÉVÉLATION, la couleur revient pas à pas, et l'alpha cède au
  // mélange additif passé la moitié.
  constexpr float kEarly = 0.25F;
  constexpr float kLate = 0.75F;
  const std::optional<ro::render::EffectDye> early = ArmoryLookEffectDye(kEarly);
  const std::optional<ro::render::EffectDye> late = ArmoryLookEffectDye(kLate);
  REQUIRE(early.has_value());
  REQUIRE(late.has_value());
  CHECK(early->darken);
  CHECK_FALSE(late->darken);
  CHECK(silhouette->saturation_scale < early->saturation_scale);
  CHECK(early->saturation_scale < late->saturation_scale);
  CHECK(silhouette->lightness_scale < early->lightness_scale);
  CHECK(early->lightness_scale < late->lightness_scale);
}
