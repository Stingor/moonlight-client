#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "ro/core/error.h"
#include "ro/sim/survivors_journal.h"

#include "survivors/survivors_pending.h"
#include "survivors/survivors_ranking_session.h"
#include "survivors/survivors_stage.h"

namespace moonclient {

// LES FICHIERS DU MODE SURVIVORS, dans `savedata\survivors\`, écrits d'un
// bloc (écriture atomique) :
//
// - `last_run.msvj` : le journal de la dernière partie, finie ou
//   interrompue, au format de `EncodeSurvivorsJournal`. Il redonne la partie
//   entière par `ReplaySurvivors`.
// - `interrupted_run.msve` : la fin d'une partie que la perte de liaison a
//   interrompue (Q3). Elle se montre à la prochaine ouverture de la salle,
//   une seule fois : la lire la retire. Garder la fin plutôt que la rejouer
//   depuis le journal épargne des secondes de rejeu à l'ouverture.
//
// - `pending\<personnage>_<jeton>_<heure du jeton>.msvj` : le journal d'une
//   partie classée qui attend son verdict, au même format. Il part avec la fin
//   de la partie à chaque envoi, et se retire avec elle.
inline constexpr std::string_view kSurvivorsSaveFolder = "survivors";
inline constexpr std::string_view kLastRunFileName = "last_run.msvj";
inline constexpr std::string_view kInterruptedEndingFileName = "interrupted_run.msve";
inline constexpr std::string_view kPendingJournalFolder = "pending";
inline constexpr std::string_view kPendingJournalExtension = ".msvj";
// Un journal en attente se retire de lui-même une fois son jeton mort depuis
// longtemps : deux fois sa durée de vie après son heure, pour couvrir l'écart
// de l'horloge de la machine à celle du serveur.
inline constexpr std::int64_t kPendingJournalKeptS = 2 * kSurvivorsTicketLifetimeS;

[[nodiscard]] std::filesystem::path SurvivorsSavePath(const std::filesystem::path& client_root,
                                                      std::string_view file_name);

// Petit-boutiste :
//   "MSVE" | version u16 | class_id u16 | le bilan, champ par champ dans
//   l'ordre de SurvivorsTally (outcome sur u8) | tués par espèce : nombre u16,
//   puis (id u16, valeur u64) | dégâts par skill : de même | cartes : nombre
//   u8, puis (id u16, niveau u8) | zeny u32 | tableau u8 | année ISO i32 |
//   semaine u8 | cartes tombées : nombre u16, puis id u16 | glaçages u64 |
//   équipe u8 | évolué u8 | pas de la victoire suivie d'une Nuit u32, ou 0
// La version 1 s'arrête aux Zeny et se lit encore : partie libre, aucune
// carte tombée, aucun glaçage. La version 3 s'arrête avant la Nuit. Ce que la
// partie avait gagné à sa victoire (`SurvivorsEnding::victory`) ne s'écrit pas.
[[nodiscard]] std::vector<std::uint8_t> EncodeSurvivorsEnding(const SurvivorsEnding& ending);
// kUnexpectedEnd trop court ; kBadSignature ; kUnsupportedVersion ;
// kCorruptData pour une issue ou un tableau inconnus, ou des octets en trop.
[[nodiscard]] ro::core::Result<SurvivorsEnding> DecodeSurvivorsEnding(
    std::span<const std::uint8_t> bytes);

// Le journal d'une partie finie.
[[nodiscard]] ro::core::Result<void> SaveLastRun(const std::filesystem::path& client_root,
                                                 const ro::sim::SurvivorsJournal& journal);
// Le journal d'une partie interrompue, et sa fin.
[[nodiscard]] ro::core::Result<void> SaveInterruptedRun(const std::filesystem::path& client_root,
                                                        const ro::sim::SurvivorsJournal& journal,
                                                        const SurvivorsEnding& ending);
// La fin seule, pour une partie sans journal à rejouer.
[[nodiscard]] ro::core::Result<void> SaveInterruptedEnding(const std::filesystem::path& client_root,
                                                           const SurvivorsEnding& ending);
// La fin d'une partie interrompue, retirée du disque ; rien sans fichier. Un
// fichier illisible se retire aussi, en le disant au journal du client : il
// ne se montrerait jamais.
[[nodiscard]] std::optional<SurvivorsEnding> TakeInterruptedEnding(
    const std::filesystem::path& client_root);
// Un journal relu, tel que DecodeSurvivorsJournal le rend ; kNotFound sans
// fichier.
[[nodiscard]] ro::core::Result<ro::sim::SurvivorsJournal> ReadJournalFile(
    const std::filesystem::path& path);

// ── LE JOURNAL D'UNE PARTIE CLASSÉE QUI ATTEND SON VERDICT ──────────────────
//
// Son fichier se nomme du personnage, du jeton et de l'heure du jeton de
// l'entrée. Le serveur n'entre pas dans le nom : `LoadPendingJournal` ne rend
// que le journal qui est bien celui de l'entrée.
[[nodiscard]] std::filesystem::path PendingJournalPath(const std::filesystem::path& client_root,
                                                       const SurvivorsPendingResult& entry);
// Écrit le journal de l'entrée ; sans effet quand son fichier existe déjà.
[[nodiscard]] ro::core::Result<void> KeepPendingJournal(const std::filesystem::path& client_root,
                                                        const SurvivorsPendingResult& entry,
                                                        const std::vector<std::uint8_t>& journal);
// Les octets du journal de l'entrée. Rien sans fichier, ou quand le fichier
// n'est pas le sien : une autre taille que celle que l'entrée a dite, un
// journal illisible, d'une autre graine ou d'une autre version de règles.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> LoadPendingJournal(
    const std::filesystem::path& client_root, const SurvivorsPendingResult& entry);
void DropPendingJournal(const std::filesystem::path& client_root,
                        const SurvivorsPendingResult& entry);
// Retire les journaux en attente dont le nom dit un jeton mort depuis
// `kPendingJournalKeptS`, à l'heure `now_utc_s` de la machine : aucune entrée
// ne les enverra plus. Un fichier d'un autre nom reste. Rend leur nombre.
std::size_t PrunePendingJournals(const std::filesystem::path& client_root, std::int64_t now_utc_s);

}  // namespace moonclient
