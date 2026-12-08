#pragma once

#include <cstdint>

namespace ro::sim {

// CE QUE LE SERVEUR DIT DE LA SESSION dans ses réglages (`ZC_MOONLIGHT_SETTINGS`),
// et seulement à un client qu'il a reconnu.
//
// ⚠ RIEN NE S'Y DEVINE NI NE S'Y GARDE : chaque champ vaut son défaut tant que
// le serveur n'a rien dit, et ce qu'il dit ensuite fait foi, y compris à la
// baisse. Ce qui en dépend le relit à chaque image plutôt que de retenir un
// verdict.
struct SessionSettings {
  // LE NIVEAU DE GROUPE DU COMPTE. Zéro : un joueur, ou un serveur muet.
  std::uint8_t group_level = 0;

  // LA VITESSE DE MARCHE, en millisecondes par case.
  //
  // ⚠ ZÉRO VEUT DIRE « IL N'A RIEN DIT », et ce n'est pas la même chose que la
  // vitesse normale : tant qu'elle vaut zéro, le curseur du volet du staff garde
  // son défaut au lieu de sauter sur un chiffre inventé.
  std::uint16_t walk_speed = 0;

  // `@killer` : le personnage attaque les joueurs hors des cartes PvP.
  bool killer = false;
  // `@killable` : les joueurs peuvent l'attaquer hors des cartes PvP.
  bool killable = false;
  // `@playertest` : les plafonds GM d'ASPD et de delay de skill sont ignorés,
  // pour jouer à la cadence d'un joueur.
  bool player_test = false;
  // `@nodelay` : les skills n'ont ni cooldown, ni after-cast delay, ni incantation.
  bool no_delay = false;
  // LE TRACEUR DU STAFF : les familles de variables et de quêtes que le serveur
  // annonce à chaque changement, un bit chacune (`ro::net::kStaffTrace*`).
  // Zéro : éteint, c'est le défaut du serveur.
  std::uint8_t staff_trace = 0;
  // LE RELAI DU CANAL DISCORD est-il ouvert pour ce personnage ? Le serveur
  // retient ce réglage par personnage, et le croit vrai tant qu'il n'a rien dit.
  bool discord_chat = true;
  // ⚠ PAS UNE PAROLE DU SERVEUR, LA MARQUE DU CLIENT : la demande de rallumer
  // ce relai est déjà partie depuis l'entrée en jeu, et elle ne part qu'une
  // fois (voir `ro::net::ReviveDiscordRelay`).
  bool discord_chat_revived = false;

  // ── LES RÈGLES DU SERVEUR (`ZC_MOONLIGHT_SERVER_RULES`) ────────────────────
  //
  // Les défauts sont ceux d'un serveur rAthena pre-renewal d'usine, sauf le
  // délai après téléportation, propre au serveur Moonlight : ils valent tant que
  // le serveur n'a rien dit, et un serveur qui ne connaît pas ce paquet ne le
  // dira jamais.
  //
  // LE RAYON DE VUE, en cases autour du personnage : le serveur ne fait
  // connaître au client que les acteurs à cette distance. Au-delà, un compagnon
  // disparaît du monde connu, et une cible n'y figure pas.
  int view_cells = kDefaultViewCells;
  // LA PORTÉE DU JEU, en cases : ce que le serveur tolère hors de la vue — un
  // compagnon plus loin du maître est ramené, un PNJ ou une échoppe plus loin
  // refuse de s'ouvrir. Un client d'origine voit exactement à cette portée ;
  // moonclient voit plus loin. Zéro : le serveur n'a rien dit, et elle se
  // confond avec la vue.
  int game_area_cells = 0;
  // LE PLUS LONG CHEMIN qu'une marche peut demander, en pas : au-delà, le
  // serveur la refuse sans rien dire.
  int max_walk_path_steps = kDefaultMaxWalkPathSteps;
  // Les niveaux maximum d'un homoncule, et d'une forme mutée (« S »).
  int homunculus_max_level = kDefaultHomunculusMaxLevel;
  int homunculus_s_max_level = kDefaultHomunculusSMaxLevel;
  // Le délai pendant lequel le serveur refuse l'attaque d'un homoncule après sa
  // téléportation avec le maître, en millisecondes. ⚠ UNE OPTION DU SERVEUR
  // MOONLIGHT (`homunc_teleport_acd`), qu'un rAthena d'usine n'a pas : le défaut
  // est la valeur de sa configuration.
  std::uint32_t homunculus_teleport_hold_ms = kDefaultHomunculusTeleportHoldMs;
  // LA TAXE DES ÉCHOPPES DE VENTE, en dix-millièmes du total d'une demande
  // d'achat : l'acheteur paie le total, le vendeur en touche le reste, tronqué.
  // Elle ne s'applique qu'à un total d'au moins `vending_tax_min_zeny`. Une
  // taxe nulle ne retient rien ; l'échoppe d'achat n'est jamais taxée.
  int vending_tax_permyriad = kDefaultVendingTaxPermyriad;
  std::int64_t vending_tax_min_zeny = kDefaultVendingTaxMinZeny;
  // LE PLAFOND DE LA BANQUE, en zeny : le solde que le serveur accepte de
  // tenir, au-delà duquel il refuse un dépôt en bloc. Le défaut est celui d'un
  // rAthena d'usine, `INT32_MAX` ; le serveur Moonlight l'annonce sur
  // soixante-quatre bits.
  std::int64_t bank_zeny_max = kDefaultBankZenyMax;
  // LE PLAFOND DE LA POCHE, en zeny (`MAX_ZENY` du serveur) : ce qu'un
  // personnage peut porter. Un retrait de banque ou une recette d'échoppe qui
  // le dépasserait est refusé, une vente au PNJ créditée tronquée. Le défaut
  // est celui d'un rAthena d'usine, `INT32_MAX` ; le serveur Moonlight
  // l'annonce sur soixante-quatre bits.
  std::int64_t zeny_max = kDefaultZenyMax;
  // LA PLUS GRANDE PILE D'UN OBJET (`MAX_AMOUNT` du serveur) : ce qu'une case du
  // sac, de la charrette ou du coffre peut tenir, donc ce qu'une vente, un
  // dépôt d'échange, un troc ou une demande du staff peut porter. Le défaut est
  // celui d'un rAthena d'usine.
  std::int32_t item_amount_max = kDefaultItemAmountMax;
  // LA PLUS GRANDE PILE DU COFFRE DE COMPTE (`MAX_STORAGE_AMOUNT` du serveur),
  // qui peut dépasser celle du sac. ZÉRO : le serveur ne l'a pas dite, et le
  // coffre suit `item_amount_max` (voir `StorageAmountMax`). Le coffre de
  // guilde reste à `item_amount_max`.
  std::int32_t storage_amount_max = 0;
  // 🔴 LE PLUS GRAND NUMÉRO DE PARTITION DU COFFRE (`MAX_STORAGE_PARTITION`), PREUVE
  // que le serveur sert les partitions : zéro, aucune demande de partition ne
  // part, et le coffre garde ses onglets de serveur.
  int storage_partition_max = 0;
  // 🔴 LE SERVEUR GARDE LES FAVORIS DU COFFRE PAR PILE (lot 5, F1) : la liste
  // locale par identifiant ne sert plus que de reprise, une fois, et l'étoile
  // vient du drapeau de la liste du coffre.
  bool storage_favorites_served = false;
  // 🔴 LA VERSION DU PROTOCOLE DE L'ARMURERIE que le serveur sert, PREUVE qu'il
  // la sert : zéro, aucune commande d'armurerie ne part.
  int armory_protocol = 0;
  // 🔴 LE SERVEUR SERT LA COLLECTION DE LOOKS de l'armurerie (sa règle 39) :
  // faux, l'onglet Looks ne se montre pas et la commande `LOOKS` ne part pas.
  bool armory_looks_served = false;
  // 🔴 LE SERVEUR SERT L'ORGANISATION DE L'ARMURERIE (sa règle 40) : les
  // gestes groupés, la marque, le verrou et l'ordre des sets, le journal. Faux,
  // aucune de leurs commandes ne part, aucun de leurs contrôles ne se montre,
  // et l'ouverture garde ses neuf octets.
  bool armory_organize_served = false;
  // 🔴 LE SERVEUR SERT LA GARDE-ROBE DE L'ARMURERIE (sa règle 41), et le client
  // sait découper son état porté : porter un look sans l'objet, le retirer, le
  // débloquer. Faux, `LOOKS` ne l'annonce pas, aucune de ses commandes ne part
  // et l'onglet des looks garde ses mots d'avant.
  bool armory_wardrobe_served = false;
  // LES RÈGLES DU SERVEUR SONT ARRIVÉES. Avant, une règle à zéro ne dit pas
  // encore que le serveur ne sert pas : il ne l'a simplement pas dite.
  bool server_rules_received = false;
  // LE POIDS QUE LES PIÈCES JOINTES D'UN COURRIER PORTENT AU PLUS, dans l'unité
  // de `ro::sim::MailAddedWeight`. ZÉRO : le serveur ne limite rien, ou ne l'a
  // pas dit — aucun nombre ne se cite alors.
  std::int32_t mail_attachment_weight_max = 0;

  // LES COULEURS DU PERSONNAGE.
  //
  // 🔴 LA CADENCE DES CALQUES EST LA PREUVE que le serveur sait recevoir leurs
  // teintures : zéro tant qu'il ne l'a pas dite, et ce client n'envoie alors
  // aucune trame de calques.
  std::uint32_t style_layers_cadence_ms = 0;
  // Ce que le serveur range : variantes de corps, teintures de tête et de peau.
  // Zéro : non dit.
  int style_body_variants_max = 0;
  int style_layers_max = 0;
  // Les octets de trames de calques que le serveur reçoit par minute, au plus.
  int style_layers_bytes_per_minute = 0;
  // La distance au styliste, en cases, pour qu'une teinture d'objet soit reçue.
  // ZÉRO : le serveur n'exige pas l'atelier, une teinture d'objet se valide de
  // partout.
  int style_atelier_cells = 0;
  // 🔴 LA CADENCE DES TENUES EST LA PREUVE que le serveur sait recevoir les
  // demandes de code court et de garde-robe : zéro, aucune ne part.
  std::uint32_t style_outfit_cadence_ms = 0;
  // Les rangements de la garde-robe du compte. Zéro : non dit.
  int style_wardrobe_slots = 0;
  // 🔴 LES RETOUCHES QU'UN CALQUE PORTE AU PLUS, PREUVE que le serveur accepte
  // le profil mixte (le reste et les retouches) : zéro, aucune entrée n'en part.
  int style_layer_retouches_most = 0;
  // 🔴 LE DERNIER NUMÉRO DE CALQUE QUE LE SERVEUR ACCEPTE, preuve qu'il range les
  // calques jusque-là : zéro, aucun calque au-delà de la suite du corps ne part.
  // Un serveur qui la tait refuserait la trame entière.
  int style_layer_last = 0;
  // 🔴 LA CADENCE DES DEMANDES HORS DE VUE EST LA PREUVE que le serveur sert le
  // CZ 0x0F63 : zéro, aucune ne part.
  std::uint32_t style_absent_cadence_ms = 0;
  // Les char_id d'une demande hors de vue, au plus. Zéro : non dit.
  int style_absent_ids_most = 0;
  // 🔴 LE SERVEUR DE PERSONNAGES SERT LES RECETTES DE LA TABLÉE (CH 0x0F65) :
  // faux, aucune demande ne part, puisqu'un paquet inconnu y coupe la liaison.
  bool style_char_select_served = false;
  // Les bornes des numéros officiels, telles que le serveur les applique. Zéro :
  // non dites.
  int hair_style_min = 0;
  int hair_style_max = 0;
  int hair_color_min = 0;
  int hair_color_max = 0;
  int cloth_color_min = 0;
  int cloth_color_max = 0;

  static constexpr int kDefaultViewCells = 14;
  static constexpr int kDefaultMaxWalkPathSteps = 17;
  static constexpr int kDefaultHomunculusMaxLevel = 99;
  static constexpr int kDefaultHomunculusSMaxLevel = 275;
  static constexpr std::uint32_t kDefaultHomunculusTeleportHoldMs = 5000;
  static constexpr int kDefaultVendingTaxPermyriad = 500;
  static constexpr std::int64_t kDefaultVendingTaxMinZeny = 100'000'000;
  static constexpr std::int64_t kDefaultBankZenyMax = 2'147'483'647;
  static constexpr std::int64_t kDefaultZenyMax = 2'147'483'647;
  static constexpr std::int32_t kDefaultItemAmountMax = 30'000;
  // La taxe entière : le vendeur ne touche rien.
  static constexpr int kMaxVendingTaxPermyriad = 10'000;

  // La plus grande pile du coffre de compte, ou celle du sac tant que le
  // serveur ne l'a pas dite.
  [[nodiscard]] std::int32_t StorageAmountMax() const noexcept {
    return storage_amount_max > 0 ? storage_amount_max : item_amount_max;
  }

  // La portée du jeu, ou la vue tant que le serveur ne l'a pas dite.
  [[nodiscard]] int GameAreaCells() const noexcept {
    return game_area_cells > 0 ? game_area_cells : view_cells;
  }
};

}  // namespace ro::sim
