#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "ro/render/sprite_renderer.h"
#include "ro/vfs/footprints.h"

namespace ro::render {

// CE QUI MARQUE LA NEIGE, et ce qu'un sort de froid pose au sol. Chaque marque a sa
// place, son âge et sa fin : la carte se relit après un détour, et rien ne se perd
// quand la caméra s'éloigne.
enum class GroundMarkKind : std::uint8_t {
  // Un pas, ou l'impact d'un sort : la neige est tassée.
  kPress,
  // Le feu : la neige a fondu jusqu'au sol.
  kMelt,
  // Un glaçon.
  kIce,
  // La neige qu'un sort dépose, même sans météo.
  kFrost,
};
inline constexpr std::size_t kGroundMarkKinds = 4;

struct GroundMark {
  GroundMarkKind kind = GroundMarkKind::kPress;
  // Dans le repère du monde : (x, z), et la direction de sa longueur, en radians.
  glm::vec2 place{0.0F};
  float turn = 0.0F;
  // Ses demi-côtés, en unités du monde : la longueur, puis la largeur.
  glm::vec2 half_size{1.0F};
  // Un instant à venir la fait naître plus tard.
  // Négatif : née avant que l'horloge du client ne parte, dit par le serveur.
  std::int64_t born_ms = 0;
};

// CE QUE DURE chaque sorte de marque, et le temps qu'elle met à paraître.
[[nodiscard]] std::uint32_t GroundMarkLifeMs(GroundMarkKind kind) noexcept;
// Sa force à l'instant `now_ms`, de zéro à un.
[[nodiscard]] float GroundMarkStrength(const GroundMark& mark, std::uint32_t now_ms) noexcept;
// Vrai pour ce qu'un sort de froid pose, et que la pluie fond : sa neige, un glaçon.
[[nodiscard]] bool IsColdMark(GroundMarkKind kind) noexcept;

class GroundMarks {
 public:
  // Au-delà, les plus vieilles cèdent.
  static constexpr std::size_t kMost = 12000;

  void Add(const GroundMark& mark);
  // Retire les marques finies.
  void Expire(std::uint32_t now_ms);
  // LA PLUIE FOND CE QU'UN SORT DE FROID A POSÉ, à la mesure dont elle chasse la neige
  // qui tient : voir `kRainMeltFactor`. Les marques froides vieillissent d'autant plus
  // vite. À appeler à chaque image ; `rain`, de zéro à un, est l'averse du moment.
  void MeltInRain(float rain, std::uint32_t now_ms);
  // Il pleuvait déjà depuis `from_ms` quand le client l'a appris.
  void RecallRain(std::int64_t from_ms);
  // CE QUE LA DERNIÈRE AVERSE A DÉJÀ VIEILLI une marque froide née en `born_ms`, que le
  // serveur redit avec son seul âge : sans cela, une neige fondue reparaîtrait.
  [[nodiscard]] std::int64_t MeltedSince(std::int64_t born_ms) const noexcept;
  void Clear() { marks_.clear(); }

  // LES FEUX QUI BRÛLENT à cette image, tous : la neige fond peu à peu autour de celui
  // qui prend, et revient autour de celui qui s'éteint. Ceux du premier appel brûlaient
  // déjà.
  void WarmBy(std::span<const GroundMark> melts, std::uint32_t now_ms);
  void ForgetFires() { fires_.reset(); }
  // Vrai quand un feu a chauffé le sol. Il ne se voit que sur la neige ou la glace.
  [[nodiscard]] bool has_fires() const noexcept { return fires_.has_value() && !fires_->empty(); }
  // `use(marque, force)` pour chaque feu.
  template <typename Use>
  void EachFire(const Use& use) const {
    if (fires_.has_value()) {
      for (const auto& [place, fire] : *fires_) {
        use(fire.melt, fire.warmth);
      }
    }
  }

  [[nodiscard]] std::span<const GroundMark> all() const noexcept { return marks_; }
  // Vrai quand un sort a posé de la neige ou un glaçon : ils se voient sans météo.
  [[nodiscard]] bool has_cold() const noexcept;

 private:
  std::vector<GroundMark> marks_;
  // La dernière averse, de son début à la dernière image où il pleuvait.
  std::int64_t rain_from_ms_ = 0;
  std::int64_t rain_until_ms_ = 0;
  bool raining_ = false;
  std::optional<std::uint32_t> melted_ms_;
  struct Fire {
    GroundMark melt;
    // De zéro, le sol est froid, à un, la neige a fondu.
    float warmth = 0.0F;
    bool burning = true;
  };
  // Par place, à l'unité près : une torche et sa flamme n'en font qu'un.
  std::optional<std::map<std::pair<int, int>, Fire>> fires_;
  std::uint32_t warmed_ms_ = 0;
};

// LA FONTE AUTOUR D'UN FEU — une torche, un brasero — de cette échelle, à `height`
// unités au-dessus du sol. Rien d'un feu trop haut pour chauffer le sol.
[[nodiscard]] std::optional<GroundMark> FireMelt(glm::vec2 place, float scale, float height);

// POSE UNE FOULÉE en `place`, vers `way`, unitaire, à l'allure et à la taille que dit
// `print`. `left` alterne d'une foulée à l'autre.
void LayStride(const vfs::Footprint& print, glm::vec2 place, glm::vec2 way, bool left,
               std::int64_t born_ms, GroundMarks& into);
// La distance d'une foulée à la suivante, en unités du monde.
[[nodiscard]] float StrideLength(const vfs::Footprint& print);

// UN PAS QUE LE SERVEUR A RETENU : les foulées qui traversent la case `place`.
void LayRememberedStep(const vfs::Footprint& print, glm::vec2 place, glm::vec2 way,
                       std::int64_t born_ms, GroundMarks& into);

// LES PAS DE CEUX QUI MARCHENT, chacun à son allure : voir `vfs::FootprintTable`. Ce
// qui vole n'en laisse pas, même quand la table l'ignore, et qui reste sur place non
// plus.
//
// Un corps se suit d'une image à l'autre par sa proximité, comme celui qui ride
// l'eau : voir `WaterRipples`.
class StepTracker {
 public:
  // `print_of` rend la trace du corps de ce rang.
  using PrintOf = std::function<vfs::Footprint(std::size_t rank)>;
  void Update(std::span<const DrawnActor> bodies, const PrintOf& print_of, std::uint32_t now_ms,
              GroundMarks& into);
  void Clear() { walkers_.clear(); }

 private:
  struct Walker {
    glm::vec2 place{0.0F};
    glm::vec2 last_step{0.0F};
    bool left = false;
    bool seen = false;
  };
  std::vector<Walker> walkers_;
};

// CE QU'UN SORT FAIT AU SOL : sa sorte, et son rayon en cases — autour de ce qu'il
// touche, et autour de la case visée. Zéro : rien de ce côté.
struct SkillGroundMark {
  GroundMarkKind kind = GroundMarkKind::kPress;
  float struck_cells = 0.0F;
  float aimed_cells = 0.0F;
  // Ce que met le sort à toucher la case visée : un météore s'annonce avant sa chute.
  std::uint32_t aimed_delay_ms = 0;
};
// Un sort que rien ne nomme tasse un peu la neige sous ce qu'il frappe.
[[nodiscard]] SkillGroundMark SkillGroundMarkOf(std::uint16_t skill_id) noexcept;
// Vrai pour une unité au sol qui brûle : un mur de feu, un volcan. Elle garde sa
// case fondue tant qu'elle est là.
[[nodiscard]] bool GroundUnitBurns(std::uint32_t unit_id) noexcept;

// POSE LES MARQUES D'UN SORT en un point : la neige de Storm Gust et ses glaçons,
// la fonte d'un feu, le cratère d'un choc. `seed` disperse les glaçons, toujours
// les mêmes pour le même sort au même instant.
void LaySkillMark(GroundMarkKind kind, float radius_cells, glm::vec2 place, std::int64_t born_ms,
                  std::uint32_t seed, GroundMarks& into);

}  // namespace ro::render
