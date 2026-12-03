#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "ro/render/actor_sprite.h"
#include "ro/render/sprite_renderer.h"
#include "ro/render/water_depth_map.h"

namespace ro::render {

// LES RIDES : des anneaux qui naissent sous qui se tient dans l'eau et
// s'élargissent en s'effaçant. Immobile, un corps en fait naître un de loin
// en loin ; en marche, un à chaque pas, et les anneaux laissés derrière lui
// tracent son sillage.
//
// Le client d'origine n'en a pas.
//
// Aucune dépendance à OpenGL : c'est l'état des anneaux, d'une image à la
// suivante, que la nappe peint ensuite. Le banc l'éprouve sans carte graphique.

// Ce que vit un anneau, de sa naissance à son effacement.
inline constexpr std::uint32_t kRippleLifetimeMs = 1600;
// L'intervalle entre deux anneaux d'un corps immobile.
inline constexpr std::uint32_t kRippleIdleIntervalMs = 1100;
// En unités du monde : le pas après lequel un corps en marche fait naître un
// anneau, et le rayon qu'atteint un anneau en fin de vie.
inline constexpr float kRippleTrailStep = 2.5F;
inline constexpr float kRippleMaxRadius = 7.0F;
// Les anneaux que la nappe peint au plus. Au-delà, les plus vieux cèdent.
inline constexpr std::size_t kMaxWaterRipples = 48;
// La profondeur d'eau sous les pieds, en unités du fichier, à partir de
// laquelle un corps est réputé dans l'eau.
inline constexpr float kRippleMinDepth = 0.5F;
// En pixels de sprite à l'échelle du corps : au-dessus de ses pieds, à partir
// de cette hauteur, le bas de ce qu'il peint ne touche plus l'eau. Il vole.
inline constexpr float kRippleAirborneLiftPixels = 10.0F;

struct WaterRipple {
  // Dans le repère du monde.
  float x = 0.0F;
  float z = 0.0F;
  std::uint32_t born_ms = 0;
};

class WaterRipples {
 public:
  // Avance à l'instant `now_ms` : les corps de `actors` qui se tiennent dans
  // l'eau de `depth_map` font naître leurs anneaux, et les anneaux trop vieux
  // ou hors de l'eau s'effacent — ceux d'une carte quittée comme les autres.
  //
  // Un corps se suit d'une image à l'autre par sa PROXIMITÉ : celui de l'image
  // d'avant le plus proche, à moins de `kRippleMatchRadius`. Un acteur sans
  // corps — un joueur caché, qui ne laisse que son ombre — ne ride rien, ni
  // un corps qui vole : voir `PaintedLiftPixels`.
  void Update(std::span<const DrawnActor> actors, const WaterDepthMap& depth_map,
              std::uint32_t now_ms);

  void Clear();

  [[nodiscard]] std::span<const WaterRipple> rings() const noexcept { return rings_; }

  // Ce que la nappe reçoit de chaque anneau à l'instant `now_ms` : sa position
  // dans le monde (x, z) et son âge, de 0 à la naissance à 1 en fin de vie.
  [[nodiscard]] std::vector<glm::vec3> Gathered(std::uint32_t now_ms) const;

  // De combien un corps se déplace au plus d'une image à l'autre pour rester
  // le même, en unités du monde. Large : à dix images par seconde, un corps
  // qui court en fait plus de deux.
  static constexpr float kRippleMatchRadius = 6.0F;

 private:
  struct Source {
    float x = 0.0F;
    float z = 0.0F;
    // Où, et quand le prochain, s'il ne bouge pas.
    float last_ring_x = 0.0F;
    float last_ring_z = 0.0F;
    std::uint32_t next_ring_ms = 0;
    bool seen = false;
  };

  void Spawn(Source& source, std::uint32_t now_ms);

  std::vector<Source> sources_;
  std::vector<WaterRipple> rings_;
  std::uint32_t last_now_ms_ = 0;
};

// LA HAUTEUR DU BAS DE CE QUE LE CORPS PEINT au-dessus de ses pieds, en pixels
// de sprite, à l'échelle du fichier : négative quand il descend plus bas
// qu'eux. Les calques sans image n'y comptent pas. Vide s'il ne peint rien.
//
// C'est ainsi qu'on reconnaît qui vole : rien ne le dit ailleurs, et un fantôme
// ou une sorcière sur son balai ont les pieds de leur sprite posés en l'air.
[[nodiscard]] std::optional<float> PaintedLiftPixels(const ComposedActor& body);

// La profondeur de l'eau en un point du monde, interpolée entre les quatre
// points de la grille qui l'entourent. NaN hors de la grille ou sur un trou.
[[nodiscard]] float WaterDepthAt(const WaterDepthMap& depth_map, float world_x, float world_z);

}  // namespace ro::render
