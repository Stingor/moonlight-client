#pragma once

// LES FABRIQUES DES RANGÉES de la page « Graphics », que se partagent ses
// fichiers.

#include <span>

#include "ro/render/post_fx.h"
#include "ro/ui/options_window.h"

#include "options/graphics_options.h"

namespace moonclient::graphics_rows {

// Le premier rang de la liste des préréglages dit qu'aucun ne correspond.
inline constexpr int kCustomPresetRank = 0;

inline int IdOf(GraphicsRow row) { return GraphicsRowId(row); }

inline ro::ui::OptionRowView Toggle(GraphicsRow row, const char* label, const char* help,
                                    const char* command, bool on) {
  return ro::ui::OptionRowView{.id = IdOf(row),
                               .label = label,
                               .help = help,
                               .command = command,
                               .kind = ro::ui::OptionKind::kToggle,
                               .on = on};
}

inline ro::ui::OptionRowView Slider(GraphicsRow row, const char* label, float value,
                                    const ro::render::PostFxRange& range) {
  return ro::ui::OptionRowView{.id = IdOf(row),
                               .label = label,
                               .kind = ro::ui::OptionKind::kSlider,
                               .value = value,
                               .lowest = range.lowest,
                               .highest = range.highest};
}

inline ro::ui::OptionRowView Choice(GraphicsRow row, const char* label, const char* help,
                                    std::span<const char* const> choices, int chosen) {
  return ro::ui::OptionRowView{.id = IdOf(row),
                               .label = label,
                               .help = help,
                               .kind = ro::ui::OptionKind::kChoice,
                               .chosen = chosen,
                               .choices = choices};
}

}  // namespace moonclient::graphics_rows
