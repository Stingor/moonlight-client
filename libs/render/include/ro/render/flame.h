#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "ro/mapedit/flame_look.h"

namespace ro::render {

// ── LA FLAMME CALCULÉE ──────────────────────────────────────────────────────
//
// La flamme d'une torche ne se lit dans aucun fichier : sa forme, sa couleur et
// son mouvement se calculent par fragment, d'un bruit qui monte. Ce fichier
// porte ce qui ne dépend pas de la carte graphique — quel effet se dessine
// ainsi, la géométrie de son panneau, et la vie d'une flamme d'une image à
// l'autre. Le nuanceur vit dans `flame_renderer.h`.

// L'EFFET DES TORCHES. Ses nœuds gardent leur vie, leur semeur et leur
// porteur ; seul leur dessin est une flamme calculée, et ils ne lisent donc
// aucun sprite.
inline constexpr std::uint32_t kTorchEffect = 47;

[[nodiscard]] constexpr bool EffectIsDrawnAsFlame(std::uint32_t effect_id) noexcept {
  return effect_id == kTorchEffect;
}

// LA FLAMME AU REPOS, en pixels de sprite à l'échelle un — sept par unité du
// monde, voir `kSpritePixelsPerWorldUnit`.
//
// 🔴 LES CARTES ONT POSÉ LEURS TORCHES POUR UNE FLAMME DE CETTE EMPREINTE : cent
// douze pixels de la base à la pointe, quarante-huit de large, la base cinq
// pixels SOUS le point du nœud et l'axe six pixels à sa gauche. Une flamme
// d'une autre empreinte quitterait sa vasque sur quatre mille cinq cents
// objets.
inline constexpr float kFlameHeightPixels = 112.0F;
inline constexpr float kFlameHalfWidthPixels = 24.0F;
inline constexpr float kFlameBaseDropPixels = 5.0F;
inline constexpr float kFlameAxisShiftPixels = -6.0F;

// 🔴 LA FLAMME EST UN VOLUME DEBOUT DANS LE MONDE, et non un panneau tourné vers
// l'écran : vue de haut elle est ronde, de biais elle garde sa profondeur. Le
// nuanceur la calcule le long de chaque rayon, dans une BOÎTE qui l'entoure.
//
// La boîte se mesure en HAUTEURS DE FLAMME autour du milieu de sa base. Elle
// déborde largement de la flamme, parce qu'elle porte aussi sa lueur, une
// sphère douce centrée un peu sous sa mi-hauteur.
//
// ⚠ UNE FLAMME RÉGLÉE TRAPUE DÉBORDERAIT CETTE LARGEUR : la boîte s'élargit
// alors à `kFlameBoxHalfWidths` de ses demi-largeurs, la place que sa
// turbulence et son balancement réclament.
inline constexpr float kFlameBoxHalfWidth = 1.5F;
inline constexpr float kFlameBoxHalfWidths = 4.0F;
inline constexpr float kFlameBoxBelowBase = 1.05F;
inline constexpr float kFlameBoxAboveBase = 1.95F;

// DEBOUT, UNE FLAMME SE RACCOURCIT À L'ÉCRAN d'autant que la caméra plonge, là
// où le sprite d'origine se tenait face à elle : elle gagne cette part de
// hauteur pour garder sa taille sous la caméra du jeu.
inline constexpr float kFlameStandingStretch = 1.3F;

// LA DEMI-LARGEUR D'UNE FLAMME AINSI RÉGLÉE, en hauteurs de la même flamme :
// celle de la flamme ordinaire, que la carrure élargit et l'élancement amincit.
[[nodiscard]] float FlameHalfWidthRatio(const mapedit::FlameLook& look);

// UNE FLAMME À PEINDRE.
struct DrawnFlame {
  // Le point du nœud, dans notre repère : celui dont le panneau se mesure.
  glm::vec3 anchor{0.0F, 0.0F, 0.0F};
  // L'échelle du nœud — le premier paramètre de l'objet du RSW pour une torche
  // de carte. Elle règle la taille, et le caractère : une petite flamme est
  // calme comme celle d'une bougie, une grande s'agite.
  float scale = 1.0F;
  // DE ZÉRO, ÉTEINTE, À UN, PLEINE : une flamme qui prend ou qui meurt est plus
  // courte, plus étroite et plus pâle.
  float strength = 1.0F;
  // CE QUI DISTINGUE DEUX FLAMMES : sans elle, toutes les torches d'un couloir
  // battraient ensemble.
  std::uint32_t seed = 0;
  // L'HEURE DE LA FLAMME, en secondes : le bruit monte avec elle.
  double clock_seconds = 0.0;
  // Si le brouillard de la carte la prend.
  bool fogged = true;
  // CE QUE L'ÉDITEUR EN A FAIT : sa forme, sa couleur, ses braises.
  mapedit::FlameLook look;
};

// LE VOLUME D'UNE FLAMME DANS LE MONDE : le milieu de sa base, sa hauteur en
// unités du monde, et la demi-largeur de sa boîte en hauteurs de flamme.
struct FlameVolume {
  glm::vec3 base{0.0F, 0.0F, 0.0F};
  float height = 0.0F;
  float box_half_width = kFlameBoxHalfWidth;
  // La demi-largeur de la flamme elle-même, en hauteurs de flamme debout.
  float half_width = 0.0F;
};

// Le volume d'une flamme dressée au point `anchor` du nœud, à cette échelle et à
// ce réglage.
//
// 🔴 SA BASE TOMBE OÙ LE SPRITE D'ORIGINE POSAIT LA SIENNE sous la caméra du
// jeu : cinq pixels sous le nœud, six à sa gauche — la gauche de l'écran à son
// cap de départ, l'ouest du monde. Les torches des cartes ont été posées pour
// elle.
//
// ⚠ LA BASE NE BOUGE PAS QUAND L'ÉLANCEMENT CHANGE : la flamme grandit vers le
// haut, et reste dans sa vasque.
[[nodiscard]] FlameVolume FlameVolumeOf(glm::vec3 anchor, float scale,
                                        const mapedit::FlameLook& look = {});

// LE RÉGLAGE D'UNE FLAMME POSÉE À UNE PLACE : de quoi le retrouver depuis le
// nœud qui y brûle.
struct PlacedFlameLook {
  glm::vec3 position{0.0F, 0.0F, 0.0F};
  mapedit::FlameLook look;
};

// LA GRAINE D'UNE FLAMME POSÉE LÀ : la même à chaque image et à chaque semis,
// une autre pour la torche voisine.
[[nodiscard]] std::uint32_t FlameSeedAt(glm::vec3 anchor);

// L'ALLURE D'UNE FLAMME DE CETTE ÉCHELLE : de combien son heure avance par
// seconde. Une petite flamme bat plus vite qu'une grande.
[[nodiscard]] float FlamePace(float scale);

// CE QU'UN NŒUD VIVANT DEMANDE À UNE IMAGE : une flamme allumée là.
struct BurningFlame {
  glm::vec3 anchor{0.0F, 0.0F, 0.0F};
  float scale = 1.0F;
  // L'acteur qui la porte, zéro pour une flamme posée.
  std::uint32_t bearer_id = 0;
  bool fogged = true;
  mapedit::FlameLook look;
};

// UNE FLAMME NE S'ALLUME NI NE S'ÉTEINT D'UN COUP : elle prend en
// `kFlameKindleSeconds`, et meurt en `kFlameDieDownSeconds`.
inline constexpr float kFlameKindleSeconds = 0.35F;
inline constexpr float kFlameDieDownSeconds = 0.6F;
// ET UNE FLAMME POSÉE TIENT ENCORE UN MOMENT sans nœud pour la nourrir.
//
// 🔴 C'EST CE QUI LA GARDE ALLUMÉE ENTRE DEUX SEMIS. Le semeur d'une carte
// relance l'effet à sa cadence, et le nœud vit deux cent cinquante tics : une
// torche semée tous les deux cent quatre-vingts pas — il y en a — resterait
// éteinte une demi-seconde à chaque tour. Une flamme PORTÉE ne tient pas : son
// porteur parti, elle resterait en l'air.
inline constexpr std::uint32_t kFlameLingerMs = 700;

// À moins de cet écart, en unités du monde, deux demandes désignent la même
// flamme : les semis successifs d'un même semeur tombent au même point.
inline constexpr float kFlameSamePlaceWorld = 0.25F;

// LES FLAMMES ALLUMÉES, d'une image à l'autre.
//
// Les nœuds disent où une flamme brûle ; ceci en fait UNE flamme par endroit,
// qui prend, tient et meurt. Deux nœuds au même point — le semis suivant naît
// avant que le précédent ne meure — ne font qu'une flamme.
class LitFlames {
 public:
  // Ce que les nœuds vivants demandent à l'instant `now_ms`.
  void Step(std::span<const BurningFlame> burning, std::uint32_t now_ms);

  // Les flammes à peindre depuis le dernier `Step`.
  [[nodiscard]] std::span<const DrawnFlame> drawn() const noexcept { return drawn_; }

  // Tout s'éteint sur-le-champ : la carte change.
  void Clear();
  // Le monde se déplace, et les flammes posées avec lui.
  void Shift(glm::vec3 world_delta);

 private:
  struct Ember {
    DrawnFlame flame;
    std::uint32_t bearer_id = 0;
    // Le dernier instant où un nœud l'a nourrie.
    std::uint32_t fed_ms = 0;
    bool fed = false;
  };

  [[nodiscard]] Ember* Find(const BurningFlame& asked);

  std::vector<Ember> embers_;
  std::vector<DrawnFlame> drawn_;
  std::uint32_t last_ms_ = 0;
  bool started_ = false;
};

}  // namespace ro::render
