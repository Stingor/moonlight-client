// LES PANTINS DE LA COLLECTION DE LOOKS : l'apparence qu'un look donne au
// personnage connecté, et le cache borné qui n'en peint que ce qui se voit.
//
// 🔴 CE QUE CES ESSAIS TIENNENT :
//
//   · une coiffe de costume se dessine au plus haut et vide les deux autres
//     étages ; une cape remplace la cape ; un sprite nul ne change rien ;
//   · la clé est le look — coiffe ou cape, et sprite — avec le corps : deux
//     objets du même sprite n'ont qu'un pantin ;
//   · au plus `kPaintsPerFrame` peintures par image, et seulement des looks
//     dessinés ;
//   · à 3 500 looks parcourus, le cache ne dépasse jamais `kMostHeld` toiles
//     au-delà de celles de l'image ; tout se libère quand l'onglet se ferme ;
//   · les pantins peignent dans un atelier à eux, jamais plus d'un à la fois,
//     renouvelé tous les `kPaintsPerStudio` pantins et détruit à la fermeture ;
//   · une cape se peint de dos, de trois quarts ; une coiffe de face.

#include "items/armory_look_vignettes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_look_model.h"

#include "items/armory_mannequin_canvas.h"

using moonclient::ArmoryLookAppearance;
using moonclient::ArmoryLookSprite;
using moonclient::ArmoryLookStudio;
using moonclient::ArmoryLookVignettes;
using moonclient::ArmoryMannequinCanvas;
using ro::render::ActorLook;
using ro::ui::ArmoryLookSlot;

namespace {

// Les rangs de `ActorLook::headgears`.
constexpr std::size_t kLowRank = 0;
constexpr std::size_t kMidRank = 1;
constexpr std::size_t kTopRank = 2;
constexpr std::uint16_t kHatSprite = 410;
constexpr std::uint16_t kWingsSprite = 77;
constexpr std::uint16_t kOtherSprite = 411;
// La collection parcourue, et ce qu'une grille plein écran en montre.
constexpr int kCatalog = 3500;
constexpr int kVisible = 120;
constexpr int kScrollStep = 6;

[[nodiscard]] ActorLook Body() {
  ActorLook body;
  body.player = true;
  body.job = 7;
  body.sex = 1;
  body.hair = 3;
  body.headgears = {1, 2, 3};
  body.robe = 4;
  body.weapon = 1101;
  body.shield = 2101;
  return body;
}

// UNE TOILE D'ESSAI : elle compte ses vivantes et rend une image qui dit sa
// toile.
struct CanvasCounts {
  int alive = 0;
  int made = 0;
  int paints = 0;
  ActorLook last;
  std::size_t last_direction = 0;
  // Les ateliers vivants, créés, et le plus grand nombre vivant à la fois.
  int studios_alive = 0;
  int studios_made = 0;
  int most_studios_alive = 0;
};

class CountingCanvas final : public ArmoryMannequinCanvas {
 public:
  CountingCanvas(CanvasCounts& counts, int canvas_no, std::size_t direction)
      : counts_(counts), canvas_no_(canvas_no), direction_(direction) {
    ++counts_.alive;
  }
  ~CountingCanvas() override { --counts_.alive; }
  CountingCanvas(const CountingCanvas&) = delete;
  CountingCanvas& operator=(const CountingCanvas&) = delete;
  CountingCanvas(CountingCanvas&&) = delete;
  CountingCanvas& operator=(CountingCanvas&&) = delete;

  [[nodiscard]] ro::ui::SkinImage Paint(const ActorLook& look) override {
    constexpr float kWidth = 96.0F;
    constexpr float kHeight = 128.0F;
    ++counts_.paints;
    counts_.last = look;
    counts_.last_direction = direction_;
    return ro::ui::SkinImage{
        .id = static_cast<ImTextureID>(canvas_no_), .width = kWidth, .height = kHeight};
  }

 private:
  CanvasCounts& counts_;
  int canvas_no_ = 0;
  std::size_t direction_ = 0;
};

// UN ATELIER D'ESSAI : il compte ses vivants et fait des toiles qui comptent.
class CountingStudio final : public ArmoryLookStudio {
 public:
  explicit CountingStudio(CanvasCounts& counts) : counts_(counts) {
    ++counts_.studios_alive;
    ++counts_.studios_made;
    counts_.most_studios_alive = std::max(counts_.most_studios_alive, counts_.studios_alive);
  }
  ~CountingStudio() override { --counts_.studios_alive; }
  CountingStudio(const CountingStudio&) = delete;
  CountingStudio& operator=(const CountingStudio&) = delete;
  CountingStudio(CountingStudio&&) = delete;
  CountingStudio& operator=(CountingStudio&&) = delete;

  [[nodiscard]] std::unique_ptr<ArmoryMannequinCanvas> MakeCanvas(std::size_t direction) override {
    ++counts_.made;
    return std::make_unique<CountingCanvas>(counts_, counts_.made, direction);
  }

 private:
  CanvasCounts& counts_;
};

void SeeCounting(ArmoryLookVignettes& vignettes, CanvasCounts& counts) {
  vignettes.SeeStudioMaker([&counts]() -> std::unique_ptr<ArmoryLookStudio> {
    return std::make_unique<CountingStudio>(counts);
  });
}

// Le look de rang `rank` de la collection parcourue : une cape sur dix.
[[nodiscard]] ArmoryLookSprite LookOf(int rank) {
  return ArmoryLookSprite{.slot = rank % 10 == 0 ? ArmoryLookSlot::kGarment : ArmoryLookSlot::kHead,
                          .sprite = static_cast<std::uint16_t>(rank + 1)};
}

}  // namespace

TEST_CASE("Pantins des looks : une coiffe se dessine au plus haut, une cape à sa place",
          "[app][armory][looks]") {
  const ActorLook body = Body();
  const ActorLook hat = ArmoryLookAppearance(
      ArmoryLookSprite{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite}, body);
  CHECK(hat.headgears[kTopRank] == kHatSprite);
  CHECK(hat.headgears[kMidRank] == 0);
  CHECK(hat.headgears[kLowRank] == 0);
  CHECK(hat.robe == body.robe);
  CHECK(hat.weapon == body.weapon);
  CHECK(hat.shield == body.shield);
  CHECK(hat.job == body.job);

  const ActorLook wings = ArmoryLookAppearance(
      ArmoryLookSprite{.slot = ArmoryLookSlot::kGarment, .sprite = kWingsSprite}, body);
  CHECK(wings.robe == kWingsSprite);
  CHECK(wings.headgears == body.headgears);

  // Sans sprite, rien ne change : l'onglet montre l'icône.
  const ActorLook bare =
      ArmoryLookAppearance(ArmoryLookSprite{.slot = ArmoryLookSlot::kHead, .sprite = 0}, body);
  CHECK(moonclient::SameArmoryMannequinLook(bare, body));
}

TEST_CASE("Pantins des looks : seuls les looks dessinés se peignent, un par image",
          "[app][armory][looks]") {
  CanvasCounts counts;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  const ArmoryLookSprite hat{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite};
  const ArmoryLookSprite other{.slot = ArmoryLookSlot::kHead, .sprite = kOtherSprite};
  const ArmoryLookSprite wings{.slot = ArmoryLookSlot::kGarment, .sprite = kHatSprite};
  const ArmoryLookSprite bare{.slot = ArmoryLookSlot::kHead, .sprite = 0};
  // Deux objets du même sprite : la même clé, dessinée deux fois.
  const std::vector<ArmoryLookSprite> drawn = {bare, hat, hat, other, wings};

  vignettes.Refresh(&body, true, drawn);
  CHECK(counts.paints == 1);
  CHECK(vignettes.ImageOf(hat).usable());
  CHECK_FALSE(vignettes.ImageOf(other).usable());
  CHECK(counts.last.headgears[kTopRank] == kHatSprite);
  CHECK(counts.last_direction == moonclient::kArmoryMannequinFacing);
  vignettes.Refresh(&body, true, drawn);
  vignettes.Refresh(&body, true, drawn);
  // Le même sprite en coiffe et en cape fait deux looks ; le sprite nul aucun.
  CHECK(counts.paints == 3);
  CHECK(vignettes.held() == 3);
  CHECK(counts.last.robe == kHatSprite);
  CHECK(counts.last_direction == moonclient::kArmoryLookGarmentDirection);
  CHECK_FALSE(vignettes.ImageOf(bare).usable());
  // Tout est peint : plus rien ne se repeint.
  vignettes.Refresh(&body, true, drawn);
  CHECK(counts.paints == 3);

  // Le corps change — une autre coiffure : chaque look se repeint, un par
  // image, et l'image d'avant reste montrée jusqu'à son tour.
  ActorLook styled = body;
  styled.hair = body.hair + 1;
  const ro::ui::SkinImage before = vignettes.ImageOf(other);
  vignettes.Refresh(&styled, true, drawn);
  CHECK(counts.paints == 4);
  CHECK(vignettes.ImageOf(other).id == before.id);
  vignettes.Refresh(&styled, true, drawn);
  vignettes.Refresh(&styled, true, drawn);
  vignettes.Refresh(&styled, true, drawn);
  CHECK(counts.paints == 6);
  // Chaque peinture se fait sur une toile neuve ; l'ancienne part avec elle.
  CHECK(counts.made == 6);
  CHECK(counts.alive == 3);
  CHECK(counts.studios_alive == 1);

  // UN AUTRE ONGLET GARDE TOUT, et n'y peint rien : y revenir ne repeint
  // rien.
  ActorLook restyled = styled;
  restyled.hair = styled.hair + 1;
  vignettes.Refresh(&restyled, false, drawn);
  CHECK(vignettes.held() == 3);
  CHECK(counts.alive == 3);
  CHECK(counts.studios_alive == 1);
  CHECK(counts.paints == 6);
  vignettes.Refresh(&styled, true, drawn);
  CHECK(counts.paints == 6);
  CHECK(vignettes.ImageOf(other).usable());
  // La fenêtre fermée libère tout ; sans personnage aussi.
  vignettes.Release();
  CHECK(vignettes.held() == 0);
  CHECK(counts.alive == 0);
  CHECK(counts.studios_alive == 0);
  CHECK_FALSE(vignettes.studio_open());
  vignettes.Refresh(&styled, true, drawn);
  REQUIRE(vignettes.held() == 1);
  vignettes.Refresh(nullptr, true, drawn);
  CHECK(vignettes.held() == 0);
  CHECK(counts.alive == 0);
  CHECK(counts.studios_alive == 0);
}

TEST_CASE("Pantins des looks : 3 500 looks parcourus, le cache reste borné",
          "[app][armory][looks]") {
  CanvasCounts counts;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  // UNE GRILLE PLEIN ÉCRAN qu'on fait défiler d'une rangée par image, du
  // premier look au dernier.
  std::size_t most_held = 0;
  int frames = 0;
  int last_paints = 0;
  for (int first = 0; first + kVisible <= kCatalog; first += kScrollStep) {
    std::vector<ArmoryLookSprite> drawn;
    for (int rank = first; rank < first + kVisible; ++rank) {
      drawn.push_back(LookOf(rank));
    }
    vignettes.Refresh(&body, true, drawn);
    ++frames;
    CHECK(counts.paints - last_paints <= static_cast<int>(ArmoryLookVignettes::kPaintsPerFrame));
    last_paints = counts.paints;
    most_held = std::max(most_held, vignettes.held());
    CHECK(static_cast<std::size_t>(counts.alive) == vignettes.held());
  }
  CHECK(most_held <= ArmoryLookVignettes::kMostHeld);
  CHECK(counts.most_studios_alive == 1);
  // Un défilement rapide ne peint pas ce qu'il traverse : une peinture par
  // image, pas une par look passé — sauf aux images où un atelier usé part.
  CHECK(counts.paints == frames - (counts.studios_made - counts.studios_alive));

  // Arrivé au bout, la grille immobile se remplit en autant d'images qu'elle
  // a de pantins à peindre, puis ne peint plus rien.
  std::vector<ArmoryLookSprite> last;
  for (int rank = kCatalog - kVisible; rank < kCatalog; ++rank) {
    last.push_back(LookOf(rank));
  }
  int still = 0;
  for (int frame = 0; frame < 2 * kVisible; ++frame) {
    const int paints = counts.paints;
    vignettes.Refresh(&body, true, last);
    if (counts.paints == paints) {
      ++still;
    }
  }
  CHECK(std::ranges::all_of(last, [&vignettes](const ArmoryLookSprite& look) {
    return vignettes.ImageOf(look).usable();
  }));
  CHECK(still >= kVisible / 2);
  CHECK(vignettes.held() <= ArmoryLookVignettes::kMostHeld);

  // Une fenêtre plus grande que le plafond : celles de l'image restent toutes.
  std::vector<ArmoryLookSprite> huge;
  for (int rank = 0; rank < static_cast<int>(ArmoryLookVignettes::kMostHeld) + kVisible; ++rank) {
    huge.push_back(LookOf(rank));
  }
  // Une image de plus par atelier qui s'use en chemin.
  const std::size_t frames_needed =
      huge.size() + huge.size() / ArmoryLookVignettes::kPaintsPerStudio + 1;
  for (std::size_t frame = 0; frame < frames_needed; ++frame) {
    vignettes.Refresh(&body, true, huge);
  }
  CHECK(std::ranges::all_of(huge, [&vignettes](const ArmoryLookSprite& look) {
    return vignettes.ImageOf(look).usable();
  }));
}

TEST_CASE("Pantins des looks : sans toile, aucun look ne se repeint en boucle",
          "[app][armory][looks]") {
  ArmoryLookVignettes vignettes;
  const ActorLook body = Body();
  const std::vector<ArmoryLookSprite> drawn = {
      ArmoryLookSprite{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite}};
  vignettes.Refresh(&body, true, drawn);
  vignettes.Refresh(&body, true, drawn);
  vignettes.Refresh(&body, true, drawn);
  CHECK(vignettes.paints() == 1);
  CHECK_FALSE(vignettes.ImageOf(drawn[0]).usable());
}

TEST_CASE("Pantins des looks : l'atelier se renouvelle au plafond, un seul à la fois",
          "[app][armory][looks]") {
  CanvasCounts counts;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  // UN LOOK DE PLUS PAR IMAGE, tout le catalogue : chacun se peint une fois.
  // L'image où l'atelier usé part ne peint rien, et le look attend la
  // suivante, où le nouvel atelier naît.
  int frames = 0;
  int quiet_frames = 0;
  for (int rank = 0; rank < kCatalog; ++rank) {
    const ArmoryLookSprite look = LookOf(rank);
    const int paints_before = counts.paints;
    vignettes.Refresh(&body, true, std::span(&look, 1));
    ++frames;
    if (counts.paints == paints_before) {
      ++quiet_frames;
      CHECK(counts.studios_alive == 0);
      const int studios_before = counts.studios_made;
      vignettes.Refresh(&body, true, std::span(&look, 1));
      ++frames;
      CHECK(counts.studios_made == studios_before + 1);
    }
    CHECK(counts.paints == paints_before + 1);
    CHECK(counts.studios_alive == 1);
  }
  CHECK(counts.paints == kCatalog);
  CHECK(frames == kCatalog + quiet_frames);
  const auto per_studio = static_cast<int>(ArmoryLookVignettes::kPaintsPerStudio);
  CHECK(counts.studios_made == (kCatalog + per_studio - 1) / per_studio);
  CHECK(quiet_frames == counts.studios_made - 1);
  CHECK(vignettes.studios() == static_cast<std::size_t>(counts.studios_made));
  CHECK(counts.most_studios_alive == 1);
  // Les toiles des ateliers détruits gardent leur image.
  CHECK(vignettes.held() <= ArmoryLookVignettes::kMostHeld);
  CHECK(vignettes.ImageOf(LookOf(kCatalog - 1)).usable());

  vignettes.Release();
  CHECK(counts.studios_alive == 0);
  CHECK(counts.alive == 0);
  CHECK(vignettes.held() == 0);
}
