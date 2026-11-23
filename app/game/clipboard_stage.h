#pragma once

#include <cstdint>

#include "capture/clipboard_desk.h"

namespace moonclient {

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
// Rend le lieu à rejoindre, le monstre ou l'item à décrire qu'une ligne
// demande : le guidage, la fiche et les commandes du staff sont au jeu.
[[nodiscard]] ClipboardDeskAsk AdvanceClipboard(ClipboardDesk& desk,
                                                const ClipboardReporters& reporters,
                                                UiWindows& windows, GameSettings& settings,
                                                const OptionTargets& to,
                                                const ClipboardLinkContext& context,
                                                std::uint32_t now_ms);

}  // namespace moonclient
