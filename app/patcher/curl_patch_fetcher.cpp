// LE RÉSEAU DU PATCHER : un GET libcurl, lu par morceaux.

#include <cstdint>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "ro/core/utf8_path.h"

#include "patcher/http_patch_fetcher.h"
#include "web/curl_handle.h"

namespace moonclient::patcher {
namespace {

using web::CurlEasy;
using web::CurlMishap;
using web::CurlStatus;

constexpr std::string_view kSecureScheme = "https://";
constexpr const char* kUserAgent = "moonclient-patcher";
constexpr int kHttpOk = 200;
constexpr int kHttpPartialContent = 206;

// Les délais de garde. La réception se juge PAR DÉBIT : une archive de cent
// mégaoctets n'a pas à tenir en quinze secondes, mais un serveur muet trente
// secondes d'affilée est tombé.
constexpr long kConnectTimeoutMs = 20'000;
constexpr long kStalledAfterSeconds = 30;
constexpr long kStalledBelowBytesPerSecond = 1;

// Les redirections suivies, toutes en HTTPS : un miroir de téléchargement en
// demande parfois une ou deux.
constexpr long kMostRedirects = 10;

// Le suffixe du fichier en cours d'écriture.
constexpr std::string_view kPartialSuffix = ".part";

[[nodiscard]] std::unexpected<ro::core::Error> Refused(const std::string& url,
                                                       const std::string& why) {
  return ro::core::Fail(ro::core::ErrorCode::kIoFailure, url + " : " + why);
}

// JUGE LE STATUT D'UNE RÉPONSE, au premier octet du corps : rend la raison
// d'un refus, ou rien. Il peut resserrer la borne, et préparer ce qui recevra
// le corps.
using StatusJudge = std::function<std::string(int status, std::uint64_t& limit_bytes)>;

[[nodiscard]] std::string OnlyOk(int status, std::uint64_t& /*limit_bytes*/) {
  return status == kHttpOk ? std::string() : "le serveur répond " + std::to_string(status);
}

// CE QUE LES RAPPELS DE LIBCURL TIENNENT ET REMPLISSENT.
struct Transfer {
  CURL* handle = nullptr;
  std::uint64_t limit_bytes = 0;
  std::stop_token stop;
  const FetchProgressSink* on_progress = nullptr;
  const StatusJudge* judge = nullptr;
  std::function<bool(std::string_view)> consume;

  FetchProgress progress;
  bool judged = false;
  int status = 0;
  // Ce qui a interrompu le transfert, en clair, ou vide.
  std::string refusal;
};

// AU PREMIER OCTET DU CORPS, les en-têtes sont tous là.
void JudgeBody(Transfer& transfer) {
  transfer.judged = true;
  transfer.status = CurlStatus(transfer.handle);
  transfer.refusal = (*transfer.judge)(transfer.status, transfer.limit_bytes);
  if (!transfer.refusal.empty()) {
    return;
  }
  curl_off_t announced = -1;
  if (curl_easy_getinfo(transfer.handle, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &announced) ==
          CURLE_OK &&
      announced >= 0) {
    transfer.progress.announced_bytes = static_cast<std::uint64_t>(announced);
    if (*transfer.progress.announced_bytes > transfer.limit_bytes) {
      transfer.refusal = "le fichier annoncé dépasse la taille permise";
    }
  }
}

// 🔴 LA BORNE MORD SUR LE FLUX, avant que les octets ne s'accumulent. Rendre
// moins que ce qu'on a reçu interrompt le transfert.
std::size_t TakeBody(char* data, std::size_t size, std::size_t count, void* user) {
  auto* transfer = static_cast<Transfer*>(user);
  const std::size_t bytes = size * count;
  if (!transfer->judged) {
    JudgeBody(*transfer);
  }
  if (!transfer->refusal.empty()) {
    return 0;
  }
  if (transfer->progress.received_bytes + bytes > transfer->limit_bytes) {
    transfer->refusal = "le fichier dépasse la taille permise";
    return 0;
  }
  if (!transfer->consume(std::string_view(data, bytes))) {
    return 0;
  }
  transfer->progress.received_bytes += bytes;
  if (transfer->on_progress != nullptr && *transfer->on_progress) {
    (*transfer->on_progress)(transfer->progress);
  }
  return bytes;
}

// Appelé régulièrement pendant le transfert : c'est là que l'arrêt se voit.
int Watch(void* user, curl_off_t /*download_total*/, curl_off_t /*download_now*/,
          curl_off_t /*upload_total*/, curl_off_t /*upload_now*/) {
  const auto* transfer = static_cast<const Transfer*>(user);
  return transfer->stop.stop_requested() ? 1 : 0;
}

// Le GET entier, le corps passé à `consume` morceau par morceau.
//
// 🔴 UNE ERREUR N'EST PAS LA FIN DU CORPS : les confondre rendrait un fichier
// tronqué comme un fichier complet.
//
// `range_from` non nul demande la suite du fichier à partir de cet octet.
[[nodiscard]] ro::core::Result<void> Get(const std::string& url, std::uint64_t limit_bytes,
                                         std::stop_token stop, const FetchProgressSink& on_progress,
                                         std::function<bool(std::string_view)> consume,
                                         const std::function<std::string()>& consume_failure,
                                         const StatusJudge& judge = OnlyOk,
                                         std::uint64_t range_from = 0) {
  // 🔴 HTTPS OU RIEN, avant le premier octet.
  if (!std::string_view(url).starts_with(kSecureScheme)) {
    return Refused(url, "l'adresse doit commencer par https://");
  }
  CurlEasy call;
  if (!call) {
    return Refused(url, "le réseau est indisponible (libcurl)");
  }
  CURL* handle = call.get();
  Transfer transfer;
  transfer.handle = handle;
  transfer.limit_bytes = limit_bytes;
  transfer.stop = stop;
  transfer.on_progress = &on_progress;
  transfer.judge = &judge;
  transfer.consume = std::move(consume);

  curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
  curl_easy_setopt(handle, CURLOPT_USERAGENT, kUserAgent);
  curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "https");
  curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(handle, CURLOPT_MAXREDIRS, kMostRedirects);
  // ⚠ UNE REDIRECTION VERS DU CLAIR EST REFUSÉE.
  curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "https");
  // ⚠ AUCUN ASSOUPLISSEMENT DE LA VALIDATION DU CERTIFICAT.
  curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, kConnectTimeoutMs);
  curl_easy_setopt(handle, CURLOPT_LOW_SPEED_TIME, kStalledAfterSeconds);
  curl_easy_setopt(handle, CURLOPT_LOW_SPEED_LIMIT, kStalledBelowBytesPerSecond);
  curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, &TakeBody);
  curl_easy_setopt(handle, CURLOPT_WRITEDATA, &transfer);
  curl_easy_setopt(handle, CURLOPT_XFERINFOFUNCTION, &Watch);
  curl_easy_setopt(handle, CURLOPT_XFERINFODATA, &transfer);
  curl_easy_setopt(handle, CURLOPT_NOPROGRESS, 0L);
  if (range_from != 0) {
    curl_easy_setopt(handle, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(range_from));
  }

  const CURLcode done = curl_easy_perform(handle);
  if (stop.stop_requested()) {
    return Refused(url, "interrompu");
  }
  if (!transfer.refusal.empty()) {
    return Refused(url, transfer.refusal);
  }
  if (done == CURLE_WRITE_ERROR) {
    return Refused(url, consume_failure());
  }
  if (done != CURLE_OK) {
    return Refused(url, CurlMishap(done));
  }
  // Une réponse sans corps n'a jamais appelé le rappel du corps.
  if (!transfer.judged) {
    JudgeBody(transfer);
    if (!transfer.refusal.empty()) {
      return Refused(url, transfer.refusal);
    }
  }
  if (transfer.progress.announced_bytes.has_value() &&
      transfer.progress.received_bytes != *transfer.progress.announced_bytes) {
    return Refused(url, "la réponse est incomplète");
  }
  return {};
}

}  // namespace

ro::core::Result<std::string> HttpPatchFetcher::FetchText(const std::string& url,
                                                          std::uint64_t limit_bytes,
                                                          std::stop_token stop) {
  std::string body;
  auto read = Get(
      url, limit_bytes, stop, FetchProgressSink(),
      [&body](std::string_view piece) {
        body.append(piece);
        return true;
      },
      [] { return std::string("mémoire insuffisante"); });
  if (!read) {
    return std::unexpected(read.error());
  }
  return body;
}

ro::core::Result<void> HttpPatchFetcher::FetchToFile(const std::string& url,
                                                     const std::filesystem::path& destination,
                                                     std::uint64_t limit_bytes,
                                                     const FetchProgressSink& on_progress,
                                                     std::stop_token stop) {
  std::filesystem::path partial = destination;
  partial += kPartialSuffix;
  auto written = [&]() -> ro::core::Result<void> {
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    if (!out) {
      return Refused(url, "impossible d'écrire " + ro::core::Utf8FromPath(partial));
    }
    auto read = Get(
        url, limit_bytes, stop, on_progress,
        [&out](std::string_view piece) {
          out.write(piece.data(), static_cast<std::streamsize>(piece.size()));
          return static_cast<bool>(out);
        },
        [&partial] { return "écriture interrompue sur " + ro::core::Utf8FromPath(partial); });
    if (!read) {
      return read;
    }
    out.close();
    if (!out) {
      return Refused(url, "écriture interrompue sur " + ro::core::Utf8FromPath(partial));
    }
    return {};
  }();
  std::error_code ignored;
  if (!written) {
    std::filesystem::remove(partial, ignored);
    return written;
  }
  // ⚠ LE FICHIER N'APPARAÎT QU'ENTIER : le nom attendu ne se pose qu'une fois
  // le dernier octet reçu.
  std::error_code renamed;
  std::filesystem::rename(partial, destination, renamed);
  if (renamed) {
    std::filesystem::remove(partial, ignored);
    return Refused(url, "impossible de nommer " + ro::core::Utf8FromPath(destination) + " : " +
                            renamed.message());
  }
  return {};
}

ro::core::Result<void> HttpPatchFetcher::FetchRemainder(const std::string& url,
                                                        const std::filesystem::path& partial,
                                                        std::uint64_t total_bytes,
                                                        const FetchProgressSink& on_progress,
                                                        std::stop_token stop) {
  std::error_code absent;
  const std::uint64_t held_bytes =
      std::filesystem::exists(partial, absent) ? std::filesystem::file_size(partial, absent) : 0;
  if (absent) {
    return Refused(url, "taille illisible : " + ro::core::Utf8FromPath(partial));
  }
  if (held_bytes > total_bytes) {
    return Refused(url, ro::core::Utf8FromPath(partial) + " dépasse la taille attendue");
  }
  if (held_bytes == total_bytes) {
    return {};
  }
  // Le fichier ne s'ouvre qu'une fois le statut connu : une réponse entière le
  // réécrit depuis le début, une suite le prolonge.
  std::ofstream out;
  // 🔴 LA SUITE OU LE TOUT, ET RIEN D'AUTRE : une suite doit annoncer
  // exactement ce qui manque, sans quoi elle ne commence pas là où l'on
  // s'est arrêté.
  const StatusJudge judge = [&](int status, std::uint64_t& limit_bytes) -> std::string {
    const bool continues = status == kHttpPartialContent;
    if (!continues && status != kHttpOk) {
      return "le serveur répond " + std::to_string(status);
    }
    limit_bytes = continues ? total_bytes - held_bytes : total_bytes;
    out.open(partial, std::ios::binary | (continues ? std::ios::app : std::ios::trunc));
    if (!out) {
      return "impossible d'écrire " + ro::core::Utf8FromPath(partial);
    }
    return {};
  };
  auto read = Get(
      url, total_bytes, stop, on_progress,
      [&out](std::string_view piece) {
        out.write(piece.data(), static_cast<std::streamsize>(piece.size()));
        return static_cast<bool>(out);
      },
      [&partial] { return "écriture interrompue sur " + ro::core::Utf8FromPath(partial); }, judge,
      held_bytes);
  if (!read) {
    return read;
  }
  out.close();
  if (!out) {
    return Refused(url, "écriture interrompue sur " + ro::core::Utf8FromPath(partial));
  }
  if (std::filesystem::file_size(partial, absent) != total_bytes || absent) {
    return Refused(url, "la réponse est incomplète");
  }
  return {};
}

}  // namespace moonclient::patcher
