#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "ro/render/effect_dye.h"
#include "ro/render/sprite_vignette.h"
#include "ro/sim/actor.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/doll_overlay.h"
#include "ro/vfs/vfs.h"

namespace moonclient {

struct MapStage;

// LES EFFETS DE CHAPEAU DE L'ALBUM DES COSTUMES : l'aura, la vague, la pluie
// qu'un costume montre en plus de son sprite, ou à sa place, posées sur son
// pantin.
//
// 🔴 LE MÊME CHEMIN QUE L'APERÇU D'UNE PIÈCE : un `DollEffects` par pantin, qui
// fait vivre l'effet sur un porteur factice et le peint par un rappel de
// l'interface, autour de l'image du pantin. L'effet n'est donc pas une image :
// il vit, et s'anime de lui-même. Voir `DollEffects` et `ro::ui::DollOverlay`.
//
// ⚠ UN MOTEUR PAR PANTIN MONTRÉ : il ne porte qu'un ensemble d'effets à la
// fois. Seuls les pantins posés à l'image précédente en ont un, au plus
// `kMostPainters`, et il s'en crée au plus `kPaintersMadePerFrame` par image ;
// tout se libère quand l'onglet ne se dessine plus.

// CE QU'UN PEINTRE FAIT VIVRE À CETTE IMAGE.
struct ArmoryLookEffectPose {
  ro::sim::HatEffectId effect = 0;
  // Le cadrage du pantin dans sa boîte, celle des mannequins : voir
  // `ArmoryMannequinCanvas::framing`.
  ro::render::VignetteFraming framing;
  // La direction du .ACT que le pantin montre.
  std::size_t direction = 0;
  // La toile de l'effet déborde la boîte de tant de boîtes de chaque côté.
  // Zéro dans l'album : l'effet se coupe au bord de sa vignette.
  float margin_boxes = 0.0F;
  // La teinture de la silhouette, ou rien en couleur : voir
  // `ArmoryLookEffectDye`.
  std::optional<ro::render::EffectDye> dye;
};

// LA TEINTURE DE L'EFFET D'UN PANTIN À `colour` — zéro en silhouette, un en
// couleur, entre les deux pendant une révélation —, ou rien en couleur.
//
// 🔴 LA SILHOUETTE D'UN EFFET S'ASSOMBRIT : un effet additif sur le fond clair
// d'une vignette ne peut qu'éclaircir, et une version grise s'y perdrait. Sous
// la moitié du fondu, ses quads additifs se peignent donc en alpha, gris
// jusqu'au noir, comme le pantin qu'assombrit la teinte de silhouette.
[[nodiscard]] std::optional<ro::render::EffectDye> ArmoryLookEffectDye(float colour);

// LE PEINTRE DE L'EFFET D'UN PANTIN.
class ArmoryLookEffectPainter {
 public:
  ArmoryLookEffectPainter() = default;
  virtual ~ArmoryLookEffectPainter() = default;
  ArmoryLookEffectPainter(const ArmoryLookEffectPainter&) = delete;
  ArmoryLookEffectPainter& operator=(const ArmoryLookEffectPainter&) = delete;
  ArmoryLookEffectPainter(ArmoryLookEffectPainter&&) = delete;
  ArmoryLookEffectPainter& operator=(ArmoryLookEffectPainter&&) = delete;

  // FAIT VIVRE L'EFFET jusqu'à `now_ms` et rend le rappel qui le peindra
  // autour du pantin, à cette image ; vide quand rien ne se montre.
  [[nodiscard]] virtual ro::ui::DollOverlay Advance(const ArmoryLookEffectPose& pose,
                                                    std::uint32_t now_ms) = 0;
  // Oublie ce qui joue : le pantin n'est plus à l'écran.
  virtual void Rest() = 0;
};

using ArmoryLookEffectPainterMaker = std::function<std::unique_ptr<ArmoryLookEffectPainter>()>;

// LE PEINTRE DU JEU : un `DollEffects`, dont le porteur se tient sur la carte
// de `stage`, à la case du joueur de `world`. Rien ne se peint sans carte ni
// joueur. `vfs`, `world` et `stage` doivent vivre plus longtemps que lui.
[[nodiscard]] std::unique_ptr<ArmoryLookEffectPainter> MakeDollLookEffectPainter(
    ro::vfs::Vfs& vfs, const ro::sim::World& world, const std::optional<MapStage>& stage);

// LES PEINTRES DES PANTINS À EFFET.
class ArmoryLookEffects {
 public:
  // Un moteur d'effets naît avec ses programmes de dessin : un par image
  // borne ce que coûte une grille qui arrive.
  static constexpr std::size_t kPaintersMadePerFrame = 1;
  // UNE PAGE ENTIÈRE DE COSTUMES À EFFET, au plus. Une grille en montre
  // rarement plus de quelques-uns, une recherche peut en montrer une page.
  // Mesuré en Release au banc (`roc-cli armory looks-banc`), quarante peintres
  // coûtent 1,2 ms par image, et chacun environ 3,5 Mio : ses textures et ses
  // tables d'effet.
  static constexpr std::size_t kMostPainters = 40;

  // UN PANTIN À EFFET POSÉ À L'IMAGE PRÉCÉDENTE.
  struct Drawn {
    // Le look, tel que l'onglet le désigne.
    std::uint32_t item_id = 0;
    ArmoryLookEffectPose pose;
  };

  void SeePainterMaker(ArmoryLookEffectPainterMaker make) { make_ = std::move(make); }

  // UNE IMAGE. `tab_drawn` faux libère tout : l'onglet ne se dessine plus.
  // Chaque pantin de `drawn` qui a un peintre le fait vivre ; ceux qui n'en
  // ont pas en reçoivent un, dans l'ordre du dessin et dans la limite de
  // l'image. Un peintre dont le pantin n'est plus posé part.
  void Refresh(bool tab_drawn, std::span<const Drawn> drawn, std::uint32_t now_ms);

  // Le rappel du pantin de ce look à cette image, vide sans peintre.
  [[nodiscard]] ro::ui::DollOverlay OverlayOf(std::uint32_t item_id) const noexcept;

  void Release() noexcept;

  // Les peintres vivants, et ceux qu'on a créés depuis la naissance.
  [[nodiscard]] std::size_t held() const noexcept { return painters_.size(); }
  [[nodiscard]] std::size_t made() const noexcept { return made_; }

 private:
  struct Held {
    std::uint32_t item_id = 0;
    std::unique_ptr<ArmoryLookEffectPainter> painter;
    ro::ui::DollOverlay overlay;
  };

  ArmoryLookEffectPainterMaker make_;
  // Peu nombreux : on les parcourt.
  std::vector<Held> painters_;
  std::size_t made_ = 0;
};

}  // namespace moonclient
