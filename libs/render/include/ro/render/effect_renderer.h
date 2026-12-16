#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/effect_catalog.h"
#include "ro/render/effect_color_tally.h"
#include "ro/render/effect_dye.h"
#include "ro/render/effect_node_world.h"
#include "ro/render/effect_render_word.h"
#include "ro/render/effect_scene.h"
#include "ro/render/effect_screen_quad.h"
#include "ro/render/flame_renderer.h"
#include "ro/render/gl_program.h"
#include "ro/render/gl_texture.h"
#include "ro/render/point_lights.h"
#include "ro/render/scene_fog.h"
#include "ro/render/scene_light.h"
#include "ro/render/sun_shadow_map.h"

namespace ro::render {

// De combien l'ancre d'un effet se tient AU-DESSUS du point où il est joué, en
// pixels d'effet.
//
// Le repère d'un fichier n'a pas son ORIGINE au sol : c'est le centre d'un écran
// de six cent quarante sur quatre cent quatre-vingts (voir kStrOriginY), et le
// sol tombe plus bas. Le client relève donc l'ancre, de quatre-vingts pixels par
// défaut — la valeur que la mise à jour d'un fichier d'effet compare pour
// savoir si un effet en demande une autre.
//
// La donnée le confirme : safeline.bmp est le cercle
// que les sorts au sol posent sous les pieds, et les fichiers le dessinent à
// l'ordonnée 310 pour SafetyWall, 315 pour les trois Pneuma. Retranchée
// l'origine, il tombe à cinq ou dix pixels au-dessus du point de jeu. Sans ce
// relèvement, un dôme de Pneuma reste aux pieds au lieu de couvrir la tête.
inline constexpr float kEffectAnchorLiftPixels = 80.0F;

// Un effet en train de jouer, à sa place dans le monde.
struct DrawnEffect {
  const LoadedEffect* effect = nullptr;
  // Le point du sol d'où l'effet part : l'origine de ses coordonnées, comme le
  // point d'appui d'un acteur.
  glm::vec3 ground_position{0.0F, 0.0F, 0.0F};
  std::int32_t frame = 0;
  // DE COMBIEN CET EFFET-CI SE RELÈVE, en pixels d'effet.
  //
  // 🔴 CE N'EST PAS LA MÊME POUR TOUS : la mise à jour d'un fichier d'effet
  // reçoit le décalage de son APPELANT et le compare à −80 pour savoir si
  // l'effet en demande un autre. Quatre-vingts est le DÉFAUT, pas la règle.
  //
  // ⚠ UN EFFET QUI TOUCHE LE SOL EN DEMANDE ZÉRO. La flaque d'un pilier de
  // butin est dessinée à l'ordonnée 240 de son fichier — `kStrOriginY`, donc
  // l'origine même —, si bien que le relèvement ordinaire la ferait flotter à
  // quatre-vingts pixels au-dessus du terrain.
  float lift_pixels = kEffectAnchorLiftPixels;
  // IL SE PEINT AVANT LES CORPS, et non par-dessus.
  //
  // ⚠ LES EFFETS PASSENT DEVANT LES ACTEURS PAR DÉFAUT, et c'est voulu : ils
  // ÉCLAIRCISSENT ce qui est déjà peint, et n'auraient rien à éclaircir plus
  // tôt. Mais une colonne qui SIGNALE quelque chose ne doit pas le noyer : le
  // pilier d'un butin rare recouvrait le butin qu'il montre.
  bool behind_actors = false;
  // ⚠ EN QUEUE, comme tout ce qui s'ajoute : des appelants bâtissent cette
  // structure par liste positionnelle.
  //
  // CE QU'UNE MÉTHODE NOMMÉE FAIT DE L'IMAGE, autour du point du SOL et non de
  // l'ancre relevée : l'échelle, puis les retournements, puis la rotation. La
  // rotation, en degrés dans le sens des aiguilles d'une montre à l'écran, ne
  // s'applique que STRICTEMENT POSITIVE.
  float spin_degrees = 0.0F;
  float scale = 1.0F;
  bool flip_x = false;
  bool flip_y = false;
  // LE MULTIPLICATEUR D'ALPHA que le lecteur applique à chaque couche : l'alpha
  // peint est l'entier de ce facteur fois celui de la couche. Un pour tout effet
  // que rien n'éteint.
  float alpha = 1.0F;
  // LA PART DE L'IMAGE SUIVANTE DÉJÀ ÉCOULÉE, sous l'interpolation d'images :
  // les couches s'y déforment entre deux images. Zéro peint `frame` tel quel.
  // Voir `EffectLayerAt`.
  float frame_fraction = 0.0F;
  // LA TEINTURE DE CET EFFET-CI, ou rien : celle qu'un joueur a posée sur
  // l'effet de chapeau qu'il porte. Elle ne touche que les quads de cet
  // effet ; la texture, partagée, reste d'origine. Voir `EffectDye`.
  std::optional<EffectDye> dye;
};

// Un lot de quads d'effet DÉJÀ POSÉS DANS LE MONDE, et la texture qui les
// peint.
//
// C'est ce que rend un dessinateur d'anneau : des points du monde, et non des
// pixels autour d'une ancre. Ils ne passent donc pas par le panneau face à la
// caméra — leur géométrie est déjà complète.
struct DrawnWorldQuads {
  std::span<const EffectWorldQuad> quads;
  // Le chemin dans l'archive IDENTIFIE la texture, comme pour un effet en
  // fichier : deux anneaux qui partagent un halo partagent son téléversement.
  const std::string* texture_path = nullptr;
  const formats::Image* texture = nullptr;
  // D'où le lot est joué. Ne sert qu'à le TRIER parmi les autres : sa
  // géométrie, elle, ne s'y rapporte pas.
  glm::vec3 ground_position{0.0F, 0.0F, 0.0F};
  // LE MOT DE RENDU du nœud qui a composé le lot : il décide du
  // mélange et de l'épreuve de profondeur. Vide, le lot garde le mélange de
  // chaque quad et passe l'épreuve. Voir `effect_render_word.h`.
  std::optional<std::uint32_t> render_word;
  // LA TEINTURE DU NŒUD OU DE L'INSTANCE QUI A COMPOSÉ CE LOT, ou rien : voir
  // `DrawnEffect::dye`.
  std::optional<EffectDye> dye;
  // LE LOT EST UN SOLIDE PLANTÉ DANS LE SOL — une pointe de terre, un éclat de
  // glace. Voir `EffectLotPaintsUnderNodeSprites`.
  bool planted_solid = false;
  // LA HAUTEUR DE L'EAU où le lot est planté, en coordonnées du monde ; rien au
  // sec. Elle le coupe en deux : voir `EffectRenderer::DrawUnderWater`.
  std::optional<float> water_level;
};

// CE QU'UN DESSIN GARDE d'un lot que l'eau coupe.
enum class EffectWaterSide : std::uint8_t { kWhole, kUnder, kOver };

// Vrai quand le lot se peint AVANT les sprites des nœuds, qui passent donc
// dessus : un solide planté dans le sol, dont le seau se vide sous les `.str`.
//
// Un solide ne s'écrit pas dans la profondeur ; peint après les sprites, il les
// recouvre tous, où qu'ils soient. Or un sprite de nœud est une lueur qu'on
// suit des yeux — la boule de feu de Sight tourne autour de son porteur —, et
// une forêt de pointes ne doit pas l'avaler.
[[nodiscard]] constexpr bool EffectLotPaintsUnderNodeSprites(bool planted_solid,
                                                             std::optional<std::uint32_t> word) {
  return planted_solid && EffectLotPaintsBeforeStr(word);
}

// LA LUMIÈRE QU'UN EFFET DE MATIÈRE REÇOIT, selon ce qu'il est.
//
// UN SOLIDE s'éclaire comme le décor : une pointe de terre est un rocher posé
// sur la carte — la lumière de la carte selon la face que la caméra en voit,
// l'ombre du soleil que le monde porte sur elle.
//
// UNE IMAGE — un quad tourné vers la caméra, voir `EffectQuadFacesCamera` —
// s'éclaire comme un corps : l'heure et l'ombre du soleil, sans la lumière de
// la carte. Une carte de tarot n'est pas plus sombre en donjon que le monstre
// qu'elle frappe.
//
// Les lumières ponctuelles s'ajoutent aux deux, sans que la nuit les baisse.
//
// ⚠ SEULS LES QUADS MÉLANGÉS PAR LEUR ALPHA S'ÉCLAIRENT : une lueur additive
// EST de la lumière, et ni la nuit ni l'ombre ne l'éteignent. Voir
// `EffectBlendReceivesLight`.
//
// Par défaut, rien ne change : une lumière pleine, sans ombre ni lumière
// ponctuelle.
struct EffectLighting {
  SceneLight light;
  // ⚠ LA COUCHE DU MONDE, celle que lisent les acteurs : un effet ne s'ombre
  // pas lui-même, et aucun acteur ne l'ombre.
  SunShadowView sun;
  // Nul : aucune lumière ponctuelle. ⚠ L'APPELANT LE GARDE EN VIE pendant le dessin.
  const PointLightSet* points = nullptr;
};

// Vrai quand un quad de ce mélange — deux facteurs de Direct3D, zéro pour
// celui que le fichier tait — est de la MATIÈRE : il recouvre le fond par son
// alpha, ou le remplace. Une addition, une multiplication par le fond, ou un
// facteur qui lit la destination n'en sont pas.
[[nodiscard]] bool EffectBlendReceivesLight(std::int32_t source_blend,
                                            std::int32_t destination_blend);

// Vrai quand `quad` fait face à la caméra qui regarde le long de `view_forward`
// — à cinq degrés près, d'un côté ou de l'autre : c'est une IMAGE, que son
// bâtisseur a tournée vers elle. Voir `EffectLighting`.
[[nodiscard]] bool EffectQuadFacesCamera(const EffectWorldQuad& quad,
                                         const glm::vec3& view_forward);

// UN LOT DE QUADS D'ÉCRAN, et l'image qu'ils partagent.
//
// La QUATRIÈME voie du client (ADR 0022) : ses sommets sortent déjà
// transformés, en pixels, et rien ne les projette. Elle passe pourtant par CE
// renderer et non par celui des superpositions, pour la raison qui a déjà mis
// les quads du monde ici : le CACHE DE TEXTURES. Un effet d'écran puise dans le
// même dossier de l'archive qu'un effet en fichier, et deux caches
// téléverseraient deux fois le même halo.
struct DrawnScreenQuads {
  std::span<const EffectScreenQuad> quads;
  const std::string* texture_path = nullptr;
  const formats::Image* texture = nullptr;
  // Voir `DrawnEffect::dye`.
  std::optional<EffectDye> dye;
};

// Dessine les effets animés : en panneaux face à la caméra pour ceux qui
// viennent d'un fichier, en géométrie du monde pour les nœuds qui en bâtissent,
// en pixels pour ceux de la voie d'écran.
//
// Séparé du renderer de sprites, et pas par commodité : un effet ne se mélange
// pas comme un sprite. Chaque quad porte SES deux facteurs de mélange, tirés du
// fichier — le jeu en emploie une dizaine de couples différents —, là où un
// sprite se recouvre toujours de la même façon. Les mêler obligerait le
// renderer de sprites à changer d'état à chaque quad pour un cas qui ne le
// concerne pas.
//
// LES DEUX FAMILLES PARTAGENT CE RENDERER, et c'est le CACHE DE TEXTURES qui
// l'exige : un nœud d'anneau et un fichier puisent dans le même dossier de
// l'archive, et deux caches téléverseraient deux fois le même halo.
//
// ⚠ À dessiner APRÈS les acteurs. Un effet est presque toujours ADDITIF : il
// éclaircit ce qui est déjà peint, et n'a donc rien à éclaircir tant que le
// reste de la scène ne l'est pas.
class EffectRenderer {
 public:
  // Défini dans le fichier source, où les types des tampons de dessin sont
  // complets.
  EffectRenderer();
  EffectRenderer(const EffectRenderer&) = delete;
  EffectRenderer& operator=(const EffectRenderer&) = delete;
  EffectRenderer(EffectRenderer&& other) noexcept;
  EffectRenderer& operator=(EffectRenderer&& other) noexcept;
  ~EffectRenderer();

  [[nodiscard]] static core::Result<EffectRenderer> Create();

  // Dessine les effets donnés, du plus LOINTAIN au plus proche.
  //
  // L'écriture de profondeur est coupée : les couches d'un même effet se
  // recouvrent dans l'ordre où le fichier les range, et c'est le fichier qui
  // décide de ce qui passe devant.
  void Draw(const Camera& camera, std::span<const DrawnEffect> effects, float aspect_ratio);

  // Dessine des quads déjà posés dans le monde, du plus LOINTAIN au plus proche.
  //
  // Rien n'y est projeté ni relevé : un dessinateur d'anneau a déjà tout fait.
  // Le reste — le cache de textures, le mélange par quad, la profondeur qu'on
  // n'éprouve pas — est celui de `Draw`, et pour les mêmes raisons.
  //
  // `fog` ne prend que les lots dont le mot de rendu se vide sous le
  // brouillard : voir `EffectLotIsFogged`. Un effet en fichier et la voie
  // d'écran n'en reçoivent jamais.
  //
  // `lighting` n'éclaire que les quads de matière : voir `EffectLighting`.
  void DrawWorldQuads(const Camera& camera, std::span<const DrawnWorldQuads> lots,
                      float aspect_ratio, const SceneFog& fog = SceneFog(),
                      const EffectLighting& lighting = EffectLighting());

  // PEINT LA SILHOUETTE DE LA MATIÈRE de `lots` dans la carte d'ombre en
  // service, vue par `light_view_projection` : ce qu'une lueur additive ou un
  // quad aplati au premier plan ne font pas. Un texel porte ombre à partir de
  // la moitié de son alpha, comme celui d'un acteur.
  void DrawWorldQuadsDepth(const glm::mat4& light_view_projection,
                           std::span<const DrawnWorldQuads> lots);

  // Dessine des quads déjà posés EN PIXELS, dans l'ordre donné.
  //
  // ⚠ AUCUNE CAMÉRA ICI, et ce n'est pas un oubli : ces sommets sont sortis du
  // client déjà transformés, avec une profondeur d'un millionième écrite en dur.
  // Les projeter une seconde fois les ferait disparaître. La seule matrice est
  // une orthographique dont l'origine est le coin HAUT-GAUCHE et dont
  // l'ordonnée DESCEND — le repère de la souris, celui dans lequel l'appelant a
  // déjà tout calculé.
  //
  // ⚠ ET LE MODE DE MÉLANGE DE CETTE VOIE N'EST PAS ENCORE TRADUIT. Le client
  // passe UN nombre à sa file de rendu, qui le décompose ailleurs, et cette
  // décomposition-là n'est pas portée. Ces quads se peignent donc au mélange ordinaire — source par
  // son alpha —, et le jour où le nombre sera lu, c'est ici qu'il se traduira.
  void DrawScreenQuads(std::span<const DrawnScreenQuads> lots, float viewport_width,
                       float viewport_height);

  // Peint les FLAMMES CALCULÉES, sans texture : voir `flame_renderer.h`. Elles
  // passent par ce renderer pour que quiconque peint des effets les peigne
  // aussi — un nœud qui se dessine en flamme ne rend ni sprite ni quad.
  //
  // ⚠ SANS LEUR NUANCEUR, RIEN NE SE PEINT : une carte graphique qui le refuse
  // garde tous ses autres effets.
  void DrawFlames(const Camera& camera, std::span<const DrawnFlame> flames, float aspect_ratio,
                  const SceneFog& fog = SceneFog()) {
    if (flames_.has_value()) {
      flames_->Draw(camera, flames, aspect_ratio, fog, mirror_level_);
    }
  }

  // PEINT LA PART NOYÉE des lots que l'eau coupe, et elle seule. 🔴 AVANT LA
  // NAPPE, qui la voile alors comme elle voile les pieds d'un corps ; le reste
  // se peint après elle, sous `kOver`. Sans cette coupe, un solide planté au
  // fond paraîtrait posé sur l'eau : il n'écrit pas sa profondeur.
  void DrawUnderWater(const Camera& camera, std::span<const DrawnWorldQuads> lots,
                      float aspect_ratio, const SceneFog& fog, const EffectLighting& lighting);
  void set_water_side(EffectWaterSide side) noexcept { water_side_ = side; }

  // PEINT LES EFFETS RETOURNÉS sous le plan d'eau de hauteur `water_level`, tant
  // qu'un niveau est posé : `Draw`, `DrawWorldQuads` et `DrawFlames` n'en peignent que ce qui
  // dépasse de l'eau, sans épreuve de profondeur, la couleur pesée par l'alpha.
  // Rien : le monde à l'endroit. Voir `ro/render/effect_mirror.h`.
  void set_mirror(std::optional<float> water_level) noexcept { mirror_level_ = water_level; }

  // Oublie les textures dont plus aucun effet joué ne se sert.
  void ForgetUnusedTextures();
  // OUBLIE TOUTES LES TEXTURES, rangées par chemin : le skin a changé, et un
  // même chemin désigne une autre image. ⚠ ENTRE DEUX IMAGES.
  void ForgetTextures() { textures_.clear(); }

  [[nodiscard]] std::size_t cached_texture_count() const noexcept { return textures_.size(); }

  // LA MESURE DE COULEUR, ou rien : chaque quad que sa sonde marque s'y ajoute,
  // dans les trois voies. Voir `EffectColorTally`. ⚠ L'APPELANT LA GARDE EN VIE
  // tant qu'elle est posée.
  void SetColorTally(EffectColorTally* tally) noexcept { tally_ = tally; }

 private:
  // Si les quads préparés s'éprouvent contre la profondeur déjà écrite. Voir
  // `PaintQuads`.
  enum class DepthTest : std::uint8_t { kOff, kOn };
  struct PreparedQuad;
  struct EffectVertex;

  void Release() noexcept;
  [[nodiscard]] static core::Result<GlProgram> LinkDepthProgram();
  // Rend la texture d'un chemin, en la téléversant à la première demande.
  [[nodiscard]] const GlTexture* TextureFor(const std::string& path, const formats::Image& image);
  // Téléverse `vertices_` et peint `prepared_`, un lot de mélange à la fois ;
  // la face éclairée est celle que voit `eye`.
  void PaintQuads(const glm::mat4& view_projection, const glm::vec3& eye, DepthTest depth_test,
                  const SceneFog& fog, const EffectLighting& lighting = EffectLighting());
  // La matrice d'une vue, et l'œil d'où elle se prend : l'un et l'autre
  // retournés quand un miroir est posé.
  [[nodiscard]] glm::mat4 ViewProjectionOf(const Camera& camera, float aspect_ratio) const;
  [[nodiscard]] glm::vec3 EyeOf(const Camera& camera) const;
  // Pose sur un quad la teinture de son effet, et le mélange qu'elle impose.
  static void Dye(PreparedQuad& prepared, const EffectDye& dye);

  struct CachedTexture {
    GlTexture texture;
    // Vrai si un effet l'a réclamée depuis le dernier oubli.
    bool used = false;
  };

  GlProgram program_;
  // Vide quand son nuanceur ne s'est pas lié : la matière ne porte alors pas
  // d'ombre. Voir `DrawWorldQuadsDepth`.
  std::optional<GlProgram> depth_program_;
  // Vide quand le nuanceur des flammes ne s'est pas lié : voir `DrawFlames`.
  std::optional<FlameRenderer> flames_;
  std::map<std::string, CachedTexture, std::less<>> textures_;
  unsigned int vertex_array_ = 0;
  unsigned int vertex_buffer_ = 0;
  // LES TAMPONS D'UN DESSIN, gardés d'un appel à l'autre : chaque appel les
  // vide sans rendre leur mémoire, si bien qu'une scène qui ne grandit pas ne
  // fait plus aucune allocation.
  std::vector<const DrawnEffect*> ordered_effects_;
  std::vector<const DrawnWorldQuads*> ordered_lots_;
  std::vector<EffectQuad> effect_quads_;
  std::vector<EffectPaintedQuad> painted_;
  std::vector<const GlTexture*> lot_textures_;
  EffectColorTally* tally_ = nullptr;
  std::optional<float> mirror_level_;
  EffectWaterSide water_side_ = EffectWaterSide::kWhole;
  std::vector<PreparedQuad> prepared_;
  std::vector<EffectVertex> vertices_;
};

// LA MATIÈRE QUI PORTE OMBRE dans une image, et le renderer qui la peint : voir
// `EffectRenderer::DrawWorldQuadsDepth`. ⚠ DES VUES, que l'appelant garde en vie
// pendant la passe d'ombre.
struct EffectShadowCasters {
  EffectRenderer* renderer = nullptr;
  std::span<const DrawnWorldQuads> quads;
};

}  // namespace ro::render
