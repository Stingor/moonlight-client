#include "ro/render/sprite_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/dye_shader.h"
#include "ro/render/effect_mirror.h"
#include "ro/render/fog_shader.h"
#include "ro/render/point_light_shader.h"
#include "ro/render/sun_shadow_map.h"
#include "ro/render/texel_smoothing.h"

#include "effect_blend.h"
#include "sprite_shader.h"

namespace ro::render {
namespace {

// La teinte d'un calque sous celle de son acteur : le produit, canal par
// canal, blanc valant un.
constexpr std::uint16_t kTintUnit = 255;
std::array<std::uint8_t, 4> Tinted(const std::array<std::uint8_t, 4>& layer,
                                   const std::array<std::uint8_t, 4>& actor) {
  std::array<std::uint8_t, 4> product{};
  for (std::size_t channel = 0; channel < product.size(); ++channel) {
    product[channel] = static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(layer[channel]) * actor[channel]) / kTintUnit);
  }
  return product;
}

// LE SEUIL D'ALPHA DE LA PASSE DE COULEUR : tout ce qui n'est pas franchement
// vide se peint, bords adoucis compris.
constexpr float kSpriteColorAlphaFloor = 0.01F;

// ⚠ ET CELUI DE LA PASSE DE PROFONDEUR EST BIEN PLUS HAUT — UN DEMI.
//
// Le filtrage donne au sprite une JUPE d'un demi-texel dont l'alpha est faible
// mais NON NUL. Peinte, elle ne fait qu'adoucir le bord ; écrite en PROFONDEUR,
// elle agrandit la silhouette d'un texel, et tout ce qui se dessine ensuite en
// éprouvant la profondeur — les effets — se trouve découpé dans cet anneau. On
// voyait alors, autour du personnage, un liseré de ce qui est DERRIÈRE les
// pointes de terre. Et seulement sur elles : le sol, peint avant le sprite, ne
// s'éprouve contre rien.
//
// Un demi place la silhouette de profondeur exactement à la frontière du texel,
// là où l'œil voit le bord.
constexpr float kSpriteDepthAlphaFloor = 0.5F;

// LA MARQUE QUE LAISSE UN CORPS dans le tampon de stencil, et le masque qui la
// lit : voir `BodySilhouette`. Rien d'autre ne se sert du stencil, et il s'efface
// avec la profondeur au début de chaque image.
constexpr GLint kBodySilhouetteMark = 1;
constexpr GLuint kEveryStencilBit = 0xFF;

// Plus bas que tout : hors d'un reflet, aucune hauteur ne se coupe.
constexpr float kNoLowestHeight = -1.0e9F;

// Six sommets par quad : deux triangles, sans tampon d'index. À quelques
// calques par personnage, l'économie d'un index ne vaut pas sa complication.
constexpr std::size_t kVerticesPerQuad = 6;

// L'emplacement des pieds où l'acteur lit l'ombre, voir `a_sun_anchor`.
constexpr GLuint kSunAnchorAttribute = 6;
// Celui du sommet sur le panneau d'ombre, voir `a_sun_panel`.
constexpr GLuint kSunPanelAttribute = 7;
// Celui qui dit si le calque reçoit les lumières ponctuelles, voir `a_point_lit`.
constexpr GLuint kPointLightAttribute = 8;

// Le carré de la distance entre deux points.
//
// Écrit ici plutôt qu'emprunté à glm : la fonction équivalente vit dans une
// extension que glm déclare expérimentale, et deux soustractions ne valent pas
// une dépendance qui peut changer sous nos pieds.
float SquaredDistance(const glm::vec3& left, const glm::vec3& right) {
  const glm::vec3 delta = left - right;
  return glm::dot(delta, delta);
}

// EN COMBIEN DE CARREAUX un calque se découpe pour suivre la ligne de contact.
constexpr int kBentColumns = 12;
constexpr int kBentRows = 14;

}  // namespace

// Un sommet de sprite. La teinte voyage par sommet plutôt que par uniforme :
// un seul tampon porte alors des calques de teintes différentes.
struct SpriteRenderer::SpriteVertex {
  glm::vec3 position;
  glm::vec2 texture_uv;
  std::array<std::uint8_t, 4> tint;
  // D'où le sommet prend sa profondeur, et rien d'autre.
  glm::vec3 depth_position;
  float fogged;
  float depth_bias;
  glm::vec3 sun_anchor;
  glm::vec3 sun_panel;
  float point_lit;
};

// Un quad prêt à dessiner : sa géométrie, et la texture à lui lier.
struct SpriteRenderer::PreparedQuad {
  const GlTexture* texture = nullptr;
  std::array<glm::vec3, 4> corners{};
  std::array<glm::vec3, 4> depth_corners{};
  std::array<glm::vec2, 4> texture_uv{};
  std::array<std::uint8_t, 4> tint{};
  float fogged = 1.0F;
  bool additive = false;
  float depth_bias = 0.0F;
  glm::vec3 sun_anchor{0.0F};
  // Les coins sur le panneau d'ombre de l'acteur : ceux de `corners` pour une
  // silhouette, ceux où le sprite dessiné lit l'ombre des autres sinon.
  std::array<glm::vec3, 4> panel_corners{};
  // Un si le calque reçoit les lumières ponctuelles ; zéro pour l'ombre ronde.
  float point_lit = 0.0F;
  // La teinture de l'effet de chapeau qui a fait naître ce sprite, ou nul, et
  // « assombri » : un calque additif peint en alpha. Voir `DrawnActor::dye`.
  const EffectDye* dye = nullptr;
  bool darkened = false;
};

SpriteRenderer::SpriteRenderer() = default;

SpriteRenderer::SpriteRenderer(SpriteRenderer&& other) noexcept
    : program_(std::move(other.program_)),
      textures_(std::move(other.textures_)),
      vertex_array_(other.vertex_array_),
      vertex_buffer_(other.vertex_buffer_),
      ordered_(std::move(other.ordered_)),
      prepared_(std::move(other.prepared_)),
      vertices_(std::move(other.vertices_)),
      layer_draws_(std::move(other.layer_draws_)),
      batch_tally_(other.batch_tally_),
      tally_(other.tally_),
      smoothing_(other.smoothing_),
      tallied_images_(std::move(other.tallied_images_)) {
  other.vertex_array_ = 0;
  other.vertex_buffer_ = 0;
}

SpriteRenderer& SpriteRenderer::operator=(SpriteRenderer&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    textures_ = std::move(other.textures_);
    vertex_array_ = other.vertex_array_;
    vertex_buffer_ = other.vertex_buffer_;
    ordered_ = std::move(other.ordered_);
    prepared_ = std::move(other.prepared_);
    vertices_ = std::move(other.vertices_);
    layer_draws_ = std::move(other.layer_draws_);
    batch_tally_ = other.batch_tally_;
    tally_ = other.tally_;
    smoothing_ = other.smoothing_;
    tallied_images_ = std::move(other.tallied_images_);
    other.vertex_array_ = 0;
    other.vertex_buffer_ = 0;
  }
  return *this;
}

SpriteRenderer::~SpriteRenderer() { Release(); }

void SpriteRenderer::Release() noexcept {
  if (vertex_buffer_ != 0) {
    glDeleteBuffers(1, &vertex_buffer_);
    vertex_buffer_ = 0;
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<SpriteRenderer> SpriteRenderer::Create() {
  auto program = GlProgram::Link(
      WithPointLights(
          WithFog(WithSunShadow(kSpriteVertexShader, kSunShadowSpriteVertexGlsl), kFogVertexGlsl),
          kPointLightGlsl),
      WithFog(WithDye(WithFog(WithSunShadow(kSpriteFragmentShader, kSunShadowSpriteFragmentGlsl),
                              kFogFragmentGlsl)),
              TexelSmoothingGlsl()));
  if (!program) {
    return std::unexpected(program.error());
  }

  SpriteRenderer renderer;
  renderer.program_ = std::move(*program);
  glGenVertexArrays(1, &renderer.vertex_array_);
  glGenBuffers(1, &renderer.vertex_buffer_);

  glBindVertexArray(renderer.vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, renderer.vertex_buffer_);
  const auto stride = static_cast<GLsizei>(sizeof(SpriteVertex));
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, texture_uv)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, tint)));
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, depth_position)));
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, fogged)));
  glEnableVertexAttribArray(5);
  glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, depth_bias)));
  glEnableVertexAttribArray(kSunAnchorAttribute);
  glVertexAttribPointer(kSunAnchorAttribute, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, sun_anchor)));
  glEnableVertexAttribArray(kSunPanelAttribute);
  glVertexAttribPointer(kSunPanelAttribute, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, sun_panel)));
  glEnableVertexAttribArray(kPointLightAttribute);
  glVertexAttribPointer(kPointLightAttribute, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(SpriteVertex, point_lit)));
  glBindVertexArray(0);
  return renderer;
}

const GlTexture* SpriteRenderer::TextureFor(const SpriteImageKey& key) {
  auto found = textures_.find(key);
  if (found == textures_.end()) {
    // L'image n'est décodée qu'à la première demande, et jamais deux fois :
    // c'est tout l'intérêt de la clé.
    const formats::Image image = ResolveImage(key);
    auto uploaded = GlTexture::Upload(image, GlTexture::Filtering::kSprite);
    CachedTexture cached;
    cached.contacts = ContactsOf(image);
    if (uploaded) {
      cached.texture = std::move(*uploaded);
    }
    found = textures_.emplace(key, std::move(cached)).first;
  }
  found->second.used = true;
  return found->second.texture.valid() ? &found->second.texture : nullptr;
}

BodyContacts SpriteRenderer::ContactsOfBody(const ComposedActor& body) {
  std::optional<BodyContacts> found;
  bool several = false;
  for (std::size_t index = 0; index < std::min(body.quads.size(), body.sources.size()); ++index) {
    if ((index < body.parts.size() && body.parts[index] != ActorPart::kBody) ||
        TextureFor(body.sources[index]) == nullptr) {
      continue;
    }
    const BodyContacts layer =
        ContactsOnQuad(textures_.find(body.sources[index])->second.contacts, body.quads[index]);
    several = found.has_value();
    if (!found.has_value() || layer.bottom > found->bottom) {
      const float top = found.has_value() ? std::min(found->top, layer.top) : layer.top;
      found = layer;
      found->top = top;
    }
  }
  BodyContacts contacts = found.value_or(BodyContacts{});
  // UN CORPS EN PLUSIEURS CALQUES ne dit pas lequel porte quel pied : il se tient droit.
  if (several) {
    contacts.left = contacts.right = glm::vec2(0.0F, contacts.bottom);
  }
  return contacts;
}

void SpriteRenderer::ForgetUnusedTextures() {
  std::erase_if(textures_, [](const auto& entry) { return !entry.second.used; });
  for (auto& [key, cached] : textures_) {
    cached.used = false;
  }
}

void SpriteRenderer::ForgetPaletteSerials(std::span<const std::uint32_t> serials) {
  if (serials.empty()) {
    return;
  }
  // ⚠ ZÉRO N'EST LA SÉRIE D'AUCUNE PALETTE DE STYLE : c'est celle des palettes
  // qui vivent aussi longtemps que la garde-robe.
  std::erase_if(textures_, [serials](const auto& entry) {
    const std::uint32_t serial = entry.first.palette_serial;
    return serial != 0 && std::ranges::find(serials, serial) != serials.end();
  });
}

void SpriteRenderer::Draw(const Camera& camera, std::span<const DrawnActor> actors,
                          float aspect_ratio, Blending blending, DepthWrite depth_write,
                          DepthTest depth_test, const SceneFog& fog, DrawOrder order,
                          BodySilhouette silhouette, const SunShadowView& sun,
                          const glm::vec3& daylight, const PointLightSet& points) {
  if (actors.empty()) {
    return;
  }
  const BillboardBasis basis = MakeBillboardBasis(camera);
  const glm::vec3 eye = MirroredEye(camera.Position(), mirror_level_);

  // Du plus LOINTAIN au plus proche, sauf si l'appelant a déjà donné l'ordre —
  // voir `DrawOrder`. L'écriture de profondeur étant coupée, c'est l'ordre de
  // dessin seul qui décide qui recouvre qui : sans ce tri, un personnage du
  // fond peut effacer celui du premier plan.
  ordered_.clear();
  for (const DrawnActor& actor : actors) {
    const bool body_shown = actor.actor != nullptr && !actor.actor->quads.empty();
    // Sans acteur, l'entrée ne porte que son ombre. Un acteur dont le corps n'a
    // rien à montrer à cette image ne montre pas non plus la sienne.
    const bool shadow_alone =
        actor.actor == nullptr && actor.shadow != nullptr && !actor.shadow->quads.empty();
    if ((body_shown || shadow_alone) &&
        (mirror_feet_ == nullptr || (*mirror_feet_)(actor).has_value())) {
      ordered_.push_back(&actor);
    }
  }
  // Le tri est STABLE : deux acteurs au même endroit gardent l'ordre où
  // l'appelant les a donnés. Un tri instable les échangerait d'une image à
  // l'autre.
  if (order == DrawOrder::kFarthestFirst) {
    std::ranges::stable_sort(ordered_, [&eye](const DrawnActor* left, const DrawnActor* right) {
      return SquaredDistance(left->ground_position, eye) >
             SquaredDistance(right->ground_position, eye);
    });
  }

  // LE PANNEAU D'OMBRE de chaque acteur, quand une ombre se lit : celui que la
  // passe de profondeur a dressé.
  const bool sun_read = sun.map != nullptr && sun.map->valid() && sun.strength > 0.0F;
  const BillboardBasis panel_basis = ShadowPanelBasis(sun.toward_sun, basis);
  PrepareQuads(camera, basis, blending, /*silhouettes=*/false, sun_read ? &panel_basis : nullptr,
               !points.lights.empty() ? &points : nullptr);
  if (prepared_.empty()) {
    return;
  }
  if (mirror_level_.has_value()) {
    for (PreparedQuad& quad : prepared_) {
      for (glm::vec3& corner : quad.corners) {
        corner = StandOnSightLine(corner, camera.Position(), quad.sun_anchor, basis.forward);
      }
      quad.depth_corners = quad.corners;
    }
  }
  // LES CALQUES ADDITIFS APRÈS TOUS LES AUTRES, dans leur ordre : le client les
  // range dans une file à part, qu'il vide après celles qui recouvrent. Un
  // calque qui recouvre, peint après un calque additif, l'effacerait.
  const auto first_additive =
      std::ranges::stable_partition(prepared_, [](const PreparedQuad& quad) {
        return !quad.additive;
      }).begin();
  const auto additive_from = static_cast<std::size_t>(first_additive - prepared_.begin());

  UploadPrepared();

  // ⚠ CE QUI SE LIT PAR-DESSUS LE MONDE NE S'ÉPROUVE PAS CONTRE LUI. Voir
  // `DepthTest` : un nombre de dégâts se pose à l'aplomb d'un acteur, donc à SA
  // profondeur, et la silhouette que l'acteur écrit le découpait.
  // ⚠ UN REFLET S'ÉPROUVE AUSSI, contre la profondeur de son image quand elle en a une.
  if (depth_test == DepthTest::kOn) {
    glEnable(GL_DEPTH_TEST);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);

  program_.Use();
  const glm::mat4 projection = camera.ProjectionMatrix(aspect_ratio);
  program_.SetMatrix4("u_view_projection",
                      projection * camera.ViewMatrix() * MirrorAcrossWater(mirror_level_));
  program_.SetFloat("u_lowest_height", mirror_level_.value_or(kNoLowestHeight));
  // Sur une perspective, la profondeur normalisée vaut `a + b / distance` ; `b`
  // est ce terme constant de la dernière colonne.
  constexpr int kTranslationColumn = 3;
  constexpr int kDepthRow = 2;
  program_.SetFloat("u_depth_per_inverse_distance", projection[kTranslationColumn][kDepthRow]);
  program_.SetInt("u_texture", 0);
  SetFogUniforms(program_, fog);
  SetSunSpriteShadowUniforms(program_, sun);
  program_.SetVector3("u_sun_shade", sun.sprite_shade);
  program_.SetVector3("u_daylight", daylight);
  SetPointLightUniforms(program_, points);

  // ⚠ LES QUADS VOISINS D'UNE MÊME TEXTURE PARTENT ENSEMBLE : leurs sommets se
  // suivent déjà dans le tampon, et l'ordre de dessin ne change pas — seul le
  // nombre d'appels baisse. Les chiffres d'un nombre de dégâts en sont le cas
  // type.
  //
  // La DESTINATION du mélange change d'un lot à l'autre, la source non : un
  // quad additif ajoute ce que son alpha laisse passer au lieu d'en effacer
  // autant. Voir `Blending`.
  //
  // LA TEINTURE D'UN EFFET DE CHAPEAU est un état du lot, comme la texture ; un
  // calque additif « assombri » se peint en alpha.
  const auto paint = [this, additive_from]() {
    SetDyeUniforms(program_, nullptr, false);
    for (std::size_t first = 0; first < prepared_.size();) {
      const std::size_t lot_end = first < additive_from ? additive_from : prepared_.size();
      const PreparedQuad& lot = prepared_[first];
      std::size_t end = first + 1;
      while (end < lot_end && prepared_[end].texture == lot.texture &&
             prepared_[end].dye == lot.dye && prepared_[end].darkened == lot.darkened) {
        ++end;
      }
      ++batch_tally_.draw_calls;
      SetDyeUniforms(program_, lot.dye, lot.darkened);
      // UN CALQUE ADDITIF NE SE LISSE PAS : ses dégradés de lumière n'ont pas
      // de contour, et le lissage les réduirait en aplats.
      program_.SetFloat("u_smoothing", lot.additive ? 0.0F : smoothing_);
      const bool adds = lot.additive && !lot.darkened;
      if (mirror_level_.has_value() && mirror_pass_ == MirrorPass::kErase) {
        // Une lueur n'efface rien.
        glBlendFunc(GL_ZERO, adds ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
      } else if (mirrored()) {
        BlendIntoMirror(GL_SRC_ALPHA, adds ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
      } else {
        glBlendFunc(GL_SRC_ALPHA, adds ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
      }
      prepared_[first].texture->Bind(0);
      glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first * kVerticesPerQuad),
                   static_cast<GLsizei>((end - first) * kVerticesPerQuad));
      first = end;
    }
  };

  // ⚠ ON PEINT D'ABORD, ON ÉCRIT LA PROFONDEUR ENSUITE — jamais l'inverse.
  //
  // Les calques d'un acteur n'ont PAS la même profondeur : celle d'un calque
  // vient d'un panneau DEBOUT à sa place, et la tête, plus haute, est plus
  // proche que le corps. Une profondeur écrite AVANT la couleur rejetterait
  // donc tout calque plus lointain là où deux quads se recouvrent, quelle que
  // soit la comparaison choisie — « inférieur ou égal » n'y peut rien, les
  // profondeurs ne sont pas égales mais différentes. L'ordre du .act serait
  // remplacé par un tri par profondeur entre les calques d'un même acteur.
  //
  // Dans cet ordre-ci, chacune des deux passes ne fait que son office :
  //
  //   * la passe de couleur n'écrit rien et peint tous les calques dans
  //     l'ordre où l'acteur les donne. Elle s'éprouve contre ce que la scène a
  //     déjà écrit — le décor, les acteurs plus proches — donc l'acteur reste
  //     caché par ce qui doit le cacher ;
  //   * la passe de profondeur ne peint rien et laisse la silhouette de
  //     l'acteur, à la profondeur du calque le plus proche par pixel. C'est
  //     elle qui met l'acteur dans le tri de ce qui sera dessiné APRÈS — les
  //     effets.
  //
  // Le coût est un second passage sur la géométrie, et seul l'appel qui écrit
  // le paie.
  // CE QUI ÉVITE LA SILHOUETTE DES CORPS ne se peint pas là où elle est posée :
  // voir `BodySilhouette`.
  if (silhouette == BodySilhouette::kAvoided) {
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_NOTEQUAL, kBodySilhouetteMark, kEveryStencilBit);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
  }
  program_.SetFloat("u_alpha_floor", kSpriteColorAlphaFloor);
  paint();
  if (depth_write == DepthWrite::kOn && !mirror_level_.has_value()) {
    // ET LA SILHOUETTE SE POSE AVEC LA PROFONDEUR, pixel pour pixel.
    if (silhouette == BodySilhouette::kLeft) {
      glEnable(GL_STENCIL_TEST);
      glStencilFunc(GL_ALWAYS, kBodySilhouetteMark, kEveryStencilBit);
      glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    }
    // ⚠ ET LA PASSE DE PROFONDEUR COUPE PLUS HAUT : voir `kSpriteDepthAlphaFloor`.
    program_.SetFloat("u_alpha_floor", kSpriteDepthAlphaFloor);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_TRUE);
    paint();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  }

  glDisable(GL_BLEND);
  glDisable(GL_STENCIL_TEST);
  // Le mélange est REMIS tel qu'on l'a trouvé : un appel additif ne doit pas
  // laisser son état au suivant. L'ÉPREUVE DE PROFONDEUR AUSSI, pour la même
  // raison : l'appel qui s'en dispense ne doit pas en dispenser le suivant.
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glBindVertexArray(0);
}

void SpriteRenderer::PrepareQuads(const Camera& camera, const BillboardBasis& basis,
                                  Blending blending, bool silhouettes,
                                  const BillboardBasis* panel_basis, const PointLightSet* points,
                                  const glm::vec3* panel_light) {
  prepared_.clear();
  // Le panneau de l'acteur en cours : `basis`, sauf face à une lumière proche.
  BillboardBasis actor_basis = basis;
  // LA HAUTEUR DE LA VUE EN PIXELS, que seul un élargissement en pixels d'écran
  // consulte.
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  constexpr std::size_t kViewportHeight = 3;
  const auto viewport_height = static_cast<float>(viewport[kViewportHeight]);
  // `layered` sépare l'acteur de son ombre : l'ombre n'a pas de calques, et ce
  // qu'un effet fait aux calques de son porteur ne la touche pas.
  const auto emit = [&](const ComposedActor& composed, const DrawnActor& drawn,
                        glm::vec2 screen_offset_pixels, bool layered) {
    LayerDrawsOf(composed, layered ? drawn.shown_parts : kAllActorParts,
                 layered ? drawn.additive_parts : ActorPartSet{0}, layered && drawn.doubles_weapon,
                 layer_draws_);
    // L'OMBRE SE POSE AU SOL : son porteur peut être soulevé, elle non.
    const glm::vec3 on_ground(drawn.ground_position.x,
                              drawn.shadow_ground_height.value_or(drawn.ground_position.y),
                              drawn.ground_position.z);
    // LA LUMIÈRE PONCTUELLE SE LIT UNE FOIS PAR ACTEUR, à ses pieds posés au
    // sol — là où il lit aussi l'ombre du soleil. Son ombre n'en reçoit rien.
    const float point_lit = layered && points != nullptr ? 1.0F : 0.0F;
    const BodyContacts contacts =
        layered && mirror_feet_ != nullptr
            ? ContactsOfBody(composed).Stretched(
                  glm::vec2(drawn.scale, drawn.scale * drawn.height_scale) * drawn.body_stretch)
            : BodyContacts{};
    for (const LayerDraw& layer : layer_draws_) {
      const std::size_t index = layer.quad;
      const SpriteQuad& quad = composed.quads[index];
      if (index >= composed.sources.size()) {
        continue;
      }
      // UN CALQUE ADDITIF NE PORTE PAS D'OMBRE : c'est de la lumière.
      if (silhouettes && (blending == Blending::kAdditive || layer.additive)) {
        continue;
      }
      const GlTexture* texture = TextureFor(composed.sources[index]);
      if (texture == nullptr) {
        continue;
      }
      // Le miroir échange les abscisses de texture, il ne déplace pas le quad.
      const float left_u = quad.mirrored ? 1.0F : 0.0F;
      const float right_u = quad.mirrored ? 0.0F : 1.0F;
      SpriteQuad scaled = quad;
      // LE DÉCALAGE D'UNE PARTIE, avant l'échelle. L'ombre n'a pas de parties.
      if (const glm::vec2 part_offset =
              drawn.part_offset_pixels[static_cast<std::size_t>(layer.part)];
          layered && part_offset != glm::vec2(0.0F, 0.0F)) {
        for (glm::vec2& corner : scaled.corners) {
          corner.x += part_offset.x;
          corner.y -= part_offset.y;
        }
      }
      // L'ÉCHELLE, L'ÉCRASEMENT, puis la déformation propre au corps ou à l'ombre.
      const glm::vec2 stretch =
          glm::vec2(drawn.scale, drawn.scale * drawn.height_scale) *
          (layered ? drawn.body_stretch : glm::vec2(drawn.shadow_scale, drawn.shadow_scale));
      for (glm::vec2& corner : scaled.corners) {
        corner *= stretch;
      }
      // LA CULBUTE : le calque tourne sur son propre centre, une fois tassé.
      if (layered && drawn.layer_spin_degrees != 0.0F) {
        scaled = SpinSpriteQuad(scaled, drawn.layer_spin_degrees);
      }
      // LE DÉCALAGE D'ÉCRAN, après l'échelle et dans l'unité des coins.
      //
      // ⚠ L'AXE Y D'UN SPRITE DESCEND : un décalage vers le haut se retranche.
      if (screen_offset_pixels != glm::vec2(0.0F, 0.0F)) {
        for (glm::vec2& corner : scaled.corners) {
          corner.x += screen_offset_pixels.x;
          corner.y -= screen_offset_pixels.y;
        }
      }
      if (drawn.grow_sprite_pixels != 0.0F) {
        scaled = GrowSpriteQuad(scaled, drawn.grow_sprite_pixels);
      }
      // L'ÉLARGISSEMENT EN PIXELS D'ÉCRAN, converti à la profondeur de l'acteur.
      if (drawn.grow_screen_pixels != 0.0F) {
        scaled = GrowSpriteQuad(
            scaled, drawn.grow_screen_pixels *
                        SpritePixelsPerScreenPixel(camera, drawn.ground_position, viewport_height));
      }
      // L'OMBRE garde la couleur de son calque : ni la teinte ni la
      // transparence de son porteur ne la touchent.
      const glm::vec3 anchor = layered ? drawn.ground_position : on_ground;
      // LE BAS D'UN REFLET SUIT LES PIEDS : le calque se découpe en carreaux, dont
      // chaque coin descend de ce que dit la ligne de contact.
      if (layered && mirror_feet_ != nullptr && contacts.slanted()) {
        PrepareBent(scaled, contacts, anchor, actor_basis,
                    PreparedQuad{.texture = texture,
                                 .tint = Tinted(quad.tint, drawn.tint),
                                 .fogged = drawn.fogged && !layer.additive ? 1.0F : 0.0F,
                                 .additive = blending == Blending::kAdditive || layer.additive,
                                 .depth_bias = drawn.depth_bias,
                                 .sun_anchor = on_ground,
                                 .point_lit = point_lit,
                                 .dye = drawn.dye.has_value() ? &*drawn.dye : nullptr,
                                 .darkened = drawn.dye.has_value() && drawn.dye->darken &&
                                             (blending == Blending::kAdditive || layer.additive)},
                    left_u, right_u);
        continue;
      }
      const std::array<glm::vec3, 4> corners = BillboardCorners(scaled, anchor, actor_basis);
      const std::array<glm::vec3, 4> panel_corners =
          silhouettes || panel_basis == nullptr ? corners
                                                : BillboardCorners(scaled, anchor, *panel_basis);
      // LA SILHOUETTE PREND SA PROFONDEUR SUR LE PANNEAU LUI-MÊME : c'est lui que
      // le soleil voit.
      prepared_.push_back(
          PreparedQuad{texture,
                       corners,
                       silhouettes ? corners : BillboardDepthCorners(scaled, anchor, actor_basis),
                       {glm::vec2{left_u, 0.0F}, glm::vec2{right_u, 0.0F}, glm::vec2{right_u, 1.0F},
                        glm::vec2{left_u, 1.0F}},
                       layered ? Tinted(quad.tint, drawn.tint) : quad.tint,
                       drawn.fogged && !layer.additive ? 1.0F : 0.0F,
                       blending == Blending::kAdditive || layer.additive,
                       drawn.depth_bias,
                       on_ground,
                       panel_corners,
                       point_lit});
      if (layered && !silhouettes && drawn.dye.has_value()) {
        prepared_.back().dye = &*drawn.dye;
        prepared_.back().darkened = drawn.dye->darken && prepared_.back().additive;
        if (tally_ != nullptr && !mirrored() && tally_->Counts(drawn.dye)) {
          const SpriteImageKey& key = composed.sources[index];
          auto kept = tallied_images_.find(key);
          if (kept == tallied_images_.end()) {
            kept = tallied_images_.emplace(key, ResolveImage(key)).first;
          }
          tally_->Add(kept->second, prepared_.back().tint);
        }
      }
    }
  };
  // La base tournée vers l'œil ne dépend que de la caméra : une par passe.
  const BillboardBasis facing_camera = MakeBillboardBasis(camera);
  for (const DrawnActor* drawn : ordered_) {
    // UNE LUMIÈRE PROCHE se voit de chaque acteur sous un angle propre.
    if (panel_light != nullptr) {
      actor_basis = ShadowPanelBasis(*panel_light - drawn->ground_position, facing_camera);
    }
    // L'ombre d'abord : elle est au sol, et tout le reste passe dessus.
    //
    // ⚠ ELLE NE SUIT PAS LE DÉCALAGE D'ÉCRAN : un corps qui tremble tremble seul.
    // Et l'eau ne la reflète pas : elle est couchée au sol.
    if (drawn->shadow != nullptr && !silhouettes && !mirrored()) {
      emit(*drawn->shadow, *drawn, glm::vec2(0.0F, 0.0F), false);
    }
    if (drawn->actor != nullptr) {
      const std::size_t first = prepared_.size();
      emit(*drawn->actor, *drawn, drawn->screen_offset_pixels, true);
      if (silhouettes || panel_basis != nullptr) {
        SlideUnderFeet(std::span(prepared_).subspan(first), drawn->ground_position.y, facing_camera,
                       silhouettes);
      }
      if (mirror_feet_ != nullptr && !silhouettes) {
        TurnUnderFoot(std::span(prepared_).subspan(first), *drawn, camera, basis.forward);
      }
    }
  }
}

void SpriteRenderer::PrepareBent(const SpriteQuad& quad, const BodyContacts& contacts,
                                 const glm::vec3& anchor, const BillboardBasis& basis,
                                 const PreparedQuad& look, float left_u, float right_u) {
  const auto at = [&quad](float across, float down) {
    return glm::mix(glm::mix(quad.corners[0], quad.corners[1], across),
                    glm::mix(quad.corners[3], quad.corners[2], across), down);
  };
  constexpr std::array<glm::vec2, 4> kTile = {glm::vec2{0.0F, 0.0F}, glm::vec2{1.0F, 0.0F},
                                              glm::vec2{1.0F, 1.0F}, glm::vec2{0.0F, 1.0F}};
  constexpr glm::vec2 kTiles(static_cast<float>(kBentColumns), static_cast<float>(kBentRows));
  for (int row = 0; row < kBentRows; ++row) {
    for (int column = 0; column < kBentColumns; ++column) {
      PreparedQuad tile = look;
      std::array<glm::vec2, 4> corners{};
      for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        const glm::vec2 share =
            (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + kTile[corner]) /
            kTiles;
        corners[corner] = at(share.x, share.y);
        corners[corner].y += contacts.DropAt(corners[corner]);
        tile.texture_uv[corner] = {std::lerp(left_u, right_u, share.x), share.y};
      }
      tile.corners = BillboardCorners(corners, anchor, basis);
      tile.depth_corners = tile.corners;
      tile.panel_corners = tile.corners;
      prepared_.push_back(tile);
    }
  }
}

void SpriteRenderer::TurnUnderFoot(std::span<PreparedQuad> quads, const DrawnActor& actor,
                                   const Camera& camera, const glm::vec3& view_forward) const {
  const std::optional<MirrorFoot> mirror = (*mirror_feet_)(actor);
  if (!mirror.has_value()) {
    return;
  }
  for (PreparedQuad& quad : quads) {
    for (glm::vec3& corner : quad.corners) {
      corner = StandOnSightLine(corner, camera.Position(), mirror->foot, view_forward);
      corner.y = 2.0F * mirror->water_level - corner.y;
    }
    quad.depth_corners = quad.corners;
  }
}

void SpriteRenderer::SlideUnderFeet(std::span<PreparedQuad> quads, float anchor_height,
                                    const BillboardBasis& facing_camera, bool silhouettes) {
  float lowest = anchor_height;
  for (const PreparedQuad& quad : quads) {
    for (const glm::vec3& corner : quad.panel_corners) {
      lowest = std::min(lowest, corner.y);
    }
  }
  const glm::vec3 shift = ShadowFootShift(anchor_height - lowest, facing_camera);
  for (PreparedQuad& quad : quads) {
    for (std::size_t index = 0; index < quad.corners.size(); ++index) {
      quad.panel_corners[index] += shift;
      // Une silhouette EST son panneau : elle se déplace avec lui.
      if (silhouettes) {
        quad.corners[index] += shift;
        quad.depth_corners[index] += shift;
      }
    }
  }
}

void SpriteRenderer::UploadPrepared() {
  batch_tally_.quads += prepared_.size();
  vertices_.clear();
  vertices_.reserve(prepared_.size() * kVerticesPerQuad);
  for (const PreparedQuad& quad : prepared_) {
    // Deux triangles, dans l'ordre haut-gauche, haut-droit, bas-droit puis
    // haut-gauche, bas-droit, bas-gauche.
    constexpr std::array<std::size_t, kVerticesPerQuad> kOrder = {0, 1, 2, 0, 2, 3};
    for (const std::size_t corner : kOrder) {
      vertices_.push_back(SpriteVertex{quad.corners[corner], quad.texture_uv[corner], quad.tint,
                                       quad.depth_corners[corner], quad.fogged, quad.depth_bias,
                                       quad.sun_anchor, quad.panel_corners[corner],
                                       quad.point_lit});
    }
  }

  glBindVertexArray(vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
  // Le maillage change à chaque image ET à chaque mouvement de caméra : c'est
  // un tampon de flux, pas un tampon statique.
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(SpriteVertex)),
               vertices_.data(), GL_STREAM_DRAW);
}

void SpriteRenderer::DrawDepth(const glm::mat4& light_view_projection, const glm::vec3& toward_sun,
                               const Camera& camera, std::span<const DrawnActor> actors,
                               const glm::vec3* light_position) {
  ordered_.clear();
  for (const DrawnActor& actor : actors) {
    if (actor.actor != nullptr && !actor.actor->quads.empty()) {
      ordered_.push_back(&actor);
    }
  }
  if (ordered_.empty()) {
    return;
  }
  PrepareQuads(camera, ShadowPanelBasis(toward_sun, MakeBillboardBasis(camera)), Blending::kOver,
               /*silhouettes=*/true, /*panel_basis=*/nullptr, /*points=*/nullptr, light_position);
  if (prepared_.empty()) {
    return;
  }
  UploadPrepared();

  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  program_.Use();
  program_.SetMatrix4("u_view_projection", light_view_projection);
  // Une projection orthogonale : la profondeur ne dépend pas de la distance.
  program_.SetFloat("u_depth_per_inverse_distance", 0.0F);
  program_.SetInt("u_texture", 0);
  SetFogUniforms(program_, SceneFog());
  SetSunSpriteShadowUniforms(program_, SunShadowView());
  program_.SetVector3("u_sun_shade", glm::vec3(1.0F));
  program_.SetVector3("u_daylight", glm::vec3(1.0F));
  SetPointLightUniforms(program_, PointLightSet());
  // LA SILHOUETTE COUPE OÙ COUPE CELLE DES CORPS : voir `kSpriteDepthAlphaFloor`.
  program_.SetFloat("u_alpha_floor", kSpriteDepthAlphaFloor);
  SetDyeUniforms(program_, nullptr, false);
  program_.SetFloat("u_smoothing", 0.0F);
  for (std::size_t first = 0; first < prepared_.size();) {
    std::size_t end = first + 1;
    while (end < prepared_.size() && prepared_[end].texture == prepared_[first].texture) {
      ++end;
    }
    ++batch_tally_.draw_calls;
    prepared_[first].texture->Bind(0);
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first * kVerticesPerQuad),
                 static_cast<GLsizei>((end - first) * kVerticesPerQuad));
    first = end;
  }
  glBindVertexArray(0);
}

}  // namespace ro::render
