// Le banc : le gestionnaire de partitions du coffre. Voir l'en-tête.

#include "storage_bench.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_name.h"

namespace ro::ui {
namespace {

constexpr const char* kBenchTitle = core::TrText("Partitions du storage");
constexpr const char* kBenchId = "storage_bench";

// La hauteur de la barre-disque, en hauteurs de police.
constexpr float kDiskBarFonts = 1.8F;
// Les teintes d'un segment : le cadre, ce qui est pris, ce qui reste.
constexpr ImU32 kSegmentFrame = IM_COL32(20, 20, 24, 255);
constexpr ImU32 kSegmentFree = IM_COL32(58, 64, 80, 255);
constexpr ImU32 kSegmentUsed = IM_COL32(86, 132, 196, 255);
constexpr ImU32 kRawFree = IM_COL32(52, 52, 52, 255);
constexpr ImU32 kRawUsed = IM_COL32(120, 120, 120, 255);
constexpr ImU32 kSegmentSelected = IM_COL32(240, 200, 90, 255);
constexpr ImU32 kRefusalText = IM_COL32(230, 110, 100, 255);

// Le nom affiché d'une ligne : le sien, ou « Vrac » pour la partition 0.
[[nodiscard]] std::string RowLabel(const StoragePartitionRow& row) {
  if (row.id == 0) {
    return core::Tr("Vrac");
  }
  if (!row.name.empty()) {
    return std::string(row.name);
  }
  return std::string(core::Tr("Partition")) + " " + std::to_string(static_cast<int>(row.id));
}

// La place que le raw peut céder : sa capacité moins ce qu'il porte.
[[nodiscard]] int RawFree(const StorageWindowView& view) {
  for (const StoragePartitionRow& row : view.bench_rows) {
    if (row.id == 0) {
      return std::max(0, row.size - row.used);
    }
  }
  return 0;
}

// LA BARRE-DISQUE : un segment par ligne, à la largeur de sa taille.
void DrawDiskBar(StorageWindowState& state, const StorageWindowView& view) {
  // ⚠ UNE LARGEUR NULLE FAIT ÉCHOUER `InvisibleButton` : fenêtre très étroite.
  const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
  const float height = ImGui::GetFontSize() * kDiskBarFonts;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("disque", ImVec2(width, height));
  ImDrawList* const into = ImGui::GetWindowDrawList();

  // ⚠ LA BARRE SE MESURE AU PLUS GRAND des deux, capacité ou somme des tailles :
  // une capacité qui baisse (ou pas encore dite) faisait déborder les segments.
  int sizes = 0;
  for (const StoragePartitionRow& row : view.bench_rows) {
    sizes += std::max(0, row.size);
  }
  const int capacity = std::max({1, view.bench_capacity, sizes});
  float x = at.x;
  for (const StoragePartitionRow& row : view.bench_rows) {
    if (row.size <= 0) {
      continue;
    }
    const float span = width * static_cast<float>(row.size) / static_cast<float>(capacity);
    const ImVec2 min(x, at.y);
    const ImVec2 max(x + span, at.y + height);
    const bool raw = row.id == 0;
    into->AddRectFilled(min, max, raw ? kRawFree : kSegmentFree);
    const float filled = span * std::min(1.0F, static_cast<float>(row.used) /
                                                   static_cast<float>(std::max(1, row.size)));
    into->AddRectFilled(min, ImVec2(x + filled, max.y), raw ? kRawUsed : kSegmentUsed);
    into->AddRect(min, max, row.id == state.bench_selected ? kSegmentSelected : kSegmentFrame);
    const std::string label = RowLabel(row);
    const ImVec2 text = ImGui::CalcTextSize(label.c_str());
    if (text.x + 4.0F < span) {
      into->AddText(ImVec2(x + (span - text.x) * 0.5F, at.y + (height - text.y) * 0.5F),
                    IM_COL32_WHITE, label.c_str());
    }
    if (ImGui::IsMouseHoveringRect(min, max)) {
      SkinTooltipFormat(core::Tr("%s : %d / %d cases"), label.c_str(), row.used, row.size);
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !raw) {
        state.bench_selected = row.id;
        state.bench_confirm_delete = false;
        std::snprintf(state.bench_name, sizeof(state.bench_name), "%.*s",
                      static_cast<int>(row.name.size()), row.name.data());
        state.bench_size = row.size;
        state.bench_icon = static_cast<int>(row.icon_item_id);
      }
    }
    x += span;
  }
}

// LA LISTE : une ligne par partition, le raw en tête. Cliquer en sélectionne une.
void DrawRows(StorageWindowState& state, const StorageWindowView& view) {
  for (const StoragePartitionRow& row : view.bench_rows) {
    ImGui::PushID(row.id);
    std::array<char, 96> line = {};
    std::snprintf(line.data(), line.size(), "%s  —  %d / %d", RowLabel(row).c_str(), row.used,
                  row.size);
    const bool selected = row.id == state.bench_selected;
    if (row.id == 0) {
      // Le raw ne se sélectionne pas : il n'a ni nom ni taille à lui, il prend
      // le reste du coffre.
      ImGui::TextDisabled("%s", line.data());
    } else if (ImGui::Selectable(line.data(), selected)) {
      state.bench_selected = row.id;
      state.bench_confirm_delete = false;
      std::snprintf(state.bench_name, sizeof(state.bench_name), "%.*s",
                    static_cast<int>(row.name.size()), row.name.data());
      state.bench_size = row.size;
      state.bench_icon = static_cast<int>(row.icon_item_id);
    }
    ImGui::PopID();
  }
}

// Le rang d'une partition dans la liste, raw exclu ; -1 si absente.
[[nodiscard]] int RankOf(const StorageWindowView& view, int id) {
  int rank = 0;
  for (const StoragePartitionRow& row : view.bench_rows) {
    if (row.id == 0) {
      continue;
    }
    if (row.id == id) {
      return rank;
    }
    ++rank;
  }
  return -1;
}

// LE PANNEAU DE LA PARTITION CHOISIE : renommer, redimensionner, décorer,
// déplacer, supprimer.
void DrawEditor(StorageWindowState& state, const StorageWindowView& view, const SkinArt& art,
                StorageWindowAction& action) {
  const StoragePartitionRow* chosen = nullptr;
  for (const StoragePartitionRow& row : view.bench_rows) {
    if (row.id != 0 && row.id == state.bench_selected) {
      chosen = &row;
    }
  }
  if (chosen == nullptr) {
    state.bench_selected = -1;
    ImGui::TextDisabled("%s", core::Tr("Choisissez une partition pour la modifier."));
    return;
  }
  const auto id = static_cast<std::uint8_t>(chosen->id);

  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0F);
  ImGui::InputText(core::Tr("Nom"), state.bench_name, sizeof(state.bench_name));
  ImGui::SameLine();
  if (SkinSmallButton(core::Tr("Renommer"), art)) {
    action.bench_verb = StorageBenchVerb::kRename;
    action.bench_id = id;
  }

  // LA TAILLE : pas sous ce qu'elle porte, pas au-delà de ce que le raw cède.
  const int most = chosen->size + RawFree(view);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0F);
  ImGui::InputInt(core::Tr("Taille"), &state.bench_size, 10, 100);
  state.bench_size = std::clamp(state.bench_size, chosen->used, std::max(chosen->used, most));
  ImGui::SameLine();
  ImGui::TextDisabled(core::Tr("(%d à %d)"), chosen->used, most);
  ImGui::SameLine();
  ImGui::BeginDisabled(state.bench_size == chosen->size);
  if (SkinSmallButton(core::Tr("Redimensionner"), art)) {
    action.bench_verb = StorageBenchVerb::kResize;
    action.bench_id = id;
    action.bench_value = state.bench_size;
  }
  ImGui::EndDisabled();

  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0F);
  ImGui::InputInt(core::Tr("Icône (id d'item)"), &state.bench_icon, 0, 0);
  state.bench_icon = std::max(0, state.bench_icon);
  ImGui::SameLine();
  if (SkinSmallButton(core::Tr("Appliquer"), art)) {
    action.bench_verb = StorageBenchVerb::kIcon;
    action.bench_id = id;
    action.bench_value = state.bench_icon;
  }

  // DÉPLACER : un rang plus haut, un rang plus bas.
  const int rank = RankOf(view, chosen->id);
  const int last = static_cast<int>(view.bench_rows.size()) - 2;  // raw exclu
  ImGui::BeginDisabled(rank <= 0);
  if (SkinSmallButton(core::Tr("Monter"), art)) {
    action.bench_verb = StorageBenchVerb::kOrder;
    action.bench_id = id;
    action.bench_value = rank - 1;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(rank < 0 || rank >= last);
  if (SkinSmallButton(core::Tr("Descendre"), art)) {
    action.bench_verb = StorageBenchVerb::kOrder;
    action.bench_id = id;
    action.bench_value = rank + 1;
  }
  ImGui::EndDisabled();

  // 🔴 SUPPRIMER SE CONFIRME. Ses objets retournent au raw : rien ne se perd,
  // mais tout le rangement de la partition s'en va d'un clic.
  ImGui::SameLine();
  const char* const remove =
      state.bench_confirm_delete ? core::Tr("Confirmer la suppression") : core::Tr("Supprimer");
  if (SkinSmallButton(remove, art)) {
    if (state.bench_confirm_delete) {
      action.bench_verb = StorageBenchVerb::kDelete;
      action.bench_id = id;
      state.bench_confirm_delete = false;
      state.bench_selected = -1;
    } else {
      state.bench_confirm_delete = true;
    }
  }
  if (state.bench_confirm_delete) {
    ImGui::TextDisabled("%s", core::Tr("Ses items retourneront dans le vrac."));
  }
}

// LA CRÉATION : un nom, une taille prise sur le raw.
void DrawCreate(StorageWindowState& state, const StorageWindowView& view, const SkinArt& art,
                StorageWindowAction& action) {
  const int defined = static_cast<int>(view.bench_rows.size()) - 1;  // raw exclu
  const int free = RawFree(view);
  if (defined >= view.bench_partition_max) {
    ImGui::TextDisabled(
        core::Tr("%d partitions au plus : supprimez-en une pour en créer une autre."),
        view.bench_partition_max);
    return;
  }
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0F);
  ImGui::InputText(core::Tr("Nouvelle"), state.bench_new_name, sizeof(state.bench_new_name));
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0F);
  ImGui::InputInt(core::Tr("Cases"), &state.bench_new_size, 10, 100);
  // ⚠ AU MOINS UNE CASE : une partition de zéro serait toujours pleine (R5).
  state.bench_new_size = std::clamp(state.bench_new_size, std::min(1, free), free);
  ImGui::SameLine();
  ImGui::TextDisabled(core::Tr("(le vrac en cède %d)"), free);
  ImGui::BeginDisabled(state.bench_new_name[0] == '\0' || free < 1);
  if (SkinSmallButton(core::Tr("Créer"), art)) {
    action.bench_verb = StorageBenchVerb::kCreate;
    action.bench_value = state.bench_new_size;
  }
  ImGui::EndDisabled();
}

// L'ENCART D'AIDE, replié par défaut : le banc est un outil qu'on apprend une
// fois, et l'explication ne doit pas prendre la place de la barre ensuite.
void DrawHelp(const StorageWindowView& view) {
  if (!ImGui::CollapsingHeader(core::Tr("Comment ça marche ?"))) {
    return;
  }
  ImGui::PushTextWrapPos(0.0F);
  ImGui::TextUnformatted(
      core::Tr("Votre storage est un disque, et ses partitions le découpent sans rien déplacer : "
               "chaque item reste dans le storage, il porte seulement la marque d'une partition."));
  ImGui::Spacing();
  ImGui::BulletText("%s", core::Tr("Vrac : ce que vous n'avez rangé nulle part. Il prend toute la "
                                   "place que les partitions laissent libre."));
  ImGui::BulletText(
      core::Tr(
          "Créer : une partition prend une taille sur le vrac, en cases. Jusqu'à %d partitions."),
      view.bench_partition_max);
  ImGui::BulletText("%s", core::Tr("Taille : un vrai quota. Une partition pleine refuse un item "
                                   "neuf, mais une pile déjà là grossit encore."));
  ImGui::BulletText("%s", core::Tr("Redimensionner : jamais sous ce qu'elle contient, jamais "
                                   "au-delà de ce que le vrac peut céder."));
  ImGui::BulletText("%s",
                    core::Tr("Supprimer : ses items retournent dans le vrac. Rien ne se perd."));
  ImGui::BulletText("%s", core::Tr("Monter / Descendre : l'ordre des onglets du storage."));
  ImGui::Spacing();
  ImGui::TextUnformatted(core::Tr("Dans le storage :"));
  ImGui::BulletText("%s",
                    core::Tr("un clic sur un onglet montre sa partition ; vos dépôts y vont."));
  ImGui::BulletText("%s", core::Tr("glissez un item du storage sur un onglet pour l'y ranger."));
  ImGui::BulletText(
      "%s", core::Tr("@storage N ouvre la partition N, @storeall N y range votre inventory."));
  ImGui::PopTextWrapPos();
  ImGui::Separator();
}

}  // namespace

void DrawStoragePartitionBench(StorageWindowState& state, const StorageWindowView& view,
                               const SkinArt& art, StorageWindowAction& action) {
  if (!state.bench_open || view.bench_rows.empty()) {
    return;
  }
  ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34.0F, 0.0F), ImGuiCond_FirstUseEver);
  static WindowName name(kBenchTitle, kBenchId);
  const bool begun = BeginSkinnedWindow(name.Get(), &state.bench_open, art, SkinnedTitle::kBar,
                                        ImGuiWindowFlags_NoCollapse);
  if (begun) {
    DrawHelp(view);
    DrawDiskBar(state, view);
    ImGui::Spacing();
    DrawRows(state, view);
    ImGui::Separator();
    DrawEditor(state, view, art, action);
    ImGui::Separator();
    DrawCreate(state, view, art, action);
    if (!view.bench_refusal.empty()) {
      ImGui::Spacing();
      ImGui::PushStyleColor(ImGuiCol_Text, kRefusalText);
      ImGui::TextWrapped("%.*s", static_cast<int>(view.bench_refusal.size()),
                         view.bench_refusal.data());
      ImGui::PopStyleColor();
    }
  }
  EndSkinnedWindow();
}

}  // namespace ro::ui
