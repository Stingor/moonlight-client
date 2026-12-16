#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/effect_mirror.h"
#include "ro/render/gl_program.h"
#include "ro/render/gl_texture.h"
#include "ro/render/point_lights.h"
#include "ro/render/scene_fog.h"
#include "ro/render/shore_foam.h"
#include "ro/render/water_plane.h"

namespace ro::render {

class WaterEffectMirror;
class WaterSceneCopy;

// Dessine la nappe d'eau d'une carte.
//
// Il reçoit un maillage déjà construit et des images déjà décodées : il ne lit
// aucun fichier et ne connaît ni le VFS ni les formats de carte — comme le
// renderer de terrain, et pour la même raison.
//
// 🔴 IL SE DESSINE APRÈS LE TERRAIN ET LE DÉCOR, jamais avant : la nappe est
// TRANSPARENTE, et ce qu'elle voile doit déjà être là. Il n'écrit pas dans le
// tampon de profondeur — deux nappes qui se recouvrent doivent se mélanger,
// pas se masquer.
//
// 🔴 ET APRÈS LES CORPS ET LEURS OMBRES, dans une scène qui en porte. Le jeu
// peint ses corps en écrivant leur profondeur, PUIS ses cellules d'eau en
// l'éprouvant : la nappe passe devant la part d'un corps qui est sous sa
// surface, et c'est ce qui met les pieds dans l'eau. Un pixel de corps trop
// transparent pour écrire sa profondeur en prend la teinte entière.
class WaterRenderer {
 public:
  WaterRenderer();
  WaterRenderer(const WaterRenderer&) = delete;
  WaterRenderer& operator=(const WaterRenderer&) = delete;
  WaterRenderer(WaterRenderer&& other) noexcept;
  WaterRenderer& operator=(WaterRenderer&& other) noexcept;
  ~WaterRenderer();

  [[nodiscard]] static core::Result<WaterRenderer> Create();

  // Téléverse la nappe, son écume et ses animations.
  //
  // Une animation dont il manque des images se dessine quand même, avec ce
  // qu'elle a : une eau figée vaut mieux qu'un trou dans la carte.
  //
  // ⚠ L'ÉCUME N'EST PAS FACULTATIVE ICI : une carte sans rivage en passe une
  // vide, sans quoi elle garderait l'écume de la carte d'avant.
  [[nodiscard]] core::Result<void> Upload(const WaterPlane& plane, const ShoreFoam& shore_foam,
                                          const std::vector<WaterAnimation>& animations);

  // Téléverse l'écume seule, quand le sol a changé sous une nappe qui reste.
  [[nodiscard]] core::Result<void> UploadShoreFoam(const ShoreFoam& shore_foam);

  // L'écume du rivage se dessine-t-elle ? Oui par défaut. Le réglage du joueur
  // se pose à chaque image, avant `Draw`.
  void set_shore_foam_shown(bool shown) noexcept { shore_foam_shown_ = shown; }
  // La nappe prend-elle sa teinte et sa transparence de la profondeur ? Oui
  // par défaut ; sinon l'opacité unique du client. Se pose comme l'écume.
  void set_depth_tint_shown(bool shown) noexcept { depth_tint_shown_ = shown; }
  // L'intensité des reflets, de zéro (aucun, par défaut) à un : voir
  // `ro/render/water_reflection.h`. Se pose comme l'écume. Ils ne se peignent
  // que dans la cible de la scène, la seule dont la profondeur se copie.
  void set_reflection(float strength) noexcept { reflection_ = strength; }
  // LA LAVE ÉCLAIRE-T-ELLE ? Oui par défaut : elle garde son éclat la nuit et
  // entre dans le halo des effets, et `LavaLightAt` rend sa lueur. Sinon elle
  // se peint comme le client la peint. Se pose comme l'écume. Voir
  // `ro/render/lava_glow.h`.
  void set_lava_glow_shown(bool shown) noexcept { lava_glow_shown_ = shown; }
  // LA LUEUR DE LA LAVE à l'âge `elapsed_ms` de la scène, à joindre aux
  // lumières de l'image : `PointLightSet::lava`. Vide sans lave, ou quand elle
  // n'éclaire pas.
  [[nodiscard]] LavaLight LavaLightAt(std::uint32_t elapsed_ms) const;

  // `elapsed_ms` est l'âge de la scène : il décide de l'image montrée et de la
  // phase de la houle. `sky_light` : ce que l'heure et la nuit de la carte
  // laissent de la lumière, canal par canal — `SceneLight::tint × daylight`,
  // le facteur qui assombrit le sol ; un en plein jour. `ripples` : les
  // anneaux de `WaterRipples::Gathered`, aucun par défaut ; au-delà de
  // `kMaxWaterRipples`, les suivants ne se peignent pas. `mirrored_effects`
  // peint les effets que la nappe reflète ; il ne s'appelle que quand les
  // reflets se peignent. Sans nappe, ne dessine rien.
  void Draw(const Camera& camera, float aspect_ratio, std::uint32_t elapsed_ms,
            const SceneFog& fog = SceneFog(), const glm::vec3& sky_light = glm::vec3(1.0F),
            std::span<const glm::vec3> ripples = {},
            const MirroredEffectsPaint& mirrored_effects = {}) const;

  [[nodiscard]] bool empty() const noexcept { return zones_.empty(); }

 private:
  // Les images d'un type, déjà sur la carte graphique.
  struct UploadedAnimation {
    std::int32_t type = 0;
    std::vector<GlTexture> frames;
    // Leur lueur, nulle pour une eau : voir `LavaGlowOf`.
    LavaGlow glow;
  };

  [[nodiscard]] const GlTexture* FrameOf(std::int32_t type, int frame) const;
  // La lueur des images du type `type` : une lave quand elle n'est pas nulle.
  [[nodiscard]] LavaGlow GlowOf(std::int32_t type) const;

  [[nodiscard]] static core::Result<GlProgram> LinkShoreFoamProgram();

  // Dessine l'écume, l'état de mélange de la nappe déjà posé. Voir
  // water_renderer_foam.cpp.
  void DrawShoreFoam(const glm::mat4& view_projection, std::uint32_t elapsed_ms,
                     const SceneFog& fog, const glm::vec3& sky_light) const;

  GlProgram program_;
  std::vector<UploadedAnimation> animations_;
  std::vector<WaterZoneMesh> zones_;
  unsigned int vertex_array_ = 0;
  unsigned int vertex_buffer_ = 0;

  GlProgram foam_program_;
  std::vector<ShoreFoamZone> foam_zones_;
  unsigned int foam_vertex_array_ = 0;
  unsigned int foam_vertex_buffer_ = 0;
  bool shore_foam_shown_ = true;

  // LA GRILLE DES PROFONDEURS sur la carte graphique, et son emprise en points.
  // Elle vient avec l'écume : voir `ShoreFoam::depth_map`.
  struct DepthTint {
    GlTexture texture;
    glm::vec2 first{0.0F};
    glm::vec2 size{0.0F};
    float row_zero_z = 0.0F;
  };
  DepthTint depth_tint_;
  bool depth_tint_shown_ = true;

  // LA GRILLE DE LA LUEUR DE LA LAVE sur la carte graphique, et ce que les
  // nuanceurs en lisent. Elle vient avec l'écume : voir `ShoreFoam::lava_glow`.
  struct LavaTint {
    GlTexture texture;
    glm::vec4 box{0.0F};
    glm::vec2 levels{0.0F};
    glm::vec3 color{0.0F};
  };
  LavaTint lava_tint_;
  bool lava_glow_shown_ = true;

  // Les reflets relisent la scène copiée juste avant la nappe ; la copie se
  // refait à chaque `Draw`, d'où `mutable`.
  [[nodiscard]] bool PrepareReflection(const Camera& camera, float aspect_ratio,
                                       const glm::mat4& view_projection) const;
  float reflection_ = 0.0F;
  mutable std::unique_ptr<WaterSceneCopy> scene_copy_;

  // LES EFFETS RETOURNÉS, une image par niveau d'eau. Repeintes à chaque
  // `Draw`, avant la nappe.
  struct LevelMirror;
  void PaintEffectMirrors(const Camera& camera, const MirroredEffectsPaint& paint) const;
  // Lie l'image du niveau de `zone` ; faux quand aucun effet ne s'y reflète.
  [[nodiscard]] bool BindEffectMirror(const WaterZoneMesh& zone) const;
  mutable std::vector<LevelMirror> effect_mirrors_;
};

}  // namespace ro::render
