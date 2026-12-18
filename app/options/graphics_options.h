#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ro/render/model_renderer.h"
#include "ro/render/post_fx.h"
#include "ro/render/scene_post_process.h"
#include "ro/render/spin_blur.h"
#include "ro/render/vanish_fade.h"
#include "ro/ui/options_window.h"

#include "game/settings_file.h"

namespace moonclient {

// L'écart d'usine de la disparition des cadavres sous la durée du client.
inline constexpr std::uint32_t kCorpseFadeShortenedMs = 100;

// LES LIGNES DE LA PAGE portent un identifiant COMPOSÉ, hors de l'énumération
// des réglages, comme celles de la cible : voir la fiche 0038. ⚠ LA PLAGE SUIT
// CELLES DU MENU DU CLIC DROIT (5200 et 5300).
inline constexpr int kGraphicsRowBase = 5400;

// Le rang de chaque ligne dans la plage de la page. ⚠ RIEN N'EN EST ÉCRIT : ce
// sont les CLÉS qui vont au fichier, et ces rangs peuvent se réordonner.
enum class GraphicsRow : int {
  kLightmaps = 0,
  kColdLight,
  kSunShadows,
  kAmbientOcclusion,
  kEffectLights,
  kEffectBloom,
  kGroundWalls,
  kTiltShift,
  kFoliageWind,
  kMapEffectsUnbounded,
  kRoundedGround,
  kShoreFoam,
  kWaterDepth,
  kWaterRipples,
  kWaterReflection,
  kLavaGlow,
  kRain,
  kPuddles,
  kSnow,
  kDayNightCycle,
  kFixedSky,
  kFixedSkyHour,
  kFog,
  kDecorVeil,
  kScreenQuake,
  kElementGlow,
  kWandOrb,
  kSummonTranslucent,
  kCorpseFade,
  kAppearFade,
  kLeaveFade,
  kSkillGestureFloor,
  kCastSpansBar,
  kMsaa,
  kRenderScale,
  kDecorFilter,
  kSpriteSmoothing,
  kDecorSmoothing,
  kFrameInterpolation,
  kSpinBlur,
  kSpinBlurStrength,
  kPostFx,
  kPreset,
  kBrightness,
  kContrast,
  kGamma,
  kSaturation,
  kTemperature,
  kFilter,
  kVignette,
  kGrain,
  kAberration,
  kSharpen,
  kFxaa,
  kFxaaStrength,
  kReset,
  kCount,
};

// L'identifiant que la fenêtre promène pour cette ligne : une commande qui
// bascule un réglage de la page passe par lui, comme la case.
[[nodiscard]] constexpr int GraphicsRowId(GraphicsRow row) {
  return kGraphicsRowBase + static_cast<int>(row);
}

// LES ÉCHANTILLONS PAR PIXEL qu'on propose à l'anticrénelage matériel. Zéro :
// aucun. ⚠ UNE LISTE ET NON UN CURSEUR : les cartes graphiques n'acceptent que
// des puissances de deux.
inline constexpr std::array<int, 4> kMsaaSamples = {0, 2, 4, 8};

// LES ÉCHELLES DE RENDU proposées, en pour cent de la fenêtre.
inline constexpr std::array<int, 6> kRenderScalePercents = {50, 75, 100, 125, 150, 200};

// LES FILTRAGES DU DÉCOR 3D, par rang de la liste : net (aucun mipmap), puis
// trilinéaire, puis anisotrope à tant d'échantillons. ⚠ LE RANG EST ÉCRIT DANS
// LE FICHIER : ne pas réordonner.
inline constexpr std::array<int, 6> kDecorAnisotropy = {0, 1, 2, 4, 8, 16};

// LA PAGE « GRAPHICS » : ce que le moteur fait de l'image — la lumière de la
// carte, la cible où le monde se peint, le post-traitement.
//
// ⚠ UNE CLASSE À PART, comme la veille et la cible : `GameOptions` touche ses
// huit cents lignes. Le moteur relit ces réglages à chaque image ; aucun n'a
// rien à pousser au moment où il change.
class GraphicsOptions {
 public:
  // Les ombres et la lumière que la carte a peintes, sur le sol comme sur les
  // corps. `/lightmap`, allumée par défaut comme chez le client.
  [[nodiscard]] bool lightmaps() const noexcept { return lightmaps_; }
  // La lumière posée, rouge et bleu échangés. Voir `TerrainStages::cold_light`.
  [[nodiscard]] bool cold_light() const noexcept { return cold_light_; }
  // LES OMBRES EN TEMPS RÉEL, calculées à chaque image, seulement sous
  // `lightmaps` : celle du soleil, à la place de celle que la carte a cuite, sur
  // les cartes en plein air ; et celles des lumières ponctuelles de l'édition de
  // carte, sur toute carte. Éteintes par défaut : le client d'origine n'en a pas.
  [[nodiscard]] bool sun_shadows() const noexcept { return sun_shadows_; }
  [[nodiscard]] bool real_time_shadows() const noexcept { return lightmaps_ && sun_shadows_; }
  // L'OCCLUSION AMBIANTE, BORNÉE : zéro, rien ; un, les creux du décor au plus
  // sombre. Voir `ro/render/ambient_occlusion.h`.
  [[nodiscard]] float ambient_occlusion() const noexcept;
  // LE HALO DES EFFETS, BORNÉ : zéro, rien ; un, le halo entier. Voir
  // `ro/render/bloom.h`.
  [[nodiscard]] float effect_bloom() const noexcept;
  // LES MURS DE LUMIÈRE AU SOL, BORNÉS : la part de leur opacité, un pour celle
  // du client. Voir `ro::render::EffectGroundBoxLook`.
  [[nodiscard]] float ground_walls() const noexcept;
  // L'EFFET MAQUETTE, BORNÉ : voir `ro/render/tilt_shift.h`.
  [[nodiscard]] float tilt_shift() const noexcept;
  // LA VÉGÉTATION AU VENT, BORNÉE : voir `ro/render/foliage_wind.h`.
  [[nodiscard]] float foliage_wind() const noexcept;
  // Ce qui s'ajoute à la scène avant le post-traitement.
  [[nodiscard]] ro::render::SceneFinish scene_finish() const noexcept;
  // Vrai quand une passe demande la cible de la scène : post-traitement,
  // occlusion, halo, maquette ou reflets.
  [[nodiscard]] bool scene_passes_wanted() const;
  // LES SORTS ÉCLAIRENT : un effet joué porte une lumière ponctuelle, tirée de
  // ses textures claires. Voir docs/adr/0120.
  [[nodiscard]] bool effect_lights() const noexcept { return effect_lights_; }
  // LES EFFETS DE CARTE À TOUTE DISTANCE : torches, flammes, lucioles, fumées
  // et vent vivent où que soit le personnage. Éteint par défaut : le client
  // d'origine ne les fait vivre qu'à portée de lui.
  [[nodiscard]] bool map_effects_unbounded() const noexcept { return map_effects_unbounded_; }
  // LE SOL ARRONDI : chaque cube du sol découpé en sous-carreaux posés sur une
  // surface lisse, les falaises gardées. Voir docs/adr/0122.
  [[nodiscard]] bool rounded_ground() const noexcept { return rounded_ground_; }
  // L'ÉCUME DU RIVAGE : une frange blanche, et des rouleaux, là où l'eau touche
  // le sol. Allumée par défaut ; le client d'origine n'en a pas. Voir
  // `ro/render/shore_foam.h`.
  [[nodiscard]] bool shore_foam() const noexcept { return shore_foam_; }
  // LA PROFONDEUR DE L'EAU : claire et transparente sur un haut-fond, sombre et
  // opaque au large, au lieu de l'opacité unique du client. Allumée par défaut.
  // Voir `ro/render/water_depth_map.h`.
  [[nodiscard]] bool water_depth() const noexcept { return water_depth_; }
  // LES RIDES : des anneaux qui s'élargissent autour de qui se tient ou marche
  // dans l'eau. Allumées par défaut. Voir `ro/render/water_ripples.h`.
  [[nodiscard]] bool water_ripples() const noexcept { return water_ripples_; }
  // LA PLUIE que le serveur pose : gouttes, surfaces mouillées et bruit.
  // Allumée par défaut. Voir `world/weather_stage.h`.
  [[nodiscard]] bool rain() const noexcept { return rain_; }
  // Les flaques qu'elle laisse, et ce qui s'y reflète. Allumées par défaut.
  [[nodiscard]] bool puddles() const noexcept { return puddles_; }
  // LA NEIGE QUI TIENT, celle du serveur et celle de Lutie. Allumée par défaut ;
  // éteinte, les flocons du jeu.
  [[nodiscard]] bool snow() const noexcept { return snow_; }
  // LES REFLETS DANS L'EAU, BORNÉS : voir `ro/render/water_reflection.h`.
  [[nodiscard]] float water_reflection() const noexcept;
  // LA LAVE ÉCLAIRE : elle rougit le sol, le décor et les corps qui
  // l'entourent, garde son éclat la nuit et entre dans le halo des effets.
  // Allumée par défaut ; le client d'origine n'en fait rien. Voir
  // `ro/render/lava_glow.h`.
  [[nodiscard]] bool lava_glow() const noexcept { return lava_glow_; }
  // LE CYCLE JOUR ET NUIT : le soleil, puis la lune, suivent l'heure qu'il fait
  // sur le serveur, en plein air. Éteint par défaut : le client d'origine garde
  // la lumière de la carte à toute heure.
  [[nodiscard]] bool day_night_cycle() const noexcept { return day_night_cycle_; }
  // L'HEURE FIXE DU JOUEUR, sous le cycle : le ciel s'y tient au lieu de suivre
  // l'heure du serveur. Rien quand le ciel suit le serveur. Midi tant qu'on
  // n'en a pas choisi d'autre.
  static constexpr float kNoonSkyHour = 12.0F;
  [[nodiscard]] std::optional<float> fixed_sky_hour() const noexcept {
    return fixed_sky_ ? std::optional<float>(fixed_sky_hour_) : std::nullopt;
  }
  // Le brouillard des cartes qui en déclarent un. `/fog`, allumé par défaut
  // comme chez le client.
  [[nodiscard]] bool fog() const noexcept { return fog_; }
  // LES TREMBLEMENTS D'ÉCRAN que des sorts et des effets demandent. `/quake`,
  // allumés par défaut comme chez le client : éteints, la caméra ne bouge plus.
  [[nodiscard]] bool screen_quake() const noexcept { return screen_quake_; }
  // Le décor qui se tient entre la caméra et le personnage s'efface. Éteint par
  // défaut, comme le client d'origine : voir `DecorVeilView`.
  [[nodiscard]] bool decor_veil() const noexcept { return decor_veil_; }
  // LA LUEUR ÉLÉMENTAIRE : la flèche en vol et l'arme d'un joueur se teintent de
  // l'élément que le serveur dit de son attaque. Allumée par défaut.
  [[nodiscard]] bool element_glow() const noexcept { return element_glow_; }
  // LE TIR DE BAGUETTE AMÉLIORÉ : le trait d'une baguette se dessine en boule
  // d'énergie. Allumé par défaut ; éteint, le sprite du trait.
  [[nodiscard]] bool wand_orb() const noexcept { return wand_orb_; }
  // Les invocations peintes presque transparentes : aujourd'hui le faucon.
  // Éteint par défaut, comme chez le client.
  [[nodiscard]] bool summon_translucent() const noexcept { return summon_translucent_; }
  // Ce que dure le cadavre d'une créature, BORNÉ : le fichier se modifie à la
  // main. Le défaut est celui du client.
  [[nodiscard]] std::uint32_t corpse_fade_ms() const noexcept;
  // Le fondu d'une créature que le serveur fait apparaître, et celui d'un
  // acteur qui sort de vue, BORNÉS. Ceux du client par défaut ; zéro, aucun.
  [[nodiscard]] std::uint32_t appear_fade_ms() const noexcept;
  [[nodiscard]] std::uint32_t leave_fade_ms() const noexcept;
  // Ce que le geste d'un coup de compétence dure AU MOINS à l'écran, BORNÉ.
  // Zéro, le défaut : la cadence du client, que la vitesse d'attaque accélère.
  [[nodiscard]] std::uint32_t skill_gesture_floor_ms() const noexcept;
  // L'incantation ordinaire déroule son geste sur toute sa barre, au lieu d'en
  // tenir la première image. Éteint par défaut, comme le client.
  [[nodiscard]] bool cast_spans_bar() const noexcept { return cast_spans_bar_; }
  // Le post-traitement, BORNÉ : le fichier se modifie à la main.
  [[nodiscard]] ro::render::PostFxSettings post_fx() const { return ro::render::Clamped(post_fx_); }
  // LE FLOU DE MOUVEMENT quand la caméra tourne, intensité BORNÉE. Éteint par
  // défaut, et indépendant de l'interrupteur du post-traitement.
  [[nodiscard]] ro::render::SpinBlurSettings spin_blur() const;
  // Où le monde se peint : échantillons et échelle, bornés à ce qu'on propose.
  [[nodiscard]] ro::render::SceneTargetLook scene_target() const;
  // Le filtrage des textures du décor 3D. Le sol n'en reçoit jamais : voir
  // la fiche 0008.
  [[nodiscard]] ro::render::ModelTextureFilter decor_filter() const;
  // LE LISSAGE DES PERSONNAGES, BORNÉ : zéro, le filtrage du client d'origine ;
  // un, les contours agrandis redessinés. Voir `ro/render/texel_smoothing.h`.
  [[nodiscard]] float sprite_smoothing() const noexcept;
  // LE LISSAGE DU DÉCOR, sol et modèles, borné comme celui des personnages.
  [[nodiscard]] float decor_smoothing() const noexcept;
  // L'INTERPOLATION D'IMAGES : ce qui avance par tics de seize millisecondes se
  // peint entre deux tics, au lieu de sauter de l'un à l'autre. Voir
  // `ro/render/tick_blend.h`. Allumée par défaut ; seul le dessin en dépend.
  [[nodiscard]] bool frame_interpolation() const noexcept { return frame_interpolation_; }

  // Déclare les clés au fichier. ⚠ LA VALEUR DU MEMBRE EST LE DÉFAUT : il n'y
  // en a pas d'autre source.
  void Declare(SettingsFile& into);

  // Refait les lignes, à chaque image où le panneau est ouvert.
  void Compose();

  [[nodiscard]] std::span<const ro::ui::OptionRowView> rows() const noexcept { return rows_; }

  // Écrit ce que la ligne a changé. Rend faux quand la ligne n'est pas de cette
  // page : l'aiguillage continue alors ailleurs.
  bool Change(const ro::ui::OptionsWindowAction& asked);

  // `/lightmap` : bascule les ombres, et rend leur nouvel état.
  bool ToggleLightmaps();
  // `/fog` : bascule le brouillard, et rend son nouvel état.
  bool ToggleFog();

 private:
  void ComposePostFx();

  bool lightmaps_ = true;
  bool cold_light_ = false;
  bool sun_shadows_ = false;
  float ambient_occlusion_ = 0.0F;
  float effect_bloom_ = 0.0F;
  float ground_walls_ = 1.0F;
  float tilt_shift_ = 0.0F;
  float foliage_wind_ = 0.0F;
  float water_reflection_ = 0.0F;
  bool effect_lights_ = true;
  bool map_effects_unbounded_ = false;
  bool rounded_ground_ = true;
  bool shore_foam_ = true;
  bool water_depth_ = true;
  bool water_ripples_ = true;
  bool rain_ = true;
  bool puddles_ = true;
  bool snow_ = true;
  bool lava_glow_ = true;
  bool day_night_cycle_ = false;
  bool fixed_sky_ = false;
  float fixed_sky_hour_ = kNoonSkyHour;
  bool fog_ = true;
  bool screen_quake_ = true;
  bool decor_veil_ = false;
  bool element_glow_ = true;
  bool wand_orb_ = true;
  bool summon_translucent_ = false;
  // ⚠ CENT MILLISECONDES SOUS LE CLIENT : le réglage d'usine que le joueur a
  // choisi.
  std::uint32_t corpse_fade_ms_ = ro::render::kClientCorpseFadeMs - kCorpseFadeShortenedMs;
  std::uint32_t appear_fade_ms_ = ro::render::kClientAppearFadeMs;
  std::uint32_t leave_fade_ms_ = ro::render::kClientLeaveFadeMs;
  std::uint32_t skill_gesture_floor_ms_ = 0;
  bool cast_spans_bar_ = false;
  int msaa_samples_ = 0;
  int render_scale_percent_ = 100;
  int decor_filter_rank_ = 0;
  float sprite_smoothing_ = 0.0F;
  float decor_smoothing_ = 0.0F;
  bool frame_interpolation_ = true;
  ro::render::PostFxSettings post_fx_;
  ro::render::SpinBlurSettings spin_blur_;
  std::vector<ro::ui::OptionRowView> rows_;
  // Les listes déroulantes. ⚠ REFAITES À CHAQUE COMPOSITION : un libellé doit
  // vivre au moins jusqu'au dessin, et la langue peut changer entre deux.
  std::vector<const char*> msaa_names_;
  std::vector<std::string> scale_labels_;
  std::vector<const char*> scale_names_;
  std::vector<const char*> decor_names_;
  std::vector<const char*> preset_names_;
  std::vector<const char*> filter_names_;
};

}  // namespace moonclient
