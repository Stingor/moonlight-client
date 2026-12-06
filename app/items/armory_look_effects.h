#pragma once

#include <array>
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
#include "ro/sim/armory.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/doll_overlay.h"
#include "ro/vfs/vfs.h"

namespace moonclient {

struct MapStage;

// LES EFFETS DE CHAPEAU DES PANTINS DE L'ARMURERIE : l'aura, la vague, la pluie
// qu'un costume montre en plus de son sprite, ou à sa place, posées sur son
// pantin — celui d'un look de l'album, ou celui d'un set, qui porte ceux de
// toutes ses pièces.
//
// 🔴 LE MÊME CHEMIN QUE L'APERÇU D'UNE PIÈCE : un `DollEffects` par pantin, qui
// fait vivre l'effet sur un porteur factice et le peint par un rappel de
// l'interface, autour de l'image du pantin. L'effet n'est donc pas une image :
// il vit, et s'anime de lui-même. Voir `DollEffects` et `ro::ui::DollOverlay`.
//
// ⚠ UN MOTEUR PAR PANTIN MONTRÉ : il ne porte qu'un ensemble d'effets à la
// fois. Seuls les pantins posés à l'image précédente en ont un, au plus
// `kMostPainters`, et il s'en crée au plus `kPaintersMadePerFrame` par image.
// Celui d'un pantin qui sort se repose, gardé en réserve un temps : voir
// `kSparePainters`. Tout se libère quand l'onglet ne se dessine plus.

// LES EFFETS QU'UN PANTIN PORTE, RANGÉS ET SANS DOUBLON, comme `DollEffects`
// les veut : un look en porte un, un set au plus un par emplacement.
class ArmoryWornEffects {
 public:
  static constexpr std::size_t kMostEffects = ro::sim::kArmorySetSlotCount;

  ArmoryWornEffects() = default;
  explicit ArmoryWornEffects(ro::sim::HatEffectId effect) noexcept { Add(effect); }

  // Range `effect` à sa place. Zéro, un doublon ou un effet de trop ne
  // change rien.
  void Add(ro::sim::HatEffectId effect) noexcept;

  [[nodiscard]] std::span<const ro::sim::HatEffectId> ids() const noexcept {
    return {ids_.data(), count_};
  }
  [[nodiscard]] bool empty() const noexcept { return count_ == 0; }

  friend bool operator==(const ArmoryWornEffects& left, const ArmoryWornEffects& right) noexcept;

 private:
  std::array<ro::sim::HatEffectId, kMostEffects> ids_{};
  std::size_t count_ = 0;
};

// CE QU'UN PEINTRE FAIT VIVRE À CETTE IMAGE.
struct ArmoryLookEffectPose {
  ArmoryWornEffects effects;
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
  // OUBLIE LES TEXTURES téléversées : le skin a changé, et un même chemin
  // désigne une autre image. ⚠ ENTRE DEUX IMAGES.
  virtual void ForgetTextures() = 0;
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
  // 🔴 LA RÉSERVE : un défilement fait sortir des pantins que le joueur, qui
  // cherche, ramène aussitôt. Un peintre neuf coûte sa naissance, et surtout
  // sa première avance, qui lit et téléverse l'effet : mesuré au banc en
  // Release (`--defile`), une image où un peintre naît coûte 14 ms en
  // moyenne, 27 au pire, contre 1,6 sans naissance. Le peintre d'un pantin
  // sorti se repose donc sans partir, ses textures gardées, au plus
  // `kSparePainters` — deux rangées de la grille — et au plus `kSpareMs` ;
  // un pantin qui revient le retrouve.
  static constexpr std::size_t kSparePainters = 16;
  static constexpr std::uint32_t kSpareMs = 3000;

  // UN PANTIN À EFFET POSÉ À L'IMAGE PRÉCÉDENTE.
  struct Drawn {
    // Le pantin : l'objet du look dans l'album, le numéro du set sur l'onglet
    // des sets. Une instance ne mêle jamais les deux.
    std::uint32_t key = 0;
    ArmoryLookEffectPose pose;
  };

  void SeePainterMaker(ArmoryLookEffectPainterMaker make) { make_ = std::move(make); }

  // UNE IMAGE. `tab_drawn` faux libère tout : l'onglet ne se dessine plus.
  // Chaque pantin de `drawn` qui a un peintre le fait vivre ; ceux qui n'en
  // ont pas en reçoivent un, dans l'ordre du dessin et dans la limite de
  // l'image. Un peintre dont le pantin n'est plus posé se repose en réserve,
  // et part au-delà de ses bornes : les plus anciens d'abord.
  void Refresh(bool tab_drawn, std::span<const Drawn> drawn, std::uint32_t now_ms);

  // Le rappel du pantin de cette clé à cette image, vide sans peintre.
  [[nodiscard]] ro::ui::DollOverlay OverlayOf(std::uint32_t key) const noexcept;

  void Release() noexcept;
  // LE SKIN A CHANGÉ : chaque peintre, réserve comprise, oublie ses textures.
  // Certaines images d'effet sont des icônes d'objet, que le skin remplace.
  void ForgetTextures();

  // Les peintres vivants, réserve comprise ; ceux de la réserve ; ceux qu'on
  // a créés depuis la naissance.
  [[nodiscard]] std::size_t held() const noexcept { return painters_.size(); }
  [[nodiscard]] std::size_t spare() const noexcept;
  [[nodiscard]] std::size_t made() const noexcept { return made_; }

 private:
  struct Held {
    std::uint32_t key = 0;
    std::unique_ptr<ArmoryLookEffectPainter> painter;
    ro::ui::DollOverlay overlay;
    // L'image où son pantin s'est posé pour la dernière fois, et celle où il
    // a vécu : un look posé deux fois ne vit qu'une fois par image.
    std::uint64_t drawn_frame = 0;
    std::uint64_t advanced_frame = 0;
    // L'instant où il s'est reposé, vide tant que son pantin se montre.
    std::optional<std::uint32_t> rested_ms;
  };

  // Les peintres des pantins sortis : au repos, puis partis au-delà des bornes
  // de la réserve.
  void RestUndrawn(std::uint32_t now_ms);

  ArmoryLookEffectPainterMaker make_;
  // Peu nombreux : on les parcourt.
  std::vector<Held> painters_;
  std::size_t made_ = 0;
  std::uint64_t frame_ = 0;
};

}  // namespace moonclient
