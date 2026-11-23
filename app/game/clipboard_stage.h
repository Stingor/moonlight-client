#pragma once

#include <cstdint>

namespace moonclient {

class ClipboardDesk;
class DollGifExport;
class GameSettings;
class ZoneRecorder;
struct OptionTargets;
struct UiWindows;

// CE QUI COPIE DES IMAGES, et que l'historique doit entendre : les captures
// de zone, et le GIF du pantin.
struct ClipboardReporters {
  ZoneRecorder* recorder = nullptr;
  DollGifExport* doll_gif = nullptr;
};

// L'HISTORIQUE DU PRESSE-PAPIERS, une fois par image : l'option suivie, les
// images branchées, la demande de la fenêtre jouée — y compris l'allumer ou
// l'éteindre, qui passe par le chemin d'un clic sur sa case et s'enregistre.
void AdvanceClipboard(ClipboardDesk& desk, const ClipboardReporters& reporters, UiWindows& windows,
                      GameSettings& settings, const OptionTargets& to, std::uint32_t now_ms);

}  // namespace moonclient
