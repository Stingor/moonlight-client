#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "capture/clipboard_history.h"

namespace moonclient {

// ── L'HISTORIQUE DU PRESSE-PAPIERS, D'UNE SESSION À L'AUTRE ─────────────────
//
// 🔴 SEULEMENT QUAND LE JOUEUR L'A DEMANDÉ, et seulement le temps qu'il le
// veut : le fichier n'existe que tant que l'historique ET sa garde sont
// allumés. Éteindre l'un ou l'autre l'efface. Il porte en clair ce qui a été
// copié — un chuchotement compris —, et il est CHEZ LE JOUEUR, comme les
// personnages récents : le serveur n'en sait rien.
//
// ⚠ LES TEXTES SEULEMENT : une capture ou un GIF reste en mémoire. Les écrire
// ferait d'un fichier de réglages un dossier d'images.
//
// ⚠ L'ÂGE VOYAGE EN HEURE MURALE, `copied_at` en secondes Unix : l'horloge de
// la session meurt avec elle. Une heure à venir — une horloge reculée — se lit
// « à l'instant ».
//
// ⚠ DEUX CLIENTS OUVERTS EN MÊME TEMPS : le dernier qui écrit l'emporte. C'est
// une commodité, pas un journal.

inline constexpr std::string_view kClipboardHistoryFileName = "clipboard_history.yml";

[[nodiscard]] std::filesystem::path ClipboardHistoryPath(const std::filesystem::path& client_root);

// Le texte du fichier.
[[nodiscard]] std::string FormatClipboardHistory(std::span<const SavedClip> saved,
                                                 std::int64_t now_unix_s);

// Relit le texte du fichier. Illisible, ou d'une version inconnue : VIDE —
// l'absence de mémoire n'est pas une panne. Une entrée sans texte est sautée.
[[nodiscard]] std::vector<SavedClip> ParseClipboardHistory(std::string_view body,
                                                           std::int64_t now_unix_s);

// Le fichier lu, ou rien quand il manque ou ne se lit pas.
[[nodiscard]] std::vector<SavedClip> LoadClipboardHistory(const std::filesystem::path& path);

// Réécrit le fichier d'un trait. Rend faux si le disque refuse.
bool SaveClipboardHistory(const std::filesystem::path& path, std::span<const SavedClip> saved);

// L'efface ; un fichier absent n'est pas une faute.
void ForgetClipboardHistoryFile(const std::filesystem::path& path);

}  // namespace moonclient
