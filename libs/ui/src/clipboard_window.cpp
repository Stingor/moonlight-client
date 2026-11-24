#include "ro/ui/clipboard_window.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_name.h"

#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// ── LES MESURES ─────────────────────────────────────────────────────────────
constexpr float kFirstWidthPixels = 360.0F;
constexpr float kFirstHeightPixels = 420.0F;
constexpr float kLeastWidthPixels = 260.0F;
constexpr float kLeastHeightPixels = 200.0F;
// La pastille du genre : sa marge intérieure, son arrondi.
constexpr float kBadgePaddingPixels = 4.0F;
constexpr float kBadgeRoundingPixels = 3.0F;
// Le point d'une copie épinglée, à gauche du numéro.
constexpr float kPinDotRadiusPixels = 3.0F;
// Ce qu'une infobulle montre au plus d'un texte : au-delà, on coupe.
constexpr std::size_t kTooltipMostBytes = 600;
constexpr float kTooltipWidthPixels = 360.0F;
// L'aperçu d'une ligne, en octets, avant les points de suspension.
constexpr std::size_t kPreviewMostBytes = 160;
// Au-delà, le brouillon défile au lieu de grandir.
constexpr std::size_t kEditorMostRows = 6;

// ── LES ÂGES ────────────────────────────────────────────────────────────────
constexpr std::uint32_t kSecondsPerMinute = 60;
constexpr std::uint32_t kSecondsPerHour = 3600;
// En deçà, une copie est « à l'instant ».
constexpr std::uint32_t kJustNowSeconds = 10;

// ── LES GENRES ──────────────────────────────────────────────────────────────
constexpr std::string_view kWebSchemeSecure = "https://";
constexpr std::string_view kWebScheme = "http://";
constexpr std::string_view kWebTag = "<URL>";
constexpr std::array<std::string_view, 2> kItemTags = {"<ITEM>", "<ITEML>"};
constexpr std::array<std::string_view, 2> kPlaceTags = {"<NAVI>", "<NAVIL>"};
constexpr std::string_view kMonsterOpen = "<MOBL>";
constexpr std::string_view kMonsterClose = "</MOBL>";
// Les champs d'un `<MOBL>` avant le nom : l'identifiant, puis le rang.
constexpr std::size_t kMonsterFieldsBeforeName = 2;
constexpr std::string_view kPayloadOpen = "<INFO>";
constexpr std::string_view kPayloadClose = "</INFO>";
constexpr std::size_t kTripleCount = 3;

[[nodiscard]] bool ContainsAny(std::string_view text, std::span<const std::string_view> needles) {
  return std::ranges::any_of(needles, [&](std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
  });
}

[[nodiscard]] bool IsBlank(char letter) {
  return letter == ' ' || letter == '\t' || letter == '\r' || letter == '\n';
}

[[nodiscard]] std::string_view Trimmed(std::string_view text) {
  while (!text.empty() && IsBlank(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && IsBlank(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// Un nombre écrit en décimal, signe et virgule compris.
[[nodiscard]] bool IsNumberWord(std::string_view word) {
  if (word.empty()) {
    return false;
  }
  if (word.front() == '-' || word.front() == '+') {
    word.remove_prefix(1);
  }
  bool digit_seen = false;
  bool point_seen = false;
  for (const char letter : word) {
    if (letter >= '0' && letter <= '9') {
      digit_seen = true;
    } else if ((letter == '.' || letter == ',') && !point_seen) {
      point_seen = true;
    } else {
      return false;
    }
  }
  return digit_seen;
}

// Les mots séparés par des blancs, comptés jusqu'à `most` + 1.
[[nodiscard]] std::size_t CountNumberWords(std::string_view text, std::size_t most, bool& all) {
  std::size_t count = 0;
  all = true;
  std::size_t at = 0;
  while (at < text.size() && count <= most) {
    while (at < text.size() && IsBlank(text[at])) {
      ++at;
    }
    const std::size_t start = at;
    while (at < text.size() && !IsBlank(text[at])) {
      ++at;
    }
    if (at > start) {
      ++count;
      all = all && IsNumberWord(text.substr(start, at - start));
    }
  }
  return count;
}

// Le texte d'une couleur à part pour chaque genre : la pastille se reconnaît
// avant de se lire.
struct KindBadge {
  const char* label = nullptr;
  ImU32 ink = 0;
};

[[nodiscard]] KindBadge BadgeOf(ClipKind kind) {
  const SkinLook& look = PaintingLook();
  switch (kind) {
    case ClipKind::kLines:
      return {.label = core::Tr("Extrait"), .ink = look.faint_text};
    case ClipKind::kNumber:
      return {.label = core::Tr("Numéro"), .ink = look.info_text};
    case ClipKind::kTriple:
      return {.label = core::Tr("Position"), .ink = look.info_text};
    case ClipKind::kWebAddress:
      return {.label = core::Tr("Adresse"), .ink = look.link};
    case ClipKind::kItem:
      return {.label = core::Tr("Item"), .ink = look.good_text};
    case ClipKind::kPlace:
      return {.label = core::Tr("Lieu"), .ink = look.warn_text};
    case ClipKind::kMonster:
      return {.label = core::Tr("Monstre"), .ink = look.bad_text};
    case ClipKind::kAnimation:
      return {.label = core::Tr("GIF"), .ink = look.bad_text};
    case ClipKind::kPicture:
      return {.label = core::Tr("Image"), .ink = look.bad_text};
    case ClipKind::kText:
      break;
  }
  return {.label = core::Tr("Texte"), .ink = look.text};
}

// La largeur de la pastille la plus large, pour que les aperçus s'alignent.
[[nodiscard]] float WidestBadge() {
  constexpr std::array kKinds = {ClipKind::kText,   ClipKind::kLines,      ClipKind::kNumber,
                                 ClipKind::kTriple, ClipKind::kWebAddress, ClipKind::kItem,
                                 ClipKind::kPlace,  ClipKind::kMonster,    ClipKind::kAnimation,
                                 ClipKind::kPicture};
  float widest = 0.0F;
  for (const ClipKind kind : kKinds) {
    widest = std::max(widest, ImGui::CalcTextSize(BadgeOf(kind).label).x);
  }
  return widest + (Px(kBadgePaddingPixels) * 2.0F);
}

void PaintBadge(ImDrawList& into, ImVec2 top_left, float width, float height, ClipKind kind) {
  const KindBadge badge = BadgeOf(kind);
  const ImVec2 bottom_right(top_left.x + width, top_left.y + height);
  // Le fond reprend l'encre, très pâle : la pastille reste lisible sur
  // n'importe quel habillage.
  constexpr int kWashAlpha = 40;
  const ImU32 wash =
      (badge.ink & ~IM_COL32_A_MASK) | (static_cast<ImU32>(kWashAlpha) << IM_COL32_A_SHIFT);
  into.AddRectFilled(top_left, bottom_right, wash, Px(kBadgeRoundingPixels));
  const ImVec2 size = ImGui::CalcTextSize(badge.label);
  into.AddText(
      ImVec2(top_left.x + ((width - size.x) * 0.5F), top_left.y + ((height - size.y) * 0.5F)),
      badge.ink, badge.label);
}

[[nodiscard]] std::string Clipped(std::string_view text, std::size_t most_bytes) {
  if (text.size() <= most_bytes) {
    return std::string(text);
  }
  // Recule jusqu'au début d'un caractère : couper un UTF-8 en son milieu
  // laisserait un « ? » au bout.
  constexpr unsigned char kContinuationMask = 0xC0;
  constexpr unsigned char kContinuationBits = 0x80;
  std::size_t cut = most_bytes;
  while (cut > 0 &&
         (static_cast<unsigned char>(text[cut]) & kContinuationMask) == kContinuationBits) {
    --cut;
  }
  return std::string(text.substr(0, cut)) + "…";
}

void DrawEntryTooltip(const ClipEntryView& entry) {
  if (!BeginSkinTooltip(Px(kTooltipWidthPixels))) {
    return;
  }
  if (entry.thumbnail_texture != 0) {
    ImGui::Image(ImTextureRef(static_cast<ImTextureID>(entry.thumbnail_texture)),
                 ImVec2(Px(entry.thumbnail_width_px), Px(entry.thumbnail_height_px)));
  }
  if (!entry.detail.empty()) {
    ImGui::TextUnformatted(entry.detail.data(), entry.detail.data() + entry.detail.size());
  }
  if (!entry.text.empty()) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + Px(kTooltipWidthPixels));
    const std::string shown = Clipped(entry.text, kTooltipMostBytes);
    ImGui::TextUnformatted(shown.c_str());
    ImGui::PopTextWrapPos();
  }
  if (!entry.available) {
    ColoredText(PaintingLook().bad_text,
                core::Tr("Libérée pour tenir la mémoire : elle ne se recopie plus."));
  }
  ImGui::Spacing();
  ImGui::TextDisabled("%s",
                      core::Tr("Clic : recopier · Double-clic : coller dans la conversation · "
                               "Clic droit : plus"));
  EndSkinTooltip();
}

// Le menu du clic droit sur une ligne.
// La modification d'une ligne commence : le brouillon reprend son texte.
void BeginEdit(const ClipEntryView& entry, ClipboardWindowState& state) {
  if (!ClipEditable(entry)) {
    return;
  }
  state.editing_serial = entry.serial;
  state.draft = {};
  std::ranges::copy(entry.text, state.draft.begin());
  state.draft_focus = true;
  state.draft_cursor_pending = true;
}

void DrawEntryMenu(const ClipEntryView& entry, const ClipboardWindowView& view,
                   ClipboardWindowState& state, ClipboardWindowAsk& ask) {
  if (!BeginSkinPopupContextItem()) {
    return;
  }
  const auto choose = [&](ClipVerb verb) { ask = {.verb = verb, .serial = entry.serial}; };
  if (ImGui::MenuItem(core::Tr("Recopier"), nullptr, false, entry.available)) {
    choose(ClipVerb::kCopy);
  }
  const bool pastable = view.chat_available && !entry.text.empty();
  if (ImGui::MenuItem(core::Tr("Coller dans la conversation"), nullptr, false, pastable)) {
    choose(ClipVerb::kPasteInChat);
  }
  if (ImGui::MenuItem(core::Tr("Modifier"), "F2", false, ClipEditable(entry))) {
    BeginEdit(entry, state);
  }
  if (entry.reachable) {
    ImGui::Separator();
    if (ImGui::MenuItem(core::Tr("S'y rendre"))) {
      choose(ClipVerb::kGoTo);
    }
    if (view.staff_tools && ImGui::MenuItem(core::Tr("S'y téléporter"))) {
      choose(ClipVerb::kStaffWarp);
    }
    ImGui::Separator();
  }
  if (entry.describable) {
    ImGui::Separator();
    if (ImGui::MenuItem(core::Tr("Voir la fiche"))) {
      choose(ClipVerb::kDescribe);
    }
    const char* summon = entry.kind == ClipKind::kItem ? core::Tr("Obtenir") : core::Tr("Invoquer");
    if (view.staff_tools && ImGui::MenuItem(summon)) {
      choose(ClipVerb::kStaffSummon);
    }
    ImGui::Separator();
  }
  if (ImGui::MenuItem(entry.pinned ? core::Tr("Détacher") : core::Tr("Épingler"))) {
    choose(ClipVerb::kTogglePin);
  }
  ImGui::Separator();
  if (ImGui::MenuItem(core::Tr("Oublier"))) {
    choose(ClipVerb::kForget);
  }
  EndSkinPopup();
}

// UN LIEN DANS LA LIGNE, sur la même ligne que la copie qu'il prolonge : son
// texte, souligné au survol. Rend vrai au clic ; `hovered` dit le survol.
//
// ⚠ PAR `SameLine` ET NON PAR UN CURSEUR DÉPLACÉ : la ligne suivante reste où
// la copie l'a mise, et la fenêtre ne s'allonge pas d'un pixel.
[[nodiscard]] bool InlineLink(const char* label, float left_x, float line, ImU32 ink,
                              bool& hovered) {
  const ImVec2 size = ImGui::CalcTextSize(label);
  ImGui::SameLine(left_x - ImGui::GetWindowPos().x + ImGui::GetScrollX(), 0.0F);
  const bool pressed = ImGui::InvisibleButton(label, ImVec2(size.x, line));
  const ImVec2 at = ImGui::GetItemRectMin();
  ImDrawList& into = *ImGui::GetWindowDrawList();
  into.AddText(at, ink, label);
  hovered = ImGui::IsItemHovered();
  if (hovered) {
    const float underline_y = at.y + line - 1.0F;
    into.AddLine(ImVec2(at.x, underline_y), ImVec2(at.x + size.x, underline_y), ink);
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  return pressed;
}

// LES DEUX LIENS D'UNE LIGNE, collés à gauche de l'âge : celui de tous, puis
// celui du staff. Rend où l'aperçu doit s'arrêter.
struct RowLinks {
  const char* everyone = nullptr;
  ClipVerb everyone_verb = ClipVerb::kNothing;
  const char* everyone_hint = nullptr;
  const char* staff = nullptr;
  ClipVerb staff_verb = ClipVerb::kNothing;
  const char* staff_hint = nullptr;
};

[[nodiscard]] float DrawRowLinks(const ClipEntryView& entry, const ClipboardWindowView& view,
                                 const RowLinks& links, float right, float line,
                                 ClipboardWindowAsk& ask) {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float everyone_width = ImGui::CalcTextSize(links.everyone).x;
  const float staff_width =
      view.staff_tools ? ImGui::CalcTextSize(links.staff).x + style.ItemSpacing.x : 0.0F;
  const float left = right - everyone_width - staff_width;
  bool hovered = false;
  if (InlineLink(links.everyone, left, line, PaintingLook().link, hovered)) {
    ask = {.verb = links.everyone_verb, .serial = entry.serial};
  }
  if (hovered) {
    SkinTooltipFormat("%s", links.everyone_hint);
  }
  if (view.staff_tools) {
    if (InlineLink(links.staff, left + everyone_width + style.ItemSpacing.x, line,
                   PaintingLook().warn_text, hovered)) {
      ask = {.verb = links.staff_verb, .serial = entry.serial};
    }
    if (hovered) {
      SkinTooltipFormat("%s", links.staff_hint);
    }
  }
  return left - style.ItemInnerSpacing.x;
}

// CE QUE LES LIENS D'UNE LIGNE DISENT AU SURVOL : le geste, et sur quoi.
[[nodiscard]] std::string LinkHint(const char* gesture, std::string_view detail) {
  std::string hint(gesture);
  hint += ' ';
  hint += detail;
  return hint;
}

// UNE LIGNE : le numéro qui la reprend au clavier, la pastille, l'aperçu,
// l'âge collé à droite.
void DrawEntry(const ClipEntryView& entry, std::size_t shown_rank, float badge_width,
               const ClipboardWindowView& view, ClipboardWindowState& state,
               ClipboardWindowAsk& ask) {
  ImGui::PushID(static_cast<int>(entry.serial));
  const float line = ImGui::GetTextLineHeight();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  if (!entry.available) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  }
  const bool clicked =
      ImGui::Selectable("##ligne", entry.current,
                        ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap,
                        ImVec2(0.0F, line));
  const bool hovered = ImGui::IsItemHovered();
  const bool double_clicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  DrawEntryMenu(entry, view, state, ask);

  ImDrawList& into = *ImGui::GetWindowDrawList();
  const ImGuiStyle& style = ImGui::GetStyle();
  float x = origin.x;
  // Le numéro : il ne vaut que pour les neuf premières lignes affichées.
  const float digit_width = ImGui::CalcTextSize("9").x;
  if (entry.pinned) {
    into.AddCircleFilled(ImVec2(x + Px(kPinDotRadiusPixels), origin.y + (line * 0.5F)),
                         Px(kPinDotRadiusPixels), PaintingLook().warn_text);
  }
  x += (Px(kPinDotRadiusPixels) * 2.0F) + style.ItemInnerSpacing.x;
  if (shown_rank < kClipboardDigitShortcuts) {
    const std::string digit = std::to_string(shown_rank + 1);
    into.AddText(ImVec2(x, origin.y), PaintingLook().faint_text, digit.c_str());
  }
  x += digit_width + style.ItemInnerSpacing.x;
  PaintBadge(into, ImVec2(x, origin.y), badge_width, line, entry.kind);
  x += badge_width + style.ItemInnerSpacing.x;

  std::string age = ClipAgeText(entry.age_s);
  if (entry.repeats > 1) {
    char repeated[16];
    std::snprintf(repeated, sizeof(repeated), " ×%u", entry.repeats);
    age += repeated;
  }
  const float age_width = ImGui::CalcTextSize(age.c_str()).x;
  const float right = origin.x + ImGui::GetContentRegionAvail().x;
  into.AddText(ImVec2(right - age_width, origin.y), PaintingLook().faint_text, age.c_str());

  float preview_right = right - age_width - style.ItemInnerSpacing.x;
  if (entry.reachable) {
    const std::string go_hint = LinkHint(core::Tr("Guider la navigation jusqu'à"), entry.detail);
    const std::string warp_hint = LinkHint(core::Tr("Staff : @warp vers"), entry.detail);
    preview_right = DrawRowLinks(entry, view,
                                 RowLinks{.everyone = core::Tr("S'y rendre"),
                                          .everyone_verb = ClipVerb::kGoTo,
                                          .everyone_hint = go_hint.c_str(),
                                          .staff = core::Tr("S'y téléporter"),
                                          .staff_verb = ClipVerb::kStaffWarp,
                                          .staff_hint = warp_hint.c_str()},
                                 preview_right, line, ask);
  } else if (entry.describable) {
    const bool item = entry.kind == ClipKind::kItem;
    const std::string sheet_hint = LinkHint(core::Tr("La fiche de"), entry.detail);
    const std::string summon_hint = LinkHint(item ? core::Tr("Staff : @item, un exemplaire de")
                                                  : core::Tr("Staff : @monster, un exemplaire de"),
                                             entry.detail);
    preview_right =
        DrawRowLinks(entry, view,
                     RowLinks{.everyone = core::Tr("Fiche"),
                              .everyone_verb = ClipVerb::kDescribe,
                              .everyone_hint = sheet_hint.c_str(),
                              .staff = item ? core::Tr("Obtenir") : core::Tr("Invoquer"),
                              .staff_verb = ClipVerb::kStaffSummon,
                              .staff_hint = summon_hint.c_str()},
                     preview_right, line, ask);
  }

  const std::string preview = !entry.shown.empty() ? std::string(entry.shown)
                              : entry.text.empty() ? std::string(entry.detail)
                                                   : ClipPreview(entry.text);
  const std::string clipped = Clipped(preview, kPreviewMostBytes);
  const ImVec4 clip(x, origin.y, preview_right, origin.y + line);
  into.AddText(nullptr, 0.0F, ImVec2(x, origin.y), ImGui::GetColorU32(ImGuiCol_Text),
               clipped.c_str(), nullptr, 0.0F, &clip);
  if (!entry.available) {
    ImGui::PopStyleColor();
  }

  if (hovered) {
    DrawEntryTooltip(entry);
  }
  if (double_clicked && view.chat_available && !entry.text.empty()) {
    ask = {.verb = ClipVerb::kPasteInChat, .serial = entry.serial};
  } else if (clicked && entry.available && ask.verb == ClipVerb::kNothing) {
    ask = {.verb = ClipVerb::kCopy, .serial = entry.serial};
  }
  // Suppr sur la ligne survolée l'oublie : le geste de la corbeille. F2 la
  // modifie : celui d'un nom de fichier. ⚠ PAS PENDANT UNE SAISIE : la touche
  // appartient au champ.
  if (hovered && !ImGui::GetIO().WantTextInput) {
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
      ask = {.verb = ClipVerb::kForget, .serial = entry.serial};
    } else if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
      BeginEdit(entry, state);
    }
  }
  ImGui::PopID();
}

// LE CURSEUR AU BOUT DU BROUILLON, à sa première image active : on corrige la
// fin d'une copie plus souvent que son début, et ImGui le poserait au début.
int PutCursorAtEnd(ImGuiInputTextCallbackData* data) {
  auto* pending = static_cast<bool*>(data->UserData);
  if (pending != nullptr && *pending) {
    data->CursorPos = data->BufTextLen;
    data->SelectionStart = data->BufTextLen;
    data->SelectionEnd = data->BufTextLen;
    *pending = false;
  }
  return 0;
}

// LA LIGNE EN COURS DE MODIFICATION : le brouillon, sur autant de lignes que
// le texte en demande, puis ses deux boutons.
//
// ⚠ ENTRÉE VALIDE, CTRL+ENTRÉE VA À LA LIGNE : un nom ou une position se
// corrige et repart d'une seule touche, comme dans la conversation.
void DrawEditor(const ClipEntryView& entry, ClipboardWindowState& state, const SkinArt& art,
                ClipboardWindowAsk& ask) {
  ImGui::PushID(static_cast<int>(entry.serial));
  if (std::exchange(state.draft_focus, false)) {
    ImGui::SetKeyboardFocusHere();
  }
  const std::string_view draft(state.draft.data());
  const auto rows = static_cast<float>(std::clamp<std::size_t>(
      static_cast<std::size_t>(std::ranges::count(draft, '\n')) + 1, 1, kEditorMostRows));
  const ImGuiStyle& style = ImGui::GetStyle();
  const float height = (ImGui::GetTextLineHeight() * rows) + (style.FramePadding.y * 2.0F);
  constexpr ImGuiInputTextFlags kDraftFlags = ImGuiInputTextFlags_EnterReturnsTrue |
                                              ImGuiInputTextFlags_CtrlEnterForNewLine |
                                              ImGuiInputTextFlags_CallbackAlways;
  const bool entered = ImGui::InputTextMultiline(
      "##brouillon", state.draft.data(), state.draft.size(), ImVec2(-FLT_MIN, height), kDraftFlags,
      &PutCursorAtEnd, &state.draft_cursor_pending);
  const bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
                       (ImGui::IsItemActive() || ImGui::IsItemDeactivated());
  ImGui::TextDisabled("%s", core::Tr("Entrée : valider et recopier · Ctrl+Entrée : à la ligne · "
                                     "Échap : annuler"));
  const bool validated = SkinSmallButton(core::Tr("Valider"), art);
  ImGui::SameLine();
  const bool cancelled = SkinSmallButton(core::Tr("Annuler"), art);
  if ((entered || validated) && !std::string_view(state.draft.data()).empty()) {
    ask = {.verb = ClipVerb::kRewrite, .serial = entry.serial, .text = state.draft.data()};
    state.editing_serial = 0;
  } else if (escaped || cancelled) {
    state.editing_serial = 0;
    state.escape_taken = escaped;
  }
  ImGui::PopID();
}

// LA FENÊTRE ÉTEINTE : ce qu'elle ferait, et le bouton qui l'allume.
void DrawSleeping(const SkinArt& art, ClipboardWindowAsk& ask) {
  ImGui::TextWrapped("%s", core::Tr("L'historique est éteint : aucune copie n'est retenue."));
  ImGui::Spacing();
  ImGui::TextWrapped("%s",
                     core::Tr("Allumé, il garde les dernières copies faites dans le client — noms, "
                              "liens d'items, positions, captures — le temps de la partie, ou "
                              "d'une partie à l'autre si les options le demandent."));
  ImGui::Spacing();
  if (SkinButton(core::Tr("Allumer l'historique"), art)) {
    ask.verb = ClipVerb::kStartRecording;
  }
}

void DrawFooter(const ClipboardWindowView& view, const SkinArt& art, ClipboardWindowAsk& ask) {
  ImGui::Separator();
  ImGui::TextDisabled(core::Tr("%zu / %zu"), view.entries.size(), view.capacity);
  ImGui::SameLine();
  const char* forget = core::Tr("Tout oublier");
  const char* stop = core::Tr("Éteindre");
  const float width = SkinSmallButtonWidth(forget, art) + SkinSmallButtonWidth(stop, art) +
                      ImGui::GetStyle().ItemSpacing.x;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                       std::max(0.0F, ImGui::GetContentRegionAvail().x - width));
  ImGui::BeginDisabled(view.entries.empty());
  if (SkinSmallButton(forget, art)) {
    ask.verb = ClipVerb::kForgetAll;
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s", core::Tr("Les copies épinglées restent."));
  }
  ImGui::SameLine();
  if (SkinSmallButton(stop, art)) {
    ask.verb = ClipVerb::kStopRecording;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", core::Tr("Éteint, l'historique oublie tout, épingles comprises."));
  }
}

// LES TOUCHES 1 À 9 : la n-ième ligne affichée, recopiée. Seulement quand la
// fenêtre a le clavier et qu'aucun champ n'écrit — sinon « 1 » tapé dans le
// filtre recopierait.
void TakeDigitShortcut(std::span<const ClipEntryView* const> shown, ClipboardWindowAsk& ask) {
  if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) ||
      ImGui::GetIO().WantTextInput) {
    return;
  }
  const std::size_t reach = std::min(shown.size(), kClipboardDigitShortcuts);
  for (std::size_t rank = 0; rank < reach; ++rank) {
    const auto key = static_cast<ImGuiKey>(static_cast<int>(ImGuiKey_1) + static_cast<int>(rank));
    if (ImGui::IsKeyPressed(key, false) && shown[rank]->available) {
      ask = {.verb = ClipVerb::kCopy, .serial = shown[rank]->serial};
    }
  }
}

}  // namespace

ClipKind ClassifyClip(std::string_view text) {
  if (ContainsAny(text, kItemTags)) {
    return ClipKind::kItem;
  }
  if (text.find(kMonsterOpen) != std::string_view::npos) {
    return ClipKind::kMonster;
  }
  if (ContainsAny(text, kPlaceTags)) {
    return ClipKind::kPlace;
  }
  const std::string_view trimmed = Trimmed(text);
  if (trimmed.starts_with(kWebSchemeSecure) || trimmed.starts_with(kWebScheme) ||
      trimmed.find(kWebTag) != std::string_view::npos) {
    return ClipKind::kWebAddress;
  }
  if (trimmed.find('\n') != std::string_view::npos) {
    return ClipKind::kLines;
  }
  bool all_numbers = false;
  const std::size_t words = CountNumberWords(trimmed, kTripleCount, all_numbers);
  if (all_numbers && words == 1) {
    return ClipKind::kNumber;
  }
  if (all_numbers && words == kTripleCount) {
    return ClipKind::kTriple;
  }
  return ClipKind::kText;
}

std::string ClipPreview(std::string_view text) {
  std::string shown;
  shown.reserve(text.size());
  std::size_t at = 0;
  bool blank_pending = false;
  while (at < text.size()) {
    // La charge d'une balise ne se lit pas : elle tombe entière.
    if (text.substr(at).starts_with(kPayloadOpen)) {
      const std::size_t close = text.find(kPayloadClose, at);
      at = close == std::string_view::npos ? text.size() : close + kPayloadClose.size();
      continue;
    }
    // UN MONSTRE SE LIT PAR SON NOM : l'identifiant et le rang qui le
    // précèdent voyagent, ils ne se lisent pas.
    if (text.substr(at).starts_with(kMonsterOpen)) {
      const std::size_t body_at = at + kMonsterOpen.size();
      const std::size_t close = text.find(kMonsterClose, body_at);
      std::string_view name = text.substr(
          body_at, close == std::string_view::npos ? std::string_view::npos : close - body_at);
      for (std::size_t field = 0; field < kMonsterFieldsBeforeName; ++field) {
        const std::size_t colon = name.find(':');
        if (colon == std::string_view::npos) {
          break;
        }
        name.remove_prefix(colon + 1);
      }
      if (blank_pending) {
        shown.push_back(' ');
        blank_pending = false;
      }
      shown += name;
      at = close == std::string_view::npos ? text.size() : close + kMonsterClose.size();
      continue;
    }
    // Une balise en capitales, ouvrante ou fermante, tombe aussi.
    if (text[at] == '<') {
      const std::size_t close = text.find('>', at);
      if (close != std::string_view::npos) {
        const std::string_view inside = text.substr(at + 1, close - at - 1);
        const std::string_view name = inside.starts_with('/') ? inside.substr(1) : inside;
        const bool tag = !name.empty() && std::ranges::all_of(name, [](char letter) {
          return letter >= 'A' && letter <= 'Z';
        });
        if (tag) {
          at = close + 1;
          continue;
        }
      }
    }
    const char letter = text[at];
    if (letter == '\n' || letter == '\r') {
      if (!Trimmed(shown).empty()) {
        break;
      }
      ++at;
      continue;
    }
    if (IsBlank(letter)) {
      blank_pending = !shown.empty();
    } else {
      if (blank_pending) {
        shown.push_back(' ');
        blank_pending = false;
      }
      shown.push_back(letter);
    }
    ++at;
  }
  return shown;
}

std::string ClipAgeText(std::uint32_t age_s) {
  char text[32];
  if (age_s < kJustNowSeconds) {
    return core::Tr("à l'instant");
  }
  if (age_s < kSecondsPerMinute) {
    std::snprintf(text, sizeof(text), core::Tr("%u s"), age_s);
  } else if (age_s < kSecondsPerHour) {
    std::snprintf(text, sizeof(text), core::Tr("%u min"), age_s / kSecondsPerMinute);
  } else {
    std::snprintf(text, sizeof(text), core::Tr("%u h"), age_s / kSecondsPerHour);
  }
  return text;
}

bool ClipEditable(const ClipEntryView& entry) noexcept {
  return !entry.text.empty() && entry.text.size() < kClipboardDraftSize;
}

bool ClipMatchesFilter(const ClipEntryView& entry, std::string_view filter) {
  const std::string_view wanted = Trimmed(filter);
  if (wanted.empty()) {
    return true;
  }
  const std::string needle = core::AsciiLower(wanted);
  const auto holds = [&](std::string_view hay) {
    return core::AsciiLower(hay).find(needle) != std::string::npos;
  };
  return holds(entry.text) || holds(entry.detail) || holds(BadgeOf(entry.kind).label);
}

ClipboardWindowAsk DrawClipboardWindow(const ClipboardWindowView& view, ClipboardWindowState& state,
                                       const SkinArt& art) {
  ClipboardWindowAsk ask;
  if (!state.open) {
    return ask;
  }
  if (std::exchange(state.raise, false)) {
    ImGui::SetNextWindowFocus();
  }
  ImGui::SetNextWindowSize(ImVec2(Px(kFirstWidthPixels), Px(kFirstHeightPixels)),
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(ImVec2(Px(kLeastWidthPixels), Px(kLeastHeightPixels)),
                                      ImVec2(FLT_MAX, FLT_MAX));
  // Recomposé au changement de langue seulement : voir `WindowName`.
  static WindowName name(kClipboardWindowTitle, kClipboardWindowId);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoCollapse;
  SetNextWindowPinnable(&state.pinned);
  if (BeginSkinnedWindow(name.Get(), &state.open, art, SkinnedTitle::kBar, kFlags) && state.open) {
    if (!view.recording) {
      DrawSleeping(art, ask);
    } else {
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::InputTextWithHint("##filtre", core::Tr("Chercher…"), state.filter.data(),
                               state.filter.size());
      // Une ligne oubliée pendant qu'on la modifiait emporte son brouillon.
      if (std::ranges::none_of(view.entries, [&](const ClipEntryView& entry) {
            return entry.serial == state.editing_serial;
          })) {
        state.editing_serial = 0;
      }
      std::vector<const ClipEntryView*> shown;
      shown.reserve(view.entries.size());
      for (const ClipEntryView& entry : view.entries) {
        if (ClipMatchesFilter(entry, state.filter.data())) {
          shown.push_back(&entry);
        }
      }
      const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
      if (ImGui::BeginChild("##copies", ImVec2(0.0F, -footer))) {
        if (view.entries.empty()) {
          ImGui::TextWrapped("%s", core::Tr("Rien encore. Copiez un nom, un lien d'item ou une "
                                            "capture : la copie apparaîtra ici."));
        } else if (shown.empty()) {
          ImGui::TextDisabled("%s", core::Tr("Aucune copie ne correspond."));
        }
        const float badge_width = WidestBadge();
        for (std::size_t rank = 0; rank < shown.size(); ++rank) {
          if (shown[rank]->serial == state.editing_serial) {
            DrawEditor(*shown[rank], state, art, ask);
          } else {
            DrawEntry(*shown[rank], rank, badge_width, view, state, ask);
          }
        }
      }
      ImGui::EndChild();
      TakeDigitShortcut(shown, ask);
      DrawFooter(view, art, ask);
    }
  }
  EndSkinnedWindow();
  return ask;
}

}  // namespace ro::ui
