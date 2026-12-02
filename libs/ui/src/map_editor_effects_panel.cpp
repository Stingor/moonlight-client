// LA SECTION « EFFETS » DU PANNEAU DE L'ÉDITEUR DE CARTE : la liste, l'ajout
// par numéro, et l'effet désigné — sa place, sa cadence, ses paramètres, la
// nuit, sa lueur, sa raison.

#include "ro/ui/map_editor_effects_panel.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "ro/core/i18n.h"
#include "ro/render/flame.h"
#include "ro/ui/hour_range_text.h"
#include "ro/ui/map_editor_row_menu.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/triple_clipboard.h"
#include "ro/ui/wheel_drag.h"

#include "imgui.h"
#include "map_editor_names_font.h"

namespace ro::ui {
namespace {

// Ce que vaut un pixel glissé et un cran de molette, sur la cadence d'un effet
// et sur la portée de sa lueur.
constexpr float kLargestEmitSpeed = 10000.0F;
constexpr WheelDrag kEmitSpeedDrag{.drag_step = 1.0F,
                                   .wheel_step = 5.0F,
                                   .lowest = 0.0F,
                                   .highest = kLargestEmitSpeed,
                                   .format = "%.0f"};
constexpr float kSmallestGlowRange = 0.5F;
constexpr float kLargestGlowRange = 2000.0F;
constexpr WheelDrag kGlowRangeDrag{.drag_step = 0.5F,
                                   .wheel_step = 1.0F,
                                   .lowest = kSmallestGlowRange,
                                   .highest = kLargestGlowRange,
                                   .format = "%.1f"};
constexpr float kParamStep = 0.01F;
// L'intensité d'une couleur de lumière : un cran de molette vaut un dixième de
// la pleine intensité. Elle ne descend pas à zéro, où la couleur perdrait sa
// teinte.
constexpr float kSmallestLightIntensity = 0.01F;
constexpr WheelDrag kLightIntensityDrag{.drag_step = 0.01F,
                                        .wheel_step = 0.1F,
                                        .lowest = kSmallestLightIntensity,
                                        .highest = kLargestLightColor,
                                        .format = "%.2f"};
// Une borne de plage d'heures : un cran de molette vaut un quart d'heure.
constexpr float kHoursPerDay = 24.0F;
constexpr WheelDrag kHourDrag{.drag_step = 0.05F,
                              .wheel_step = 0.25F,
                              .lowest = 0.0F,
                              .highest = kHoursPerDay,
                              .format = "%.2f h"};

// LE MENU DU CLIC DROIT SUR LA PLAGE D'HEURES qu'on vient de poser : la copier
// en texte, « 20:00-06:00 », ou coller celle que porte le presse-papiers, qui
// choisit la plage. Chaque entrée est grisée quand elle n'a rien à faire. Vrai
// quand Coller a changé `hours`.
[[nodiscard]] bool HourRangeMenu(MapEditorHours& hours) {
  if (!BeginSkinPopupContextItem("##plage_heures")) {
    return false;
  }
  if (ImGui::MenuItem(core::Tr("Copier la plage"), nullptr, false, hours.chosen)) {
    ImGui::SetClipboardText(
        HourRangeText(HourRange{.from_hour = hours.from_hour, .to_hour = hours.to_hour}).c_str());
  }
  bool pasted = false;
  const std::optional<HourRange> read = ClipboardHourRange();
  if (ImGui::MenuItem(core::Tr("Coller la plage"), nullptr, false, read.has_value())) {
    hours = MapEditorHours{.chosen = true, .from_hour = read->from_hour, .to_hour = read->to_hour};
    pasted = true;
  }
  EndSkinPopup();
  return pasted;
}

// LES FACTEURS DU DESSIN D'UNE FLAMME : sa carrure, ses quantités, sa teinte et
// sa vivacité, chacun dans les bornes que le document relit.
constexpr WheelDrag kFlameShapeDrag{.drag_step = 0.01F,
                                    .wheel_step = 0.1F,
                                    .lowest = mapedit::kFlameLookShapeLeast,
                                    .highest = mapedit::kFlameLookShapeMost,
                                    .format = "%.2f"};
constexpr WheelDrag kFlameAmountDrag{.drag_step = 0.01F,
                                     .wheel_step = 0.1F,
                                     .lowest = 0.0F,
                                     .highest = mapedit::kFlameLookAmountMost,
                                     .format = "%.2f"};
constexpr WheelDrag kFlameHueDrag{.drag_step = 1.0F,
                                  .wheel_step = 10.0F,
                                  .lowest = -mapedit::kFlameLookHueMost,
                                  .highest = mapedit::kFlameLookHueMost,
                                  .format = "%.0f°"};
constexpr WheelDrag kFlameSaturationDrag{.drag_step = 0.01F,
                                         .wheel_step = 0.1F,
                                         .lowest = 0.0F,
                                         .highest = mapedit::kFlameLookSaturationMost,
                                         .format = "%.2f"};

// LE DESSIN DE LA FLAMME d'un effet qui se dessine en flamme calculée : la case
// qui le règle, puis ses facteurs. Vrai quand la case a basculé.
bool FlameLookFields(bool& tuned, MapEditorFlame& flame, const SkinArt& art,
                     WheelDragResult& moved) {
  const bool toggled = SkinCheckBox(core::Tr("Flamme réglée"), &tuned, art);
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", core::Tr("La forme, l'agitation, la couleur, les braises et la lueur "
                                     "de la flamme, en facteurs de la flamme ordinaire. La "
                                     "taille reste le premier paramètre."));
  }
  if (!tuned) {
    return toggled;
  }
  for (const WheelDragResult field :
       {WheelDragFloat(core::Tr("Hauteur de la flamme"), flame.height, kFlameShapeDrag),
        WheelDragFloat(core::Tr("Largeur de la flamme"), flame.width, kFlameShapeDrag),
        WheelDragFloat(core::Tr("Agitation"), flame.agitation, kFlameAmountDrag),
        WheelDragFloat(core::Tr("Teinte"), flame.hue_degrees, kFlameHueDrag),
        WheelDragFloat(core::Tr("Vivacité"), flame.saturation, kFlameSaturationDrag),
        WheelDragFloat(core::Tr("Braises"), flame.embers, kFlameAmountDrag),
        WheelDragFloat(core::Tr("Lueur de la flamme"), flame.halo, kFlameAmountDrag)}) {
    moved.changed |= field.changed;
    moved.released |= field.released;
  }
  return toggled;
}

using WhyBuffer = std::array<char, MapEditorPanelState::kWhyCapacity>;

// LA SAISIE D'UNE RAISON, et l'effet dont elle est la saisie.
struct WhyField {
  WhyBuffer& text;
  std::optional<std::size_t>& of;
  bool& typing;
  // La police des noms de fichiers : voir `MapEditorPanelState::names_font`.
  ImFont* font = nullptr;
};

// UNE LIGNE DE LA LISTE, dans la police des noms : sa raison cite souvent un
// fichier au nom coréen. Vrai quand elle est cliquée.
bool NamedSelectable(const std::string& label, bool chosen, ImFont* font) {
  const NamesFont names(font);
  return ImGui::Selectable(label.c_str(), chosen);
}

// Ce que les champs d'un effet ont fait à l'image.
struct EffectFieldsResult {
  // Une valeur a changé, un glissé s'est relâché, une case a basculé.
  bool changed = false;
  bool released = false;
  bool toggled = false;
};

// LES CHAMPS D'UN EFFET AJOUTÉ : son numéro, sa position en cases, sa cadence,
// ses paramètres, la nuit, sa lueur et sa raison. `chosen` : l'effet dont la
// raison se saisit ; un autre la recharge.
EffectFieldsResult DrawEffectFields(MapEditorEffect& effect, std::size_t chosen, MapCubes cubes,
                                    WhyField why, const SkinArt& art) {
  EffectFieldsResult result;
  result.changed |= ImGui::InputInt(core::Tr("Numéro de l'effet"), &effect.number);
  result.released |= ImGui::IsItemDeactivatedAfterEdit();
  const WheelDragResult moved =
      PositionInCells(core::Tr("Position (cases, hauteur)"), effect.position, cubes);
  result.toggled |= PositionClipboardMenu("position", effect.position, cubes);
  const WheelDragResult paced =
      WheelDragFloat(core::Tr("Cadence"), effect.emit_speed, kEmitSpeedDrag);
  result.changed |= moved.changed || paced.changed;
  result.released |= moved.released || paced.released;
  result.changed |= ImGui::DragFloat4(core::Tr("Paramètres"), effect.param.data(), kParamStep);
  result.released |= ImGui::IsItemDeactivatedAfterEdit();
  result.toggled |= SkinCheckBox(core::Tr("La nuit seulement"), &effect.night_only, art);
  if (effect.night_only) {
    WheelDragResult hours_moved;
    result.toggled |= LitHoursFields(effect.hours, art, hours_moved);
    result.changed |= hours_moved.changed;
    result.released |= hours_moved.released;
  }
  result.toggled |= SkinCheckBox(core::Tr("Éclaire"), &effect.glows, art);
  if (effect.glows) {
    const WheelDragResult colored = LightColorFields(effect.glow_color);
    result.changed |= colored.changed;
    result.released |= colored.released;
    const WheelDragResult reach =
        WheelDragFloat(core::Tr("Portée"), effect.glow_range, kGlowRangeDrag);
    result.changed |= reach.changed;
    result.released |= reach.released;
    result.toggled |= SkinCheckBox(core::Tr("Vacille"), &effect.glow_flicker, art);
    result.toggled |= SkinCheckBox(core::Tr("Projette des ombres"), &effect.glow_shadow, art);
    SkinTooltip(ShadowHelp());
  }
  if (render::EffectIsDrawnAsFlame(static_cast<std::uint32_t>(effect.number))) {
    WheelDragResult shaped;
    result.toggled |= FlameLookFields(effect.flame_tuned, effect.flame, art, shaped);
    result.changed |= shaped.changed;
    result.released |= shaped.released;
  }
  const std::string_view typed(why.text.data(), strnlen(why.text.data(), why.text.size()));
  if (why.of != chosen || (!why.typing && typed != effect.why)) {
    why.text.fill('\0');
    const std::size_t kept = std::min(effect.why.size(), why.text.size() - 1);
    std::copy_n(effect.why.begin(), kept, why.text.begin());
    why.of = chosen;
  }
  {
    // La raison cite souvent un fichier au nom coréen.
    const NamesFont names(why.font);
    static_cast<void>(ImGui::InputText(core::Tr("Pourquoi"), why.text.data(), why.text.size()));
  }
  why.typing = ImGui::IsItemActive();
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    effect.why = std::string(why.text.data(), strnlen(why.text.data(), why.text.size()));
    result.changed = true;
    result.released = true;
  }
  return result;
}

// LES EFFETS DE LA CARTE : la liste des objets d'effet du RSW, et celui qu'on
// règle — sa place, masqué, la nuit, sa lueur, sa raison.
void DrawMapEffects(const MapEditorView& view, MapEditorPanelState& panel,
                    std::vector<MapEditorIntent>& intents, const SkinArt& art) {
  ImGui::SeparatorText(core::Tr("Effets de la carte"));
  if (view.map_effects.empty()) {
    ImGui::TextDisabled("%s", core::Tr("Cette carte n'a aucun effet."));
    return;
  }
  for (const MapEditorMapEffect& effect : view.map_effects) {
    const std::array<float, 3> cells = CellsOfNative(effect.position, view.map_cubes);
    const std::string label = std::format(
        "{}{} — #{} — {:.1f} {:.1f} {:.1f}{}{}##effet_carte{}", effect.edited ? "✎ " : "",
        effect.effect_index, effect.number, cells[0], cells[1], cells[2],
        effect.hidden ? std::format(" ({})", core::Tr("masqué")) : std::string(),
        WhyTag(effect.why), effect.effect_index);
    const bool chosen = view.selected_map_effect == effect.effect_index;
    if (NamedSelectable(label, chosen, panel.names_font)) {
      intents.emplace_back(
          map_editor::SelectMapEffect{chosen ? std::nullopt : std::optional(effect.effect_index)});
    }
    DrawMapEditorRowMenu(
        MapEditorRowMenu{.select = map_editor::SelectMapEffect{effect.effect_index},
                         .remove_label = effect.hidden ? core::Tr("Afficher") : core::Tr("Masquer"),
                         .revert = effect.edited
                                       ? std::optional<MapEditorIntent>(
                                             map_editor::RevertMapEffect{effect.effect_index})
                                       : std::nullopt,
                         .cells = cells,
                         .move_to = [&effect, cubes = view.map_cubes](
                                        const std::array<float, 3>& pasted) -> MapEditorIntent {
                           map_editor::SetMapEffect set{
                               .index = effect.effect_index, .effect = effect, .released = true};
                           set.effect.position = NativeOfCells(pasted, cubes);
                           return set;
                         }},
        intents);
  }
  if (!view.selected_map_effect.has_value() ||
      *view.selected_map_effect >= view.map_effects.size()) {
    return;
  }
  const std::size_t index = *view.selected_map_effect;
  ImGui::PushID("effet_carte");
  map_editor::SetMapEffect set{
      .index = index, .effect = view.map_effects[index], .released = false};
  bool changed = false;
  bool released = false;
  const WheelDragResult moved =
      PositionInCells(core::Tr("Position (cases, hauteur)"), set.effect.position, view.map_cubes);
  changed |= moved.changed;
  released |= moved.released;
  bool toggled = PositionClipboardMenu("position", set.effect.position, view.map_cubes);
  toggled |= SkinCheckBox(core::Tr("Masquer"), &set.effect.hidden, art);
  toggled |= SkinCheckBox(core::Tr("La nuit seulement"), &set.effect.night_only, art);
  if (set.effect.night_only) {
    WheelDragResult hours_moved;
    toggled |= LitHoursFields(set.effect.hours, art, hours_moved);
    changed |= hours_moved.changed;
    released |= hours_moved.released;
  }
  toggled |= SkinCheckBox(core::Tr("Éclaire"), &set.effect.glows, art);
  if (set.effect.glows) {
    const WheelDragResult colored = LightColorFields(set.effect.glow_color);
    changed |= colored.changed;
    released |= colored.released;
    const WheelDragResult reach =
        WheelDragFloat(core::Tr("Portée"), set.effect.glow_range, kGlowRangeDrag);
    changed |= reach.changed;
    released |= reach.released;
    toggled |= SkinCheckBox(core::Tr("Vacille"), &set.effect.glow_flicker, art);
    toggled |= SkinCheckBox(core::Tr("Projette des ombres"), &set.effect.glow_shadow, art);
    SkinTooltip(ShadowHelp());
  }
  if (render::EffectIsDrawnAsFlame(static_cast<std::uint32_t>(set.effect.number))) {
    WheelDragResult shaped;
    toggled |= FlameLookFields(set.effect.flame_tuned, set.effect.flame, art, shaped);
    changed |= shaped.changed;
    released |= shaped.released;
  }
  const std::string_view typed(panel.map_effect_why.data(),
                               strnlen(panel.map_effect_why.data(), panel.map_effect_why.size()));
  if (panel.map_effect_why_of != view.selected_map_effect ||
      (!panel.map_effect_why_typing && typed != set.effect.why)) {
    panel.map_effect_why.fill('\0');
    const std::size_t kept = std::min(set.effect.why.size(), panel.map_effect_why.size() - 1);
    std::copy_n(set.effect.why.begin(), kept, panel.map_effect_why.begin());
    panel.map_effect_why_of = view.selected_map_effect;
  }
  {
    const NamesFont names(panel.names_font);
    static_cast<void>(ImGui::InputText(core::Tr("Pourquoi"), panel.map_effect_why.data(),
                                       panel.map_effect_why.size()));
  }
  panel.map_effect_why_typing = ImGui::IsItemActive();
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    set.effect.why = std::string(panel.map_effect_why.data(),
                                 strnlen(panel.map_effect_why.data(), panel.map_effect_why.size()));
    changed = true;
    released = true;
  }
  if (changed || released || toggled) {
    set.released = released || toggled || !ImGui::IsAnyItemActive();
    intents.emplace_back(std::move(set));
  }
  ImGui::BeginDisabled(!view.map_effects[index].edited);
  if (SkinButton(core::Tr("Rétablir l'effet"), art)) {
    intents.emplace_back(map_editor::RevertMapEffect{index});
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (SkinButton(core::Tr("Centrer"), art)) {
    intents.emplace_back(map_editor::Focus{});
  }
  ImGui::PopID();
}

}  // namespace

const char* ShadowHelp() {
  return core::Tr(
      "Décochez pour une lumière posée DANS un modèle du décor — une lanterne, un lampion : le "
      "modèle la boucherait et noircirait ce qu'il cache. Seules les quatre lumières qui portent "
      "ombre les plus proches de la caméra en projettent une.");
}

float LightIntensityOf(const std::array<float, 3>& color) {
  return std::max({color[0], color[1], color[2]});
}

std::array<float, 3> WithLightIntensity(const std::array<float, 3>& color, float intensity) {
  const float before = LightIntensityOf(color);
  if (before <= 0.0F) {
    return {intensity, intensity, intensity};
  }
  const float scale = intensity / before;
  return {color[0] * scale, color[1] * scale, color[2] * scale};
}

WheelDragResult LightColorFields(std::array<float, 3>& color) {
  WheelDragResult result;
  result.changed |= ImGui::ColorEdit3(core::Tr("Couleur"), color.data(),
                                      ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
  result.released |= ImGui::IsItemDeactivatedAfterEdit();
  float intensity = LightIntensityOf(color);
  const WheelDragResult strength =
      WheelDragFloat(core::Tr("Intensité"), intensity, kLightIntensityDrag);
  if (strength.changed) {
    color = WithLightIntensity(color, intensity);
  }
  result.changed |= strength.changed;
  result.released |= strength.released;
  return result;
}

std::string WhyTag(std::string_view why) {
  if (why.empty()) {
    return {};
  }
  std::string tag = " — ";
  for (const char letter : why) {
    tag += letter;
    if (letter == '#' && tag.ends_with("##")) {
      tag.insert(tag.size() - 1, " ");
    }
  }
  return tag;
}

bool LitHoursFields(MapEditorHours& hours, const SkinArt& art, WheelDragResult& moved) {
  // La case et ses bornes forment un groupe : le clic droit sur l'un d'eux ouvre
  // le menu de la plage.
  ImGui::BeginGroup();
  bool toggled = SkinCheckBox(core::Tr("Plage d'heures"), &hours.chosen, art);
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", core::Tr("Suit l'heure du serveur quand le ciel en a une — le cycle "
                                     "jour et nuit ; sinon, la nuit du serveur décide."));
  }
  if (hours.chosen) {
    for (const WheelDragResult field :
         {WheelDragFloat(core::Tr("De (heure)"), hours.from_hour, kHourDrag),
          WheelDragFloat(core::Tr("À (heure)"), hours.to_hour, kHourDrag)}) {
      moved.changed |= field.changed;
      moved.released |= field.released;
    }
  }
  ImGui::EndGroup();
  toggled |= HourRangeMenu(hours);
  return toggled;
}

void DrawEffects(const MapEditorView& view, MapEditorPanelState& panel,
                 std::vector<MapEditorIntent>& intents, const SkinArt& art) {
  // Les effets de la carte d'abord : ce sont eux qu'on vient d'abord régler.
  DrawMapEffects(view, panel, intents, art);
  ImGui::SeparatorText(core::Tr("Effets ajoutés"));
  static_cast<void>(ImGui::InputInt(core::Tr("Numéro de l'effet"), &panel.effect_number));
  if (SkinButton(core::Tr("Ajouter un effet"), art)) {
    intents.emplace_back(map_editor::AddEffect{panel.effect_number});
  }
  for (std::size_t slot = 0; slot < view.effects.size(); ++slot) {
    const MapEditorEffect& effect = view.effects[slot];
    // Il se reconnaît à sa case, comme sur la minicarte.
    const std::array<float, 3> cells = CellsOfNative(effect.position, view.map_cubes);
    const std::string label =
        std::format("{} {} — #{} — {:.1f} {:.1f} {:.1f}{}##effet{}", core::Tr("Effet"), slot,
                    effect.number, cells[0], cells[1], cells[2], WhyTag(effect.why), slot);
    const bool chosen = view.selected_effect == slot;
    if (NamedSelectable(label, chosen, panel.names_font)) {
      intents.emplace_back(map_editor::SelectEffect{chosen ? std::nullopt : std::optional(slot)});
    }
    DrawMapEditorRowMenu(
        MapEditorRowMenu{.select = map_editor::SelectEffect{slot},
                         .remove_label = core::Tr("Supprimer"),
                         .cells = cells,
                         .move_to = [&effect, slot, cubes = view.map_cubes](
                                        const std::array<float, 3>& pasted) -> MapEditorIntent {
                           map_editor::SetEffect set{
                               .slot = slot, .effect = effect, .released = true};
                           set.effect.position = NativeOfCells(pasted, cubes);
                           return set;
                         }},
        intents);
  }
  if (!view.selected_effect.has_value() || *view.selected_effect >= view.effects.size()) {
    return;
  }
  const std::size_t slot = *view.selected_effect;
  // Ses champs portent les noms de ceux du modèle : un autre espace d'ID.
  ImGui::PushID("effet");
  map_editor::SetEffect set{.slot = slot, .effect = view.effects[slot], .released = false};
  const EffectFieldsResult fields = DrawEffectFields(
      set.effect, slot, view.map_cubes,
      WhyField{panel.effect_why, panel.effect_why_of, panel.effect_why_typing, panel.names_font},
      art);
  if (fields.changed || fields.released || fields.toggled) {
    set.released = fields.released || fields.toggled || !ImGui::IsAnyItemActive();
    intents.emplace_back(std::move(set));
  }
  if (SkinButton(core::Tr("Retirer l'effet"), art)) {
    intents.emplace_back(map_editor::RemoveEffect{slot});
  }
  ImGui::SameLine();
  if (SkinButton(core::Tr("Centrer"), art)) {
    intents.emplace_back(map_editor::Focus{});
  }
  ImGui::PopID();
}

// LES CARTES OÙ L'EFFET DE MODÈLE DÉSIGNÉ SE LÈVE : une liste saisie comme sa
// raison, et le bouton qui la réduit à la carte affichée. Vrai quand elle a
// changé.
bool ModelEffectMapsField(const MapEditorView& view, MapEditorPanelState& panel, std::size_t slot,
                          MapEditorEffect& effect, const SkinArt& art) {
  const std::string_view typed(
      panel.model_effect_maps.data(),
      strnlen(panel.model_effect_maps.data(), panel.model_effect_maps.size()));
  if (panel.model_effect_maps_of != slot ||
      (!panel.model_effect_maps_typing && typed != effect.on_maps)) {
    panel.model_effect_maps.fill('\0');
    const std::size_t kept = std::min(effect.on_maps.size(), panel.model_effect_maps.size() - 1);
    std::copy_n(effect.on_maps.begin(), kept, panel.model_effect_maps.begin());
    panel.model_effect_maps_of = slot;
  }
  static_cast<void>(ImGui::InputText(core::Tr("Cartes"), panel.model_effect_maps.data(),
                                     panel.model_effect_maps.size()));
  panel.model_effect_maps_typing = ImGui::IsItemActive();
  bool changed = false;
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    effect.on_maps =
        std::string(panel.model_effect_maps.data(),
                    strnlen(panel.model_effect_maps.data(), panel.model_effect_maps.size()));
    changed = true;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s",
                      core::Tr("Les seules cartes où cet effet se lève, séparées par des "
                               "virgules ; vide : sur toutes. Une carte d'origine qui pose "
                               "déjà ses flammes sur ce modèle n'en reçoit pas une seconde."));
  }
  if (SkinButton(core::Tr("Cette carte seulement"), art)) {
    effect.on_maps = view.map_name;
    changed = true;
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(effect.on_maps.empty());
  if (SkinButton(core::Tr("Toutes les cartes"), art)) {
    effect.on_maps.clear();
    changed = true;
  }
  ImGui::EndDisabled();
  return changed;
}

void DrawModelEffects(const MapEditorView& view, MapEditorPanelState& panel,
                      std::vector<MapEditorIntent>& intents, const SkinArt& art) {
  ImGui::SeparatorText(core::Tr("Effets de ce type de modèle"));
  // LE NUMÉRO EST CELUI DE « Ajouter un effet », les flammes par défaut, et
  // l'effet se pose au centre de la boîte : au cœur d'un brasero plutôt qu'à
  // son pied. Le champ porte le libellé de celui des effets ajoutés, peint dans
  // le même panneau : un autre espace d'ID.
  ImGui::PushID("assigner_effet_modele");
  static_cast<void>(ImGui::InputInt(core::Tr("Numéro de l'effet"), &panel.effect_number));
  ImGui::PopID();
  if (SkinButton(core::Tr("Assigner un effet à ce type de modèle"), art)) {
    intents.emplace_back(map_editor::AddModelEffect{
        .number = panel.effect_number, .position = view.selected_center.value_or(view.position)});
  }
  SkinTooltip(
      core::Tr("Toutes les poses de ce fichier, sur toutes les cartes, le portent. Il "
               "s'enregistre dans le document commun @model_lights, publié avec la "
               "carte."));
  for (const MapEditorModelEffect& shown : view.model_effects) {
    const std::array<float, 3> cells = CellsOfNative(shown.effect.position, view.map_cubes);
    // UN EFFET RÉSERVÉ À D'AUTRES CARTES se liste quand même, pour qu'on le règle,
    // et le dit.
    const std::string elsewhere =
        shown.on_this_map ? std::string() : std::format(" ({})", core::Tr("pas sur cette carte"));
    const std::string label =
        std::format("{} {} — #{} — {:.1f} {:.1f} {:.1f}{}{}##effet_modele{}",
                    core::Tr("Effet de modèle"), shown.slot, shown.effect.number, cells[0],
                    cells[1], cells[2], elsewhere, WhyTag(shown.effect.why), shown.slot);
    const bool chosen = view.selected_model_effect == shown.slot;
    if (NamedSelectable(label, chosen, panel.names_font)) {
      intents.emplace_back(
          map_editor::SelectModelEffect{chosen ? std::nullopt : std::optional(shown.slot)});
    }
  }
  const auto chosen = std::ranges::find(
      view.model_effects, view.selected_model_effect,
      [](const MapEditorModelEffect& shown) { return std::optional<std::size_t>(shown.slot); });
  if (chosen == view.model_effects.end()) {
    return;
  }
  ImGui::PushID("effet_modele");
  map_editor::SetModelEffect set{.slot = chosen->slot, .effect = chosen->effect, .released = false};
  const EffectFieldsResult fields =
      DrawEffectFields(set.effect, chosen->slot, view.map_cubes,
                       WhyField{panel.model_effect_why, panel.model_effect_why_of,
                                panel.model_effect_why_typing, panel.names_font},
                       art);
  const bool maps_changed = ModelEffectMapsField(view, panel, chosen->slot, set.effect, art);
  if (fields.changed || fields.released || fields.toggled || maps_changed) {
    set.released = fields.released || fields.toggled || maps_changed || !ImGui::IsAnyItemActive();
    intents.emplace_back(std::move(set));
  }
  if (SkinButton(core::Tr("Retirer l'effet de modèle"), art)) {
    intents.emplace_back(map_editor::RemoveModelEffect{chosen->slot});
  }
  ImGui::PopID();
}

}  // namespace ro::ui
