#pragma once

#include <string>
#include <vector>

namespace moonclient {

// CE QUE LA SECTION DE CAPTURE ÉCRIT À LA VOLÉE.
//
// ⚠ DES TAMPONS QUI SURVIVENT À LA COMPOSITION : une rangée d'options n'en garde
// qu'un pointeur.
struct CaptureOptionText {
  // Le bouton de tracé : il dit s'il DÉFINIT ou REDÉFINIT.
  std::string zone_label;
  // La conséquence chiffrée des curseurs.
  std::string note;
  // Les infobulles longues, recollées de leurs paragraphes : le catalogue de
  // traduction range une entrée par LIGNE, et une clé multiligne y perdrait sa
  // moitié du bas.
  std::string record_help;
  std::string picture_help;
  std::vector<const char*> formats;
  std::vector<std::string> limit_labels;
  std::vector<const char*> limits;
  std::vector<const char*> qualities;
};

}  // namespace moonclient
