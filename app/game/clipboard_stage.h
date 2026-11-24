#pragma once

#include <cstdint>
#include <filesystem>

#include "capture/clipboard_desk.h"

namespace ro::ui {
struct ChatWindows;
}  // namespace ro::ui

namespace moonclient {

class ChatTabsView;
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
// `client_root` porte le dossier où l'historique se garde, quand l'option le
// demande.
[[nodiscard]] ClipboardDeskAsk AdvanceClipboard(
    ClipboardDesk& desk, const ClipboardReporters& reporters, UiWindows& windows,
    GameSettings& settings, const OptionTargets& to, const ClipboardLinkContext& context,
    const std::filesystem::path& client_root, std::uint32_t now_ms);

// L'HISTORIQUE RANGÉ DANS LA CONVERSATION, une fois par image : le rangement
// suit le profil de disposition, et `clipboard.docked` recopie ce qui vaut.
//
// ⚠ SORTI DE LA CONVERSATION — tiré hors d'elle, laissé seul dans une
// flottante, ou par un profil —, IL REDEVIENT SA FENÊTRE, OUVERTE : le joueur
// qui le sort veut le voir. Rangé, sa fenêtre reste fermée, et la touche qui
// l'ouvrirait montre son onglet.
void FollowClipboardDock(ClipboardRound& clipboard, ChatTabsView& tabs,
                         ro::ui::ChatWindows& windows);

}  // namespace moonclient
