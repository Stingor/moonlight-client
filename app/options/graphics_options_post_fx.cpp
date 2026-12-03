#include "ro/core/i18n.h"

#include "options/graphics_option_rows.h"
#include "options/graphics_options.h"

namespace moonclient {
namespace {

using graphics_rows::Choice;
using graphics_rows::IdOf;
using graphics_rows::kCustomPresetRank;
using graphics_rows::Slider;
using graphics_rows::Toggle;
using ro::core::Tr;
using ro::core::TrText;
using ro::render::PostFxPreset;
using ro::render::PostFxSettings;
using ro::ui::OptionKind;
using ro::ui::OptionRowView;

// Deux réglages égaux champ par champ, l'interrupteur mis à part.
bool SameLook(const PostFxSettings& left, const PostFxSettings& right) {
  return left.brightness == right.brightness && left.contrast == right.contrast &&
         left.gamma == right.gamma && left.saturation == right.saturation &&
         left.temperature == right.temperature && left.filter == right.filter &&
         left.vignette == right.vignette && left.grain == right.grain &&
         left.aberration == right.aberration && left.sharpen == right.sharpen &&
         left.fxaa == right.fxaa && left.fxaa_strength == right.fxaa_strength;
}

// Le préréglage que les réglages suivent, en rang de la liste — après
// « Personnalisé » —, ou `kCustomPresetRank` s'ils n'en suivent aucun.
int PresetRankOf(const PostFxSettings& settings) {
  for (int preset = 0; preset < static_cast<int>(PostFxPreset::kCount); ++preset) {
    if (SameLook(settings, ro::render::PresetSettings(static_cast<PostFxPreset>(preset)))) {
      return preset + 1;
    }
  }
  return kCustomPresetRank;
}

}  // namespace

void GraphicsOptions::ComposePostFx() {
  // LE FLOU DE MOUVEMENT, HORS DE L'INTERRUPTEUR : il ne dépend d'aucun réglage
  // du post-traitement.
  const ro::render::SpinBlurSettings spin = spin_blur();
  rows_.push_back(Toggle(GraphicsRow::kSpinBlur, Tr("Flou de mouvement"),
                         Tr("Quand tu fais tourner ou incliner la caméra, le monde s'étire le long "
                            "de sa rotation, autour du point qu'elle regarde. Quand ton personnage "
                            "marche, ou que la caméra saute d'un cran, l'image reste nette. Les "
                            "noms, les jauges et l'interface ne sont jamais floutés."),
                         nullptr, spin.enabled));
  rows_.back().heading = Tr("Effets d'écran");
  rows_.push_back(Slider(GraphicsRow::kSpinBlurStrength, Tr("Intensité du flou"), spin.strength,
                         ro::render::kSpinBlurStrengthRange));
  rows_.back().indented = true;
  rows_.back().disabled = !spin.enabled;

  rows_.push_back(Toggle(GraphicsRow::kPostFx, Tr("Post-processing (effets d'écran)"),
                         Tr("Étalonnage, effets d'écran et anticrénelage, sur le monde : terrain, "
                            "décor, personnages et effets. Les noms, les jauges et l'interface "
                            "restent tels quels."),
                         nullptr, post_fx_.enabled));
  // TOUT CE QUI SUIT DÉPEND DE L'INTERRUPTEUR : grisé quand il est éteint, pour
  // qu'on voie ce qu'on retrouvera en le rallumant.
  const std::size_t governed_from = rows_.size();

  preset_names_ = {TrText("Personnalisé"), TrText("Neutre"), TrText("Nuit"),
                   TrText("Cinéma"),       TrText("Rétro"),  TrText("N&B")};
  const PostFxSettings shown = ro::render::Clamped(post_fx_);
  rows_.push_back(Choice(GraphicsRow::kPreset, Tr("Préréglage"),
                         Tr("Remplace tous les réglages ci-dessous. « Personnalisé » dit que les "
                            "réglages ne suivent aucun préréglage."),
                         preset_names_, PresetRankOf(shown)));

  rows_.push_back(Slider(GraphicsRow::kBrightness, Tr("Luminosité"), shown.brightness,
                         ro::render::kBrightnessRange));
  rows_.back().heading = Tr("Couleur");
  rows_.push_back(
      Slider(GraphicsRow::kContrast, Tr("Contraste"), shown.contrast, ro::render::kContrastRange));
  rows_.push_back(Slider(GraphicsRow::kGamma, Tr("Gamma"), shown.gamma, ro::render::kGammaRange));
  rows_.push_back(Slider(GraphicsRow::kSaturation, Tr("Saturation"), shown.saturation,
                         ro::render::kSaturationRange));
  rows_.push_back(Slider(GraphicsRow::kTemperature, Tr("Température"), shown.temperature,
                         ro::render::kTemperatureRange));
  filter_names_ = {TrText("Aucun"), TrText("Noir & blanc"), TrText("Sépia"), TrText("Négatif"),
                   TrText("Daltonien")};
  rows_.push_back(Choice(GraphicsRow::kFilter, Tr("Filtre"), nullptr, filter_names_, shown.filter));

  rows_.push_back(
      Slider(GraphicsRow::kVignette, Tr("Vignette"), shown.vignette, ro::render::kEffectRange));
  rows_.back().heading = Tr("Effets");
  rows_.push_back(Slider(GraphicsRow::kGrain, Tr("Grain"), shown.grain, ro::render::kEffectRange));
  rows_.push_back(Slider(GraphicsRow::kAberration, Tr("Aberration"), shown.aberration,
                         ro::render::kEffectRange));
  rows_.push_back(
      Slider(GraphicsRow::kSharpen, Tr("Netteté"), shown.sharpen, ro::render::kEffectRange));
  rows_.push_back(
      Toggle(GraphicsRow::kFxaa, Tr("FXAA (anti-crénelage)"), nullptr, nullptr, shown.fxaa));
  rows_.push_back(Slider(GraphicsRow::kFxaaStrength, Tr("Force FXAA"), shown.fxaa_strength,
                         ro::render::kEffectRange));
  // ⚠ JUSQU'À UN : le post-traitement ne voit que le monde, et le texte des noms
  // comme de l'interface reste net quoi qu'on pousse.
  rows_.back().help =
      Tr("Le mélange du résultat de l'anticrénelage avec l'image. Il ne touche "
         "que le monde : les noms et l'interface restent nets à toute force.");
  rows_.back().indented = true;
  rows_.back().disabled = !shown.fxaa;
  rows_.push_back(OptionRowView{.id = IdOf(GraphicsRow::kReset),
                                .label = Tr("Réinitialiser"),
                                .kind = OptionKind::kAction,
                                .small_button = true});

  for (std::size_t rank = governed_from; rank < rows_.size(); ++rank) {
    rows_[rank].disabled = rows_[rank].disabled || !post_fx_.enabled;
  }
}

}  // namespace moonclient
