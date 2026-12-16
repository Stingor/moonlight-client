#include "ro/ui/survivors_night_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_look.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_name.h"

#include "ui_text.h"

namespace ro::ui {
namespace {

inline constexpr const char* kNightTitle = core::TrText("Nuit sans fin");
inline constexpr const char* kNightId = "survivors_night";
constexpr float kNightWidth = 380.0F;
constexpr float kVoteBarHeight = 6.0F;
constexpr std::size_t kLabelSize = 96;
constexpr ImGuiWindowFlags kModalFlags =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;

// Le bouton d'un côté du vote : ses voix en équipe, et la marque de la sienne.
[[nodiscard]] bool ChoiceButton(const char* text, int votes, bool mine,
                                const SurvivorsNightView& view, const SkinArt& art) {
  std::array<char, kLabelSize> label = {};
  if (view.voters > 0) {
    std::snprintf(label.data(), label.size(), "%s%s (%d/%d)", mine ? "> " : "", text, votes,
                  view.voters);
  } else {
    std::snprintf(label.data(), label.size(), "%s", text);
  }
  return SkinButton(label.data(), art, ImVec2(-1.0F, 0.0F));
}

}  // namespace

std::optional<bool> DrawSurvivorsNightWindow(const SurvivorsNightView& view, const SkinArt& art) {
  static WindowName name(kNightTitle, kNightId);
  const ImGuiViewport* screen = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(screen->GetCenter(), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
  if (!BeginSkinnedWindow(name.Get(), nullptr, art, SkinnedTitle::kBar, kModalFlags)) {
    EndSkinnedWindow();
    return std::nullopt;
  }
  ImGui::Dummy(ImVec2(kNightWidth, 0.0F));
  ColoredText(kSkinGoldTextColor, core::Tr("Victoire !"));
  ImGui::PushTextWrapPos(0.0F);
  ImGui::TextUnformatted(
      core::Tr("La partie est gagnée, et ses gains sont enregistrés : rien ne peut plus vous les "
               "retirer."));
  ImGui::TextUnformatted(
      core::Tr("Vous pouvez continuer dans la Nuit. La horde y devient plus forte et plus rapide "
               "à chaque minute, jusqu'à votre chute. Combien de temps tiendrez-vous ?"));
  ImGui::PopTextWrapPos();
  if (view.voters > 0) {
    FaintText(core::Tr("L'équipe vote : la majorité décide, et l'égalité continue."));
    ImGui::ProgressBar(std::clamp(view.time_left, 0.0F, 1.0F), ImVec2(-1.0F, kVoteBarHeight), "");
  }
  ImGui::Separator();
  if (!view.accepts_input) ImGui::BeginDisabled();
  const bool go = ChoiceButton(core::Tr("Continuer dans la Nuit"), view.votes_go,
                               view.my_vote == true, view, art);
  const bool end =
      ChoiceButton(core::Tr("Terminer"), view.votes_end, view.my_vote == false, view, art);
  if (!view.accepts_input) ImGui::EndDisabled();
  EndSkinnedWindow();
  if (!view.accepts_input || (!go && !end)) return std::nullopt;
  return go;
}

}  // namespace ro::ui
