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
//   · une cape se peint de dos, de trois quarts ; une coiffe de face ;
//   · le corps seul — un costume qui n'a qu'un effet — se peint comme un
//     autre look, de face, et garde son cadrage pour l'effet ;
//   · un pantin animé posé suit l'horloge, décalée selon son sprite, au plus
//     `kAnimatedRepaintsPerFrame` par image et à tour de rôle ; celui d'un
//     atelier parti se repeint au lieu de s'animer ;
//   · l'instant passé à sa toile est l'horloge décalée réduite en entier à
//     son tour : juste à la milliseconde après des jours, et au rebouclage.

#include "items/armory_look_vignettes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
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
  // Les toiles faites dorénavant s'animent : chaque `Animate` rend une image
  // neuve, et l'instant demandé se note.
  bool animate = false;
  int animations = 0;
  std::vector<float> animated_ms;
  // Le tour des toiles animées. Plus long que tout décalage des essais qui ne
  // le changent pas : l'instant y vaut l'horloge décalée.
  std::uint32_t loop_ms = 1000000;
};

// Le cadrage que rend toute toile d'essai peinte.
constexpr float kFramingScale = 1.5F;

class CountingCanvas final : public ArmoryMannequinCanvas {
 public:
  CountingCanvas(CanvasCounts& counts, int canvas_no, std::size_t direction)
      : counts_(counts), canvas_no_(canvas_no), direction_(direction), animated_(counts.animate) {
    ++counts_.alive;
  }
  ~CountingCanvas() override { --counts_.alive; }
  CountingCanvas(const CountingCanvas&) = delete;
  CountingCanvas& operator=(const CountingCanvas&) = delete;
  CountingCanvas(CountingCanvas&&) = delete;
  CountingCanvas& operator=(CountingCanvas&&) = delete;

  [[nodiscard]] ro::ui::SkinImage Paint(const ActorLook& look) override {
    ++counts_.paints;
    counts_.last = look;
    counts_.last_direction = direction_;
    return Image();
  }

  [[nodiscard]] ro::ui::SkinImage Animate(float elapsed_ms) override {
    ++counts_.animations;
    counts_.animated_ms.push_back(elapsed_ms);
    ++frames_;
    return Image();
  }
  [[nodiscard]] bool animated() const noexcept override { return animated_; }
  [[nodiscard]] std::uint32_t loop_ms() const noexcept override {
    return animated_ ? counts_.loop_ms : 0;
  }
  [[nodiscard]] ro::render::VignetteFraming framing() const noexcept override {
    return ro::render::VignetteFraming{.scale = kFramingScale};
  }

 private:
  // Une image par toile et par image d'animation.
  [[nodiscard]] ro::ui::SkinImage Image() const {
    constexpr float kWidth = 96.0F;
    constexpr float kHeight = 128.0F;
    constexpr int kFramesPerCanvas = 100000;
    return ro::ui::SkinImage{
        .id = static_cast<ImTextureID>(canvas_no_ + kFramesPerCanvas * frames_),
        .width = kWidth,
        .height = kHeight};
  }

  CanvasCounts& counts_;
  int canvas_no_ = 0;
  std::size_t direction_ = 0;
  bool animated_ = false;
  int frames_ = 0;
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

  // Sans sprite, rien ne change : le corps seul, qui porte l'effet de chapeau
  // d'un costume qui n'a que lui.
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
  // Deux objets du même sprite : la même clé, dessinée deux fois.
  const std::vector<ArmoryLookSprite> drawn = {hat, hat, other, wings};

  vignettes.Refresh(&body, true, drawn);
  CHECK(counts.paints == 1);
  CHECK(vignettes.ImageOf(hat).usable());
  CHECK_FALSE(vignettes.ImageOf(other).usable());
  CHECK(counts.last.headgears[kTopRank] == kHatSprite);
  CHECK(counts.last_direction == moonclient::kArmoryMannequinFacing);
  vignettes.Refresh(&body, true, drawn);
  vignettes.Refresh(&body, true, drawn);
  // Le même sprite en coiffe et en cape fait deux looks.
  CHECK(counts.paints == 3);
  CHECK(vignettes.held() == 3);
  CHECK(counts.last.robe == kHatSprite);
  CHECK(counts.last_direction == moonclient::kArmoryLookGarmentDirection);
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

TEST_CASE("Pantins des looks : le corps seul d'un costume à effet se peint, cadré",
          "[app][armory][looks]") {
  CanvasCounts counts;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  const ArmoryLookSprite bare{.slot = ArmoryLookSlot::kHead, .sprite = 0};
  const ArmoryLookSprite hat{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite};
  CHECK_FALSE(vignettes.FramingOf(bare).usable());
  const std::vector<ArmoryLookSprite> drawn = {bare};
  vignettes.Refresh(&body, true, drawn);
  CHECK(counts.paints == 1);
  CHECK(vignettes.ImageOf(bare).usable());
  CHECK(moonclient::SameArmoryMannequinLook(counts.last, body));
  CHECK(counts.last_direction == moonclient::kArmoryMannequinFacing);
  // Le cadrage de la toile reste, pour poser l'effet sur le pantin.
  CHECK(vignettes.FramingOf(bare).scale == kFramingScale);
  CHECK_FALSE(vignettes.FramingOf(hat).usable());
  // Une toile qui ne s'anime pas ne s'anime jamais.
  vignettes.Refresh(&body, true, drawn);
  CHECK(counts.animations == 0);
  CHECK(counts.paints == 1);
}

TEST_CASE("Pantins des looks : les pantins animés posés s'animent, décalés, à tour de rôle",
          "[app][armory][looks]") {
  CanvasCounts counts;
  counts.animate = true;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  constexpr std::size_t kBeyondCap = 4;
  const std::size_t looks = ArmoryLookVignettes::kAnimatedRepaintsPerFrame + kBeyondCap;
  std::vector<ArmoryLookSprite> drawn;
  for (std::size_t rank = 0; rank < looks; ++rank) {
    drawn.push_back(LookOf(static_cast<int>(rank)));
  }
  for (std::size_t frame = 0; frame < looks; ++frame) {
    vignettes.Refresh(&body, true, drawn);
  }
  REQUIRE(std::ranges::all_of(drawn, [&vignettes](const ArmoryLookSprite& look) {
    return vignettes.ImageOf(look).usable();
  }));
  const int paints = counts.paints;

  // DEUX IMAGES : la limite à chacune, et chaque pantin à son tour.
  constexpr std::uint32_t kNowMs = 1000;
  std::vector<std::uint32_t> sprites_animated;
  const auto note_sprites = [&counts, &sprites_animated](std::uint32_t now_ms) {
    for (const float elapsed_ms : counts.animated_ms) {
      // L'HORLOGE DE CHAQUE PANTIN EST DÉCALÉE selon son sprite.
      const auto shift_ms = static_cast<std::uint32_t>(elapsed_ms) - now_ms;
      CHECK(shift_ms % ArmoryLookVignettes::kAnimationPhaseMsPerSprite == 0);
      sprites_animated.push_back(shift_ms / ArmoryLookVignettes::kAnimationPhaseMsPerSprite);
    }
    counts.animated_ms.clear();
  };
  counts.animated_ms.clear();
  const ro::ui::SkinImage before = vignettes.ImageOf(drawn[0]);
  vignettes.Refresh(&body, true, drawn, kNowMs);
  CHECK(vignettes.animated_last_frame() == ArmoryLookVignettes::kAnimatedRepaintsPerFrame);
  CHECK(vignettes.ImageOf(drawn[0]).id != before.id);
  note_sprites(kNowMs);
  vignettes.Refresh(&body, true, drawn, kNowMs + 1);
  CHECK(vignettes.animated_last_frame() == ArmoryLookVignettes::kAnimatedRepaintsPerFrame);
  note_sprites(kNowMs + 1);
  CHECK(std::ranges::all_of(drawn, [&sprites_animated](const ArmoryLookSprite& look) {
    return std::ranges::find(sprites_animated, look.sprite) != sprites_animated.end();
  }));
  // S'animer n'est pas se repeindre.
  CHECK(counts.paints == paints);

  // SEUL CE QUI SE VOIT S'ANIME, et rien quand l'onglet est caché.
  vignettes.Refresh(&body, true, std::span(drawn.data(), 1), kNowMs);
  CHECK(vignettes.animated_last_frame() == 1);
  vignettes.Refresh(&body, false, drawn, kNowMs);
  CHECK(vignettes.animated_last_frame() == 0);
}

TEST_CASE(
    "Pantins des looks : l'horloge se réduit en entier au tour, après des jours comme au "
    "rebouclage",
    "[app][armory][looks]") {
  CanvasCounts counts;
  counts.animate = true;
  constexpr std::uint32_t kLoopMs = 1152;
  counts.loop_ms = kLoopMs;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  const ArmoryLookSprite hat{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite};
  const std::array<ArmoryLookSprite, 1> drawn = {hat};
  vignettes.Refresh(&body, true, drawn);
  REQUIRE(vignettes.ImageOf(hat).usable());
  const std::uint64_t shift_ms =
      std::uint64_t{kHatSprite} * ArmoryLookVignettes::kAnimationPhaseMsPerSprite;
  const auto phase_at = [&](std::uint32_t now_ms) {
    counts.animated_ms.clear();
    vignettes.Refresh(&body, true, drawn, now_ms);
    REQUIRE(counts.animated_ms.size() == 1);
    return counts.animated_ms.front();
  };
  const auto expected_at = [&](std::uint32_t now_ms) {
    return static_cast<float>((std::uint64_t{now_ms} + shift_ms) % kLoopMs);
  };

  // TROIS JOURS DE SÉANCE : chaque milliseconde compte encore.
  constexpr std::uint32_t kThreeDaysMs = 3U * 24U * 60U * 60U * 1000U;
  for (std::uint32_t step_ms = 0; step_ms < 3; ++step_ms) {
    CHECK(phase_at(kThreeDaysMs + step_ms) == expected_at(kThreeDaysMs + step_ms));
  }

  // AU REBOUCLAGE : l'horloge décalée dépasserait 32 bits, la phase reste
  // celle de sa vraie valeur, dans le tour.
  constexpr std::uint32_t kBeforeWrapMs = std::numeric_limits<std::uint32_t>::max() - 2;
  REQUIRE(std::uint64_t{kBeforeWrapMs} + shift_ms > std::numeric_limits<std::uint32_t>::max());
  const float wrapped_ms = phase_at(kBeforeWrapMs);
  CHECK(wrapped_ms == expected_at(kBeforeWrapMs));
  CHECK(wrapped_ms < static_cast<float>(kLoopMs));
}

namespace {

// Les peintures de la coiffe `kHatSprite`, posée à chaque image avec un
// autre look neuf, le temps qu'un atelier s'use et qu'un autre naisse.
[[nodiscard]] int HatPaintsAcrossStudios(bool animate) {
  CanvasCounts counts;
  counts.animate = animate;
  ArmoryLookVignettes vignettes;
  SeeCounting(vignettes, counts);
  const ActorLook body = Body();
  const ArmoryLookSprite hat{.slot = ArmoryLookSlot::kHead, .sprite = kHatSprite};
  // L'atelier usé part à l'image qui suit sa dernière peinture ; le suivant
  // naît à celle d'après.
  constexpr std::size_t kFramesPastStudio = 3;
  int hat_paints = 0;
  for (std::size_t frame = 0; frame < ArmoryLookVignettes::kPaintsPerStudio + kFramesPastStudio;
       ++frame) {
    const std::array<ArmoryLookSprite, 2> drawn = {hat, LookOf(static_cast<int>(frame))};
    const int paints = counts.paints;
    vignettes.Refresh(&body, true, drawn);
    if (counts.paints != paints && counts.last.headgears[kTopRank] == kHatSprite) {
      ++hat_paints;
    }
  }
  CHECK(vignettes.studios() == 2);
  return hat_paints;
}

}  // namespace

TEST_CASE("Pantins des looks : un pantin animé d'un atelier parti se repeint",
          "[app][armory][looks]") {
  // Figé, son image reste juste ; animé, sa toile ne peut plus peindre.
  CHECK(HatPaintsAcrossStudios(false) == 1);
  CHECK(HatPaintsAcrossStudios(true) == 2);
}
