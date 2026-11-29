#include "ro/ui/motd_window.h"

#include <string>

#include "ro/core/i18n.h"
#include "ro/ui/skin_look.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_widgets.h"

#include "ui_text.h"

namespace ro::ui {
namespace {

// L'écart au haut de l'écran, en pixels : sous la barre d'état, sans couvrir le
// centre où l'on joue.
constexpr float kTopMarginPixels = 64.0F;
// La largeur du texte avant repli, en hauteurs de police : elle suit l'échelle
// de l'interface.
constexpr float kWrapWidthEms = 30.0F;
// Le côté d'une icône de nouveauté, en hauteurs de police : le titre et la date.
constexpr float kIconEms = 2.0F;

// 🔴 TOUTES LES COULEURS SE RÉSOLVENT SUR LE CORPS DU SKIN DU JOUEUR, au
// dessin : le corps du jeu est presque blanc, celui d'un thème sombre presque
// noir, et un or vif choisi pour l'un disparaît sur l'autre.
struct MotdInks {
  ImU32 headline = 0;
  ImU32 title = 0;
  ImU32 fresh = 0;
  ImU32 body = 0;
};

[[nodiscard]] MotdInks InksOf(const SkinLook& look) {
  return MotdInks{.headline = InkOn(kSkinGoldTextColor, look.body),
                  .title = look.Tone(SkinTone::kInfo),
                  .fresh = look.Tone(SkinTone::kGood),
                  .body = look.body};
}

void DrawWelcome(const MotdView& view, const SkinArt& skin, const MotdInks& inks,
                 MotdWindowAction& action) {
  ColoredText(inks.headline, core::Tr("Bienvenue"));
  for (const MotdLineView& line : view.welcome) {
    // ⚠ LES COULEURS DU FICHIER SONT CELLES DES ANNONCES DU SERVEUR, choisies
    // pour la conversation sombre : leur teinte se garde, leur clarté suit le
    // corps.
    if (line.color != 0) {
      ColoredText(ReadableOn(line.color, inks.body), line.text);
    } else {
      Unformatted(line.text);
    }
  }
  // ⚠ COCHÉE, ELLE TAIT L'ACCUEIL JUSQU'À SA PROCHAINE RETOUCHE : les
  // nouveautés, elles, continuent de paraître.
  bool hidden = view.welcome_hidden;
  if (SkinCheckBox(core::Tr("Ne plus afficher l'accueil tant qu'il ne change pas"), &hidden,
                   skin)) {
    action.welcome_hidden = hidden;
  }
}

void DrawNewsEntry(const MotdNewsView& news, const SkinArt& skin, const MotdInks& inks,
                   bool& clicked) {
  if (news.icon.usable()) {
    const float side = ImGui::GetFontSize() * kIconEms;
    ImGui::Image(news.icon.id, ImVec2(side, side));
    ImGui::SameLine();
  }
  ImGui::BeginGroup();
  ColoredText(inks.title, news.title);
  if (news.fresh) {
    ImGui::SameLine();
    ColoredText(inks.fresh, core::Tr("Nouveau"));
  }
  FaintText(news.date);
  Unformatted(news.text);
  if (!news.button.empty()) {
    // Le bouton veut un texte terminé par un nul : la vue n'en promet pas.
    const std::string label(news.button);
    clicked = SkinSmallButton(label.c_str(), skin);
  }
  ImGui::EndGroup();
}

void DrawContent(MotdWindowState& state, const MotdView& view, const SkinArt& skin,
                 MotdWindowAction& action) {
  const MotdInks inks = InksOf(skin.look());
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * kWrapWidthEms);
  if (!view.welcome.empty()) {
    DrawWelcome(view, skin, inks, action);
  }
  if (!view.news.empty()) {
    if (!view.welcome.empty()) {
      ImGui::Separator();
    }
    ColoredText(inks.headline, core::Tr("Les nouveautés"));
    for (std::size_t rank = 0; rank < view.news.size(); ++rank) {
      ImGui::PushID(static_cast<int>(rank));
      bool clicked = false;
      DrawNewsEntry(view.news[rank], skin, inks, clicked);
      if (clicked) {
        action.button_of = rank;
      }
      ImGui::PopID();
      ImGui::Spacing();
    }
  }
  ImGui::Separator();
  FaintText(core::Tr("/motd rouvre cet encart."));
  ImGui::SameLine();
  if (SkinSmallButton(core::Tr("Fermer"), skin)) {
    state.open = false;
  }
  ImGui::PopTextWrapPos();
}

}  // namespace

float MotdOpacity(const MotdWindowState& state, std::uint32_t now_ms) {
  if (!state.fades || !state.reading_since_ms.has_value()) {
    return 1.0F;
  }
  const std::uint32_t elapsed_ms = now_ms - *state.reading_since_ms;
  if (elapsed_ms <= kMotdHoldMs) {
    return 1.0F;
  }
  const std::uint32_t fading_ms = elapsed_ms - kMotdHoldMs;
  if (fading_ms >= kMotdFadeMs) {
    return 0.0F;
  }
  return 1.0F - static_cast<float>(fading_ms) / static_cast<float>(kMotdFadeMs);
}

MotdWindowAction DrawMotdWindow(MotdWindowState& state, const MotdView& view, const SkinArt& skin,
                                std::uint32_t now_ms) {
  MotdWindowAction action;
  if (!state.open) {
    return action;
  }
  if (!state.reading_since_ms.has_value()) {
    state.reading_since_ms = now_ms;
  }
  const float opacity = MotdOpacity(state, now_ms);
  if (opacity <= 0.0F) {
    state.open = false;
    return action;
  }
  const ImGuiIO& io = ImGui::GetIO();
  // ⚠ POSÉ UNE FOIS, PUIS LAISSÉ OÙ LE JOUEUR LE MET.
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5F, kTopMarginPixels), ImGuiCond_FirstUseEver,
                          ImVec2(0.5F, 0.0F));
  // ⚠ LE FONDU AVANT L'HABILLAGE : celui-ci multiplie l'opacité qu'il trouve par
  // celle que le joueur a réglée, et les deux se composent.
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
  const SkinStylePushed skinned = PushSkinStyle(skin);
  constexpr ImGuiWindowFlags kFlags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNavFocus;
  if (ImGui::Begin(kMotdWindowId, nullptr, kFlags)) {
    // LA SOURIS DESSUS RETIENT LE FONDU, et le rattrape s'il a commencé.
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                               ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
      state.reading_since_ms = now_ms;
    }
    DrawContent(state, view, skin, action);
  }
  ImGui::End();
  PopSkinStyle(skinned);
  ImGui::PopStyleVar();
  return action;
}

}  // namespace ro::ui
