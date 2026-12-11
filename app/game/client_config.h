#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"

namespace moonclient {

// LA CONFIGURATION DE CE CLIENT : à qui il parle.
//
// Elle vit dans `moonclient.yml`, À CÔTÉ DE L'EXÉCUTABLE, et c'est le seul
// endroit où une adresse est écrite : le programme n'en connaît aucune, si bien
// qu'on change de serveur sans recompiler. Le patcher la livre avec
// l'exécutable ; le modèle est `dist/moonclient.yml`.
//
// ⚠ CE N'EST NI `clientinfo.xml` NI `ExternalSettings_kr.lub`. Le client
// d'origine lit ces deux-là dans ses archives, et ils appartiennent à SON
// installation : les partager aurait fait dépendre ce client de fichiers qu'un
// autre modifie. Un seul fichier, à nous, et aucun repli : s'il manque, le
// client le dit et s'arrête.
//
//   servers:
//     - name: Moonlight-Destiny
//       address: moonlight-destiny.fr
//       port: 16900
//       web_login: https://site.moonlight-destiny.fr
//   web: moonlight-destiny.fr:8888
//   server_time_zone: Europe/Paris
//   test_server: 127.0.0.1:6900
//   archives:
//     - moonlight.grf
//     - data.grf
//   patcher:
//     mirrors:
//       - name: Moon Patch Server
//         list: https://moonlight-destiny.fr/moonpatcher/plist.txt
//         archives: https://moonlight-destiny.fr/moonpatcher/data/
//         manifest: https://moonlight-destiny.fr/moonpatcher/manifest.php
//         files: https://moonlight-destiny.fr/moonpatcher/files/
//     default_grf: moonlight.grf
//     require_hashes: false

// Un serveur de connexion, tel que le fichier le déclare.
struct ServerEntry {
  std::string name;
  std::string address;
  std::uint16_t port = 0;
  // L'ORIGINE DU SITE QUI IDENTIFIE SUR CE SERVEUR, `https://hôte[:port]`, sans
  // barre finale. Vide : non déclarée — voir `ComposeServerChoices`.
  //
  // 🔴 LE SITE ÉCRIT LE MOT DE PASSE À USAGE UNIQUE DANS LA BASE DE SON
  // SERVEUR : celui de la production ne vaut rien sur un serveur test.
  std::string web_login;
};

// UNE ADRESSE DE SERVEUR SANS NOM : `hôte:port`.
struct ServerAddress {
  std::string host;
  std::uint16_t port = 0;
};

// LE SERVEUR TEST PAR DÉFAUT : le serveur de connexion d'un rAthena lancé sur
// la machine du joueur, à son port d'usine.
inline constexpr std::string_view kDefaultTestServerHost = "127.0.0.1";
inline constexpr std::uint16_t kDefaultTestServerPort = 6900;

// UN SERVEUR DE PATCHS : où lire la liste, où prendre les archives.
//
// ⚠ LES DEUX ADRESSES SONT EN HTTPS, et le fichier qui en déclare une autre est
// refusé. Une archive de patch écrit dans le dossier du jeu, exécutables
// compris : la servir en clair, c'est laisser n'importe qui sur le chemin
// choisir ce que le joueur lancera.
struct PatchMirror {
  std::string name;
  // La liste des patchs : une ligne `<index> <archive> [<sha256>]` par patch.
  std::string list_url;
  // Le dossier des archives, TOUJOURS terminé par `/` : le nom d'une archive
  // s'y ajoute tel quel.
  std::string archive_url;
  // LE MIROIR DE FICHIERS, facultatif : le manifeste de ce qu'il publie, et le
  // dossier qui le sert, TOUJOURS terminé par `/`. Les deux, ou aucun. Voir
  // `patcher/mirror_sync.h`.
  std::string manifest_url;
  std::string files_url;
};

// 2 Mio/s : 3,3 Go en une demi-heure de jeu, sans prendre toute une ligne.
inline constexpr std::uint64_t kDefaultBackgroundKibPerSecond = 2048;

struct PatcherConfig {
  // Dans l'ordre du fichier : le premier qui répond sert.
  std::vector<PatchMirror> mirrors;
  // L'archive qu'enrichit un patch qui ne nomme pas la sienne.
  std::string default_grf;
  // Vrai : un patch sans empreinte dans la liste est refusé. Une empreinte
  // PRÉSENTE est vérifiée dans tous les cas.
  bool require_hashes = false;
  // Vrai : un patch qui vise une archive absente la crée. ⚠ FAUX PAR DÉFAUT :
  // une archive qui manque par accident renaîtrait avec le seul contenu du
  // patch, et l'installation se croirait à jour.
  bool create_grf = false;
  // LE DÉBIT DES TÉLÉCHARGEMENTS EN ARRIÈRE-PLAN, en Kio/s (ADR 0165). Bridé
  // pour ne pas saturer la ligne pendant que l'on joue ; 0 les coupe.
  std::uint64_t background_kib_per_second = kDefaultBackgroundKibPerSecond;
};

// Celui du serveur Moonlight.
inline constexpr std::string_view kDefaultServerTimeZone = "Europe/Paris";

struct ClientConfig {
  // Dans l'ordre du fichier : le PREMIER est celui qu'un lancement sans
  // argument rejoint.
  std::vector<ServerEntry> servers;
  // L'adresse du service web du serveur — emblèmes de guilde —, telle
  // qu'écrite : `hôte:port`, avec ou sans schéma. Vide : pas de service web.
  std::string web;
  // LE FUSEAU HORAIRE DU SERVEUR, au nom de la base des fuseaux : le cycle jour
  // et nuit se cale sur l'heure qu'il fait LÀ-BAS. Le serveur n'envoie que des
  // instants, jamais son fuseau. Absent du fichier : `kDefaultServerTimeZone`.
  std::string server_time_zone = std::string(kDefaultServerTimeZone);
  // LES ARCHIVES DU JEU, par priorité DÉCROISSANTE : la première l'emporte.
  // Des noms relatifs à l'installation, de GRF ou de `.moon` (ADR 0164)
  // mêlés : chacune se reconnaît à sa signature. Une fusion de patch THOR ne
  // vise jamais un `.moon` : `default_grf` nomme un GRF.
  //
  // 🔴 C'EST LA SEULE LISTE QUE LE CLIENT MONTE : aucun autre fichier de
  // l'installation ne décide de ce qui est monté.
  std::vector<std::string> archives;
  // Absent : le client ne se patche pas — c'est le cas d'un arbre de
  // développement, qui pointe sur un serveur local.
  std::optional<PatcherConfig> patcher;
  // LE SERVEUR TEST, que le lancement sonde sans rien lui envoyer : présent,
  // l'écran de connexion le propose. Écrit `test_server: hôte:port` ; absent
  // du fichier, le serveur local par défaut. Voir `server_choice.h`.
  ServerAddress test_server{.host = std::string(kDefaultTestServerHost),
                            .port = kDefaultTestServerPort};
};

// Le nom du fichier, à la racine de l'installation.
inline constexpr std::string_view kClientConfigFileName = "moonclient.yml";

// Lit le texte du fichier.
//
// ⚠ UN FICHIER SANS SERVEUR EST UNE ERREUR, et non un fichier vide : un client
// qui ne sait à qui parler ne peut rien faire, et le dire tout de suite vaut
// mieux qu'un écran de connexion qui n'aboutit jamais. De même d'un serveur
// sans adresse ou dont le port n'en est pas un — l'erreur nomme lequel.
//
// ⚠ ET UN FICHIER SANS ARCHIVE AUSSI : sans elles, il n'y a rien à dessiner.
// Un nom d'archive qui sortirait de l'installation — absolu, ou par `..` —
// est refusé. De même d'un `test_server` qui n'est pas `hôte:port`, et d'un
// `web_login` qui n'est pas une origine `https://`.
[[nodiscard]] ro::core::Result<ClientConfig> ParseClientConfig(std::string_view text);

// Lit `hôte:port`. Une adresse IPv6 s'écrit entre crochets : `[::1]:6900`.
// Rien si l'hôte manque ou si le port n'est pas un nombre de 1 à 65535.
[[nodiscard]] std::optional<ServerAddress> ParseServerAddress(std::string_view text);

}  // namespace moonclient
