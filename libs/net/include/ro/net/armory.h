#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/core/error.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/armory.h"
#include "ro/sim/session_settings.h"

namespace ro::net {

// L'ARMURERIE SUR LE FIL — `CZ 0x0F7A`, `ZC 0x0F7B` à `0x0F87`, tous à
// longueur écrite.
//
//   CZ 0x0F7A commande   [op:2][len:2][cmd:1][arg:4]                  9 octets
//                        … suivie de [name:24] pour créer, renommer  33 octets
//                          et copier un set
//                        … suivie de [piece_no:4] pour poser et pour  13 octets
//                          l'étoile des favoris, et du costume d'un
//                          look qui se porte
//                        … suivie de [features:4] pour ouvrir quand   13 octets
//                          le serveur sert l'organisation
//                        … suivie de n × [entrée:4] pour un geste     9 + 4n
//                          groupé, 1 ≤ n ≤ 16
//                        … suivie de [before:8] pour le journal       17 octets
//   ZC 0x0F7B début      [op:2][len:2][total:2][max_pieces:2][max_costumes:2]
//                        [holder_count:1] puis holder_count × [name:24]
//   ZC 0x0F7C morceau    [op:2][len:2][count:2] puis count × entrée
//   ZC 0x0F7D fin        [op:2][len:2][total:2]
//   ZC 0x0F7E pièce      [op:2][len:2] puis une entrée
//   ZC 0x0F7F partie     [op:2][len:2][piece_no:4]
//   ZC 0x0F80 verdict    [op:2][len:2][cmd:1][result:1][arg:4][piece_no:4]
//                        [count:2][remaining:2]
//   ZC 0x0F81 sets       [op:2][len:2][max_sets:2][count:2] puis count × set
//   ZC 0x0F82 set        [op:2][len:2] puis un set
//   ZC 0x0F83 set parti  [op:2][len:2][set_no:2]
//   ZC 0x0F84 looks      [op:2][len:2][total:2][acquired:2][first:2][count:2]
//                        puis count × look
//   ZC 0x0F85 ouverts    [op:2][len:2][acquired:2][count:2]
//                        puis count × [item_id:4]
//   ZC 0x0F86 styles     [op:2][len:2][count:2] puis count × style
//   ZC 0x0F87 journal    [op:2][len:2][count:2] puis count × ligne (148)
//   ZC 0x0F88 porté      [op:2][len:2][count:1] puis count × place (10)
//
//   entrée (75 octets)   [piece_no:4][where:1][holder:1][flags:1]
//                        puis EQUIPITEM_INFO (68)
//   set (111 octets)     [set_no:2][kind:1][order:2][job:2][name:24]
//                        [pieces:20×4], `pieces[étage × 10 + place]`, 0 : libre
//   look (7 octets)      [item_id:4][sprite:2][flags:1], 0x01 acquis, 0x02 cape,
//                        puis, garde-robe annoncée, 0x04 portable par le job,
//                        0x08 0x10 0x20 les étages haut, milieu, bas
//   style (4 octets)     [set_no:2][color:1][flags:1], 0x01 verrouillé
//   place (10 octets)    [place:1][item_id:4][transmog:4][flags:1], 0x01 caché
//                        par le job ; par place croissante
//
// L'ARGUMENT D'UNE OUVERTURE est le numéro que le client lui donne : le
// serveur ne le lit pas, et le renvoie inchangé dans le verdict, qui dit
// ainsi à quelle ouverture il répond.
//
// Un morceau porte 436 entrées au plus ; la liste se termine par le nombre
// d'entrées envoyées, puis vient celle des sets. L'ordre est garanti : les
// trames d'objets du sac, puis les différences de pièces du geste, celles de
// ses sets, puis son verdict.
//
// 🔴 RIEN NE PART AVANT LA RÈGLE `kArmory` DU SERVEUR (`ZC 0x0F38`) : un
// serveur qui ne la dit pas ne sert pas l'armurerie. La commande `LOOKS`
// attend en plus la règle `kArmoryLooks`, et une session qui tient
// l'armurerie : le serveur la refuserait. Les commandes de l'organisation —
// gestes groupés, marque et verrou, ordre des sets, journal — attendent la
// règle `kArmoryOrganize`, et l'ouverture ne dit savoir lire `0x0F86` qu'avec
// elle : sans, elle garde ses neuf octets.
//
// LA COLLECTION DE LOOKS (`0x0F84`) arrive en morceaux d'entrées de 7 octets,
// par objet croissant, puis le verdict de la commande. Les looks qui
// s'ouvrent (`0x0F85`) arrivent sans demande, et pas seulement après un
// geste : après les différences d'un geste et avant son verdict, avant le
// verdict d'une ouverture, ou seuls, au rattrapage du staff. Le serveur
// n'envoie ni l'une ni l'autre à une session qui n'a jamais demandé la
// collection.
//
// LA GARDE-ROBE attend la règle `kArmoryWardrobe` : ses trois commandes ne
// partent pas avant, et `LOOKS` ne l'annonce qu'avec elle. Une session qui l'a
// annoncée reçoit l'état porté (`0x0F88`), ENTIER, après les looks et avant
// leur verdict, puis de nouveau à chaque changement : un port, un retrait, le
// styliste, un changement de job.
//
// 🔴 LA RÈGLE NE SUFFIT PAS : la table des longueurs, tirée des sources du
// serveur, doit connaître `0x0F88`. Sans, le client ne saurait pas découper la
// trame, et toute la suite du flux serait perdue ; il n'annonce donc pas la
// garde-robe (`ArmoryLookWornFramed`).
//
// ⚠ UNE TRAME MAL FORMÉE N'APPLIQUE RIEN, pas même la partie lisible : une
// liste à moitié lue passerait pour l'armurerie entière, et un compte qui ment
// ou une valeur hors de son domaine disent que la trame n'est pas celle qu'on
// croit lire.

inline constexpr std::size_t kArmoryHolderNameSize = 24;
inline constexpr std::size_t kArmoryEntrySize = 75;
inline constexpr std::size_t kArmorySetEntrySize = 111;
// Le nom d'un set sur le fil : 24 octets d'UTF-8 au plus, complétés de zéros,
// sans terminateur exigé à 24.
inline constexpr std::size_t kArmorySetNameSize = 24;
// Le bit 0 des drapeaux d'une entrée : le personnage connecté peut la porter.
inline constexpr std::uint8_t kArmoryWearableFlag = 0x01;
// Le bit 1 : la ligne compte sous le plafond des costumes, sinon sous celui des
// pièces. C'est la famille que le serveur compte : le client la lit, il ne la
// déduit pas de l'objet.
inline constexpr std::uint8_t kArmoryCostumeFlag = 0x02;
// Les bits 2 et 3, pour une pièce ailleurs : elle est dans le storage du compte
// de jeu connecté, ou dans le cart du personnage connecté.
inline constexpr std::uint8_t kArmoryInStorageFlag = 0x04;
inline constexpr std::uint8_t kArmoryInCartFlag = 0x08;
// La version du protocole qui sert les pièces et les sets.
inline constexpr int kArmoryProtocolPieces = 1;
// La version du protocole de la collection de looks (règle `kArmoryLooks`).
inline constexpr int kArmoryLooksProtocol = 1;
inline constexpr std::size_t kArmoryLookEntrySize = 7;
// La version du protocole de l'organisation (règle `kArmoryOrganize`).
inline constexpr int kArmoryOrganizeProtocol = 1;
// CE QUE L'OUVERTURE DIT SAVOIR LIRE : la marque et le verrou des sets.
inline constexpr std::uint32_t kArmoryFeatureSetStyle = 0x01;
inline constexpr std::size_t kArmorySetStyleSize = 4;
// La version du protocole de la garde-robe (règle `kArmoryWardrobe`).
inline constexpr int kArmoryWardrobeProtocol = 1;
// L'`arg` DE `LOOKS` QUI ANNONCE LA GARDE-ROBE ; la session le garde jusqu'à
// sa déconnexion.
inline constexpr std::uint32_t kArmoryLooksWardrobe = 0x01;
// L'ÉTAT PORTÉ : son opcode, son en-tête — compte compris — et une place.
inline constexpr std::uint16_t kArmoryLookWornOpcode = 0x0F88;
inline constexpr std::size_t kArmoryLookWornHeadSize = 5;
inline constexpr std::size_t kArmoryLookWornEntrySize = 10;

// Le début d'une liste, décodé.
struct ArmoryListStart {
  std::uint16_t total = 0;
  // LES DEUX PLAFONDS DU SERVEUR : les pièces qui ne sont pas des costumes, et
  // les costumes. Chacun compte les lignes de sa famille, sorties comprises.
  std::uint16_t max_pieces = 0;
  std::uint16_t max_costumes = 0;
  // En UTF-8, dans l'ordre de leur rang.
  std::vector<std::string> holder_names;
};

// La liste des sets, décodée.
struct ArmorySetList {
  std::uint16_t max_sets = 0;
  std::vector<sim::ArmorySet> sets;
};

// UN DÉBUT DE LISTE À L'ANCIENNE FORME, sans `max_costumes`, a deux octets de
// moins : sa queue ne tombe plus sur des noms entiers, et il est refusé.
[[nodiscard]] core::Result<ArmoryListStart> DecodeArmoryListStart(
    std::span<const std::uint8_t> frame);
// `holder_count` : les noms que le début de la liste a donnés. Un rang au-delà
// rend la trame mal formée.
[[nodiscard]] core::Result<std::vector<sim::ArmoryPiece>> DecodeArmoryList(
    std::span<const std::uint8_t> frame, std::size_t holder_count);
[[nodiscard]] core::Result<std::uint16_t> DecodeArmoryListEnd(std::span<const std::uint8_t> frame);
[[nodiscard]] core::Result<sim::ArmoryPiece> DecodeArmoryPiece(std::span<const std::uint8_t> frame,
                                                               std::size_t holder_count);
[[nodiscard]] core::Result<std::uint32_t> DecodeArmoryPieceGone(
    std::span<const std::uint8_t> frame);
[[nodiscard]] core::Result<sim::ArmoryVerdict> DecodeArmoryVerdict(
    std::span<const std::uint8_t> frame);
// Un set refuse un numéro nul ou un genre inconnu ; une place de l'étage
// Costume que cet étage n'a pas rend la trame mal formée.
[[nodiscard]] core::Result<ArmorySetList> DecodeArmorySetList(std::span<const std::uint8_t> frame);
[[nodiscard]] core::Result<sim::ArmorySet> DecodeArmorySet(std::span<const std::uint8_t> frame);
[[nodiscard]] core::Result<std::uint16_t> DecodeArmorySetGone(std::span<const std::uint8_t> frame);
// La marque et le verrou de sets. Un compte qui ne répond pas à la queue, un
// numéro nul ou un drapeau inconnu rendent la trame mal formée.
[[nodiscard]] core::Result<std::vector<sim::ArmorySetStyle>> DecodeArmorySetStyles(
    std::span<const std::uint8_t> frame);
// Un morceau de la collection. Un compte qui ne répond pas à la queue, un
// morceau au-delà du total ou un drapeau inconnu rendent la trame mal formée.
[[nodiscard]] core::Result<sim::ArmoryLookChunk> DecodeArmoryLookList(
    std::span<const std::uint8_t> frame);
// Des looks qui viennent de s'ouvrir, d'un geste ou non. Même réserve sur le
// compte.
[[nodiscard]] core::Result<sim::ArmoryLooksOpened> DecodeArmoryLooksOpened(
    std::span<const std::uint8_t> frame);
// Une page du journal, les plus récentes d'abord. Un compte qui ne répond pas
// à la queue, un curseur nul ou des curseurs qui ne décroissent pas rendent la
// trame mal formée.
[[nodiscard]] core::Result<std::vector<sim::ArmoryLogLine>> DecodeArmoryLog(
    std::span<const std::uint8_t> frame);

// L'ÉTAT PORTÉ, ENTIER. Une place inconnue, des places qui ne croissent pas,
// un look et un transmog à la même place, un transmog à la cape ou un compte
// qui ne répond pas à la queue rendent la trame mal formée.
[[nodiscard]] core::Result<std::vector<sim::ArmoryWornPlace>> DecodeArmoryLooksWorn(
    std::span<const std::uint8_t> frame);
// LA TABLE DES LONGUEURS CONNAÎT-ELLE L'ÉTAT PORTÉ ? Sans, la garde-robe ne
// s'annonce pas.
[[nodiscard]] bool ArmoryLookWornFramed() noexcept;

// Applique une trame de l'armurerie ; `kUnhandled` pour toute autre.
[[nodiscard]] FrameOutcome ApplyArmoryFrame(const Frame& frame, sim::Armory& armory);

// UNE COMMANDE À ENVOYER.
struct ArmoryRequest {
  sim::ArmoryCommand command = sim::ArmoryCommand::kOpen;
  std::uint32_t arg = 0;
  // Créer, renommer et copier : le nom, en UTF-8, de un à
  // `kArmorySetNameSize` octets.
  std::string set_name;
  // Poser : la pièce qui tient désormais la place. L'étoile : la pièce visée.
  std::uint32_t piece_no = 0;
  // UN GESTE GROUPÉ : ses entrées, de 1 à `sim::kArmoryManyMost` — des
  // `piece_no` pour prendre, des places du sac pour ranger.
  std::vector<std::uint32_t> entries;
  // LE JOURNAL : le curseur de la plus ancienne ligne reçue, zéro pour les
  // plus récentes.
  std::uint64_t log_before = 0;
};

// UNE COMMANDE PART, et s'inscrit en vol jusqu'à son verdict.
//
// Refusée sans rien envoyer : avant la règle du serveur, une commande inconnue,
// un nom vide, trop long ou qui n'est pas de l'UTF-8, une pose ou une étoile
// sans pièce, une étoile ni posée ni retirée, ou la même commande déjà en vol
// sur le même argument — sur la même pièce pour l'étoile. Un second clic ne
// la redemande pas. « Ranger l'équipement non porté » est refusé tant que son
// enchaînement court. Une commande de l'organisation est refusée avant la
// règle `kArmoryOrganize`, un geste groupé sans entrée ou au-delà de seize,
// une entrée nulle, une marque à un drapeau inconnu, un journal hors de 1 à
// `sim::kArmoryLogPage` lignes. Une commande de la garde-robe est refusée
// avant sa règle, armurerie non tenue, à une place inconnue ou sans pièce.
//
// `kClose` part toujours, n'attend aucune réponse, et fait oublier la liste.
//
// ⚠ ELLE N'APPLIQUE RIEN D'AVANCE : la pièce ou le set change quand sa
// différence arrive.
[[nodiscard]] core::Result<void> RequestArmory(Connection& link,
                                               const sim::SessionSettings& session,
                                               sim::Armory& armory, const ArmoryRequest& request,
                                               std::uint32_t now_ms);
// La même, pour une commande sans suite.
[[nodiscard]] core::Result<void> RequestArmory(Connection& link,
                                               const sim::SessionSettings& session,
                                               sim::Armory& armory, sim::ArmoryCommand command,
                                               std::uint32_t arg, std::uint32_t now_ms);

// LA GARDE-ROBE. Une de ses trois commandes ; l'`arg` de `LOOKS`, le drapeau
// qui l'annonce ou zéro ; ce qu'elles exigent pour partir — la règle,
// l'armurerie tenue, une place connue, une pièce.
[[nodiscard]] bool ArmoryIsWardrobeCommand(sim::ArmoryCommand command) noexcept;
[[nodiscard]] std::uint32_t ArmoryLooksArg(const sim::SessionSettings& session) noexcept;
[[nodiscard]] core::Result<void> CheckArmoryWardrobeRequest(const sim::SessionSettings& session,
                                                            const sim::Armory& armory,
                                                            const ArmoryRequest& request);

// ENCHAÎNE LE LOT SUIVANT de « Ranger l'équipement non porté » quand il est dû,
// à appeler à chaque tour. Vrai si un lot est parti.
[[nodiscard]] core::Result<bool> PumpArmoryUnworn(Connection& link,
                                                  const sim::SessionSettings& session,
                                                  sim::Armory& armory, std::uint32_t now_ms);

}  // namespace ro::net
