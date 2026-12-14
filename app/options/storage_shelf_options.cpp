#include "options/storage_shelf_options.h"

#include <algorithm>

#include "ro/core/i18n.h"

#include "options/armory_options.h"
#include "options/option_row_kinds.h"

namespace moonclient {

static_assert(kArmoryRowBase + static_cast<int>(ArmoryRow::kCount) <= kStorageShelfRowBase,
              "la plage des onglets de storage chevauche celle de l'armurerie");

namespace {

using ro::core::Tr;
using ro::ui::OptionKind;
using ro::ui::OptionRowView;

// Les clés du fichier. GRAVÉES : en changer une rend à tous les joueurs le
// réglage d'origine, sans que rien ne le dise.
constexpr const char* kOpenTintKey = "storage_tabs_open_tint";
constexpr const char* kShutTintKey = "storage_tabs_shut_tint";
constexpr const char* kSizePercentKey = "storage_tabs_size_percent";

// LA RÉFÉRENCE DES DEUX TEINTES : le blanc opaque, qui rend l'art tel quel.
constexpr ImU32 kUntinted = IM_COL32_WHITE;

}  // namespace

void StorageShelfOptions::Declare(SettingsFile& into) {
  into.Declare(kOpenTintKey, &look_.open_tint);
  into.Declare(kShutTintKey, &look_.shut_tint);
  into.Declare(kSizePercentKey, &look_.size_percent);
}

ro::ui::StorageShelfLook StorageShelfOptions::look() const noexcept {
  ro::ui::StorageShelfLook bounded = look_;
  bounded.size_percent =
      std::clamp(bounded.size_percent, ro::ui::kShelfTabLeastPercent, ro::ui::kShelfTabMostPercent);
  return bounded;
}

void StorageShelfOptions::ComposeInto(std::vector<OptionRowView>& rows, bool shown) const {
  const char* const revert = Tr("Rétablir");
  const char* const revert_help = Tr("Rend à l'onglet la couleur de l'art du jeu.");
  const auto tint = [&](StorageShelfRow row, const char* label, const char* help, ImU32 color) {
    rows.push_back(OptionRowView{.id = StorageShelfRowId(row),
                                 .label = label,
                                 .help = help,
                                 .kind = OptionKind::kColor,
                                 .color = color,
                                 .revert = revert,
                                 .revert_help = revert_help,
                                 .at_reference = color == kUntinted,
                                 .indented = true,
                                 .disabled = !shown});
  };
  tint(StorageShelfRow::kOpenTint, Tr("Teinte de l'onglet ouvert"),
       Tr("La couleur qui multiplie l'art de l'onglet du storage ouvert. Le blanc le laisse "
          "tel quel ; une teinte vive le fait ressortir des autres.\n\nSa transparence rend "
          "l'onglet translucide."),
       look_.open_tint);
  tint(StorageShelfRow::kShutTint, Tr("Teinte des onglets fermés"),
       Tr("La couleur qui multiplie l'art des autres onglets. Une teinte sombre les efface "
          "derrière celui qui est ouvert."),
       look_.shut_tint);
  OptionRowView size = WholeSlider(
      StorageShelfRowId(StorageShelfRow::kSizePercent), Tr("Taille des onglets"),
      Tr("En pourcentage de l'art du jeu. L'icône et le nom grandissent avec l'onglet.\n\nCes "
         "réglages valent pour tous les onglets ; un clic droit sur l'un d'eux lui donne sa "
         "taille et ses teintes à lui."),
      look().size_percent, ro::ui::kShelfTabLeastPercent, ro::ui::kShelfTabMostPercent, "%.0f %%");
  size.revert = revert;
  size.revert_help = Tr("Rend aux onglets la taille de l'art du jeu.");
  size.at_reference = look().size_percent == ro::ui::kShelfTabLeastPercent;
  size.indented = true;
  size.disabled = !shown;
  rows.push_back(size);
}

bool StorageShelfOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed < kStorageShelfRowBase ||
      asked.changed >= StorageShelfRowId(StorageShelfRow::kCount)) {
    return false;
  }
  const auto row = static_cast<StorageShelfRow>(asked.changed - kStorageShelfRowBase);
  switch (row) {
    case StorageShelfRow::kOpenTint:
      look_.open_tint = asked.revert ? kUntinted : asked.color;
      break;
    case StorageShelfRow::kShutTint:
      look_.shut_tint = asked.revert ? kUntinted : asked.color;
      break;
    case StorageShelfRow::kSizePercent:
      look_.size_percent = asked.revert ? ro::ui::kShelfTabLeastPercent
                                        : Stepped(asked.value, ro::ui::kShelfTabLeastPercent,
                                                  ro::ui::kShelfTabMostPercent);
      break;
    case StorageShelfRow::kCount:
      break;
  }
  return true;
}

}  // namespace moonclient
