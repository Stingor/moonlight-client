#include "capture/mp4_writer.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// `windows.h` d'abord : les en-têtes qui suivent en dépendent.
#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif

namespace moonclient {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;

constexpr std::size_t kRgbaBytes = 4;

[[nodiscard]] std::uint8_t Luma(int red, int green, int blue) {
  return static_cast<std::uint8_t>(16 + ((47 * red + 157 * green + 16 * blue + 128) >> 8));
}

}  // namespace

void WriteNv12(const ro::formats::Image& image, int width, int height,
               std::span<std::uint8_t> into) {
  const std::size_t pitch = static_cast<std::size_t>(image.width) * kRgbaBytes;
  const auto columns = static_cast<std::size_t>(width);
  const auto rows = static_cast<std::size_t>(height);
  std::uint8_t* chroma = into.data() + columns * rows;
  for (std::size_t y = 0; y + 1 < rows; y += 2) {
    const std::uint8_t* upper = image.pixels.data() + y * pitch;
    const std::uint8_t* lower = upper + pitch;
    std::uint8_t* upper_luma = into.data() + y * columns;
    std::uint8_t* lower_luma = upper_luma + columns;
    for (std::size_t x = 0; x + 1 < columns; x += 2) {
      const std::size_t left = x * kRgbaBytes;
      const std::size_t right = left + kRgbaBytes;
      upper_luma[x] = Luma(upper[left], upper[left + 1], upper[left + 2]);
      upper_luma[x + 1] = Luma(upper[right], upper[right + 1], upper[right + 2]);
      lower_luma[x] = Luma(lower[left], lower[left + 1], lower[left + 2]);
      lower_luma[x + 1] = Luma(lower[right], lower[right + 1], lower[right + 2]);
      // La couleur est la moyenne du carré de quatre pixels.
      const auto mean = [&](std::size_t channel) {
        return (upper[left + channel] + upper[right + channel] + lower[left + channel] +
                lower[right + channel] + 2) /
               4;
      };
      const int red = mean(0);
      const int green = mean(1);
      const int blue = mean(2);
      *chroma++ =
          static_cast<std::uint8_t>(128 + ((-26 * red - 86 * green + 112 * blue + 128) >> 8));
      *chroma++ =
          static_cast<std::uint8_t>(128 + ((112 * red - 102 * green - 10 * blue + 128) >> 8));
    }
  }
}

#if defined(_WIN32)

namespace {

using Microsoft::WRL::ComPtr;

// L'unité de temps de l'encodeur : cent nanosecondes.
constexpr LONGLONG kTicksPerMs = 10000;
constexpr LONGLONG kTicksPerSecond = 1000 * kTicksPerMs;

// Une image clé toutes les quatre secondes : de quoi avancer dans la vidéo sans
// la payer trop souvent.
constexpr UINT32 kKeyFrameSeconds = 4;

// CE QUE L'INDEX FINAL PÈSE PAR IMAGE, par excès : sa taille, sa durée, son
// décalage d'affichage et sa place dans le fichier. Et ce qu'il pèse à vide.
constexpr std::size_t kIndexBytesPerFrame = 40;
constexpr std::size_t kIndexBaseBytes = 16 * 1024;
// Ce qu'une image clé pèse, en images MOYENNES, tant qu'on n'en a pas vu ; et la
// part du plafond laissée libre pour une image plus lourde que toutes les autres.
constexpr std::size_t kFirstFrameWeight = 10;
constexpr std::size_t kReserveDivisor = 100;
// Le son : deux voies de seize bits, et ce qu'une seconde en compte au plus dans
// l'encodeur.
constexpr UINT32 kSoundChannels = 2;
constexpr UINT32 kSoundBits = 16;
constexpr UINT32 kSoundFrameBytes = kSoundChannels * kSoundBits / 8U;
constexpr std::size_t kSoundSecondsInFlight = 1;

// LES FONCTIONS DU SYSTÈME, cherchées à l'exécution.
//
// 🔴 JAMAIS PAR L'ÉDITEUR DE LIENS : une édition de Windows sans ces
// bibliothèques refuserait alors de LANCER le client, pour un format de capture
// que le joueur n'emploie peut-être jamais.
struct MediaFoundation {
  decltype(&MFStartup) startup = nullptr;
  decltype(&MFShutdown) shutdown = nullptr;
  decltype(&MFCreateMediaType) create_media_type = nullptr;
  decltype(&MFCreateAttributes) create_attributes = nullptr;
  decltype(&MFCreateSample) create_sample = nullptr;
  decltype(&MFCreateMemoryBuffer) create_memory_buffer = nullptr;
  decltype(&MFCreateFile) create_file = nullptr;
  decltype(&MFCreateSinkWriterFromURL) create_sink_writer = nullptr;

  [[nodiscard]] bool complete() const noexcept {
    return startup != nullptr && shutdown != nullptr && create_media_type != nullptr &&
           create_attributes != nullptr && create_sample != nullptr &&
           create_memory_buffer != nullptr && create_file != nullptr &&
           create_sink_writer != nullptr;
  }
};

template <typename Function>
void Find(HMODULE module, const char* name, Function* into) {
  if (module != nullptr) {
    *into = reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name)));
  }
}

[[nodiscard]] MediaFoundation LoadMediaFoundation() {
  // ⚠ JAMAIS DÉCHARGÉES : leurs fils de travail survivent à la dernière vidéo.
  const HMODULE platform = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  const HMODULE writer = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  MediaFoundation found;
  Find(platform, "MFStartup", &found.startup);
  Find(platform, "MFShutdown", &found.shutdown);
  Find(platform, "MFCreateMediaType", &found.create_media_type);
  Find(platform, "MFCreateAttributes", &found.create_attributes);
  Find(platform, "MFCreateSample", &found.create_sample);
  Find(platform, "MFCreateMemoryBuffer", &found.create_memory_buffer);
  Find(platform, "MFCreateFile", &found.create_file);
  Find(writer, "MFCreateSinkWriterFromURL", &found.create_sink_writer);
  return found;
}

[[nodiscard]] const MediaFoundation& System() {
  // Un fait de la machine, qui ne change pas tant que le client tourne.
  static const MediaFoundation found = LoadMediaFoundation();
  return found;
}

[[nodiscard]] std::unexpected<ro::core::Error> Refused(const char* what, HRESULT code) {
  return Fail(ErrorCode::kIoFailure, std::string(what) + " (code " +
                                         std::to_string(static_cast<unsigned long>(code)) + ")");
}

// Ce que les deux types, l'entrée et la sortie, disent de l'image.
[[nodiscard]] HRESULT DescribeFrames(IMFMediaType* type, const Mp4Plan& plan) {
  HRESULT done = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  if (SUCCEEDED(done)) {
    done = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, static_cast<UINT32>(plan.width),
                              static_cast<UINT32>(plan.height));
  }
  if (SUCCEEDED(done)) {
    done =
        MFSetAttributeRatio(type, MF_MT_FRAME_RATE, static_cast<UINT32>(plan.frames_per_second), 1);
  }
  if (SUCCEEDED(done)) {
    done = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
  }
  if (SUCCEEDED(done)) {
    done = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  }
  // LA COULEUR EST NOMMÉE : sans cela un lecteur la devine à la taille de
  // l'image, et une petite zone se relirait avec d'autres teintes qu'une grande.
  if (SUCCEEDED(done)) {
    done = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
  }
  if (SUCCEEDED(done)) {
    done = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
  }
  if (SUCCEEDED(done)) {
    done = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
  }
  if (SUCCEEDED(done)) {
    done = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
  }
  return done;
}

}  // namespace

struct Mp4Writer::Session {
  Mp4Plan plan;
  bool com_ready = false;
  bool system_ready = false;
  // LE FICHIER EN COURS, dans le dossier temporaire, effacé avec la séance. ⚠ PAS
  // UN TAMPON EN MÉMOIRE : l'écriture MP4 refuse de démarrer dessus.
  std::filesystem::path path;
  ComPtr<IMFByteStream> bytes;
  ComPtr<IMFSinkWriter> writer;
  DWORD track = 0;
  DWORD sound_track = 0;
  std::uint64_t sound_frames = 0;
  std::optional<std::uint32_t> first_ms;
  LONGLONG last_ticks = -1;
  std::size_t frames = 0;
  std::size_t spent = 0;
  // Les octets encodés au dernier compte, et l'image la plus lourde jusqu'ici.
  std::size_t encoded = 0;
  std::size_t heaviest_frame = 0;

  Session() = default;
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  Session(Session&&) = delete;
  Session& operator=(Session&&) = delete;

  ~Session() {
    // 🔴 LES OBJETS AVANT LE SYSTÈME QUI LES PORTE : rendus après, ils
    // appelleraient une bibliothèque déjà arrêtée.
    writer.Reset();
    bytes.Reset();
    if (!path.empty()) {
      std::error_code ignored;
      std::filesystem::remove(path, ignored);
    }
    if (system_ready) {
      static_cast<void>(System().shutdown());
    }
    if (com_ready) {
      CoUninitialize();
    }
  }

  [[nodiscard]] HRESULT DescribeOutput() {
    ComPtr<IMFMediaType> type;
    HRESULT done = System().create_media_type(&type);
    if (SUCCEEDED(done)) {
      done = DescribeFrames(type.Get(), plan);
    }
    if (SUCCEEDED(done)) {
      done = type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    }
    if (SUCCEEDED(done)) {
      done = type->SetUINT32(MF_MT_AVG_BITRATE, plan.bits_per_second);
    }
    if (SUCCEEDED(done)) {
      done = type->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    }
    if (SUCCEEDED(done)) {
      done = type->SetUINT32(MF_MT_MAX_KEYFRAME_SPACING,
                             static_cast<UINT32>(plan.frames_per_second) * kKeyFrameSeconds);
    }
    return SUCCEEDED(done) ? writer->AddStream(type.Get(), &track) : done;
  }

  [[nodiscard]] HRESULT DescribeInput() {
    ComPtr<IMFMediaType> type;
    HRESULT done = System().create_media_type(&type);
    if (SUCCEEDED(done)) {
      done = DescribeFrames(type.Get(), plan);
    }
    if (SUCCEEDED(done)) {
      done = type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    }
    if (SUCCEEDED(done)) {
      done = type->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(plan.width));
    }
    // L'ENCODEUR REND CHAQUE IMAGE AUSSITÔT, au lieu d'en garder une vingtaine
    // d'avance : ce qu'il tient encore est ce que le plafond ne peut pas compter.
    ComPtr<IMFAttributes> manner;
    if (SUCCEEDED(done)) {
      done = System().create_attributes(&manner, 1);
    }
    if (SUCCEEDED(done)) {
      done = manner->SetUINT32(CODECAPI_AVLowLatencyMode, TRUE);
    }
    return SUCCEEDED(done) ? writer->SetInputMediaType(track, type.Get(), manner.Get()) : done;
  }

  [[nodiscard]] HRESULT DescribeSound() {
    const auto rate = static_cast<UINT32>(plan.sound_rate_hz);
    const auto describe = [&](IMFMediaType* type, const GUID& subtype) {
      HRESULT done = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      if (SUCCEEDED(done)) {
        done = type->SetGUID(MF_MT_SUBTYPE, subtype);
      }
      if (SUCCEEDED(done)) {
        done = type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, kSoundBits);
      }
      if (SUCCEEDED(done)) {
        done = type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
      }
      if (SUCCEEDED(done)) {
        done = type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kSoundChannels);
      }
      return done;
    };
    ComPtr<IMFMediaType> output;
    HRESULT done = System().create_media_type(&output);
    if (SUCCEEDED(done)) {
      done = describe(output.Get(), MFAudioFormat_AAC);
    }
    if (SUCCEEDED(done)) {
      done = output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, plan.sound_bits_per_second / 8U);
    }
    if (SUCCEEDED(done)) {
      done = writer->AddStream(output.Get(), &sound_track);
    }
    ComPtr<IMFMediaType> input;
    if (SUCCEEDED(done)) {
      done = System().create_media_type(&input);
    }
    if (SUCCEEDED(done)) {
      done = describe(input.Get(), MFAudioFormat_PCM);
    }
    if (SUCCEEDED(done)) {
      done = input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, kSoundFrameBytes);
    }
    if (SUCCEEDED(done)) {
      done = input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * kSoundFrameBytes);
    }
    return SUCCEEDED(done) ? writer->SetInputMediaType(sound_track, input.Get(), nullptr) : done;
  }

  // Ce que la piste `which` a déjà écrit, et ce qu'elle tient encore.
  void Tally(DWORD which, std::size_t& written, std::size_t& pending) const {
    MF_SINK_WRITER_STATISTICS so_far = {};
    so_far.cb = sizeof(so_far);
    if (FAILED(writer->GetStatistics(which, &so_far))) {
      return;
    }
    written += static_cast<std::size_t>(so_far.qwByteCountProcessed);
    if (so_far.qwNumSamplesReceived > so_far.qwNumSamplesProcessed) {
      pending +=
          static_cast<std::size_t>(so_far.qwNumSamplesReceived - so_far.qwNumSamplesProcessed);
    }
  }

  // ESTIMÉ PAR EXCÈS : ce qui est déjà écrit, ce que l'encodeur tient encore, et
  // l'index de toutes les images.
  void Recount() {
    std::size_t video_written = 0;
    std::size_t pending = 0;
    Tally(track, video_written, pending);
    std::size_t sound_written = 0;
    std::size_t sound_pending = 0;
    if (plan.sound_rate_hz > 0) {
      Tally(sound_track, sound_written, sound_pending);
    }
    heaviest_frame = std::max(heaviest_frame, video_written - std::min(video_written, encoded));
    encoded = video_written;
    // Une image de plus que les attendues : celle qu'on s'apprête à accepter. Le
    // son en attente, lui, ne dépasse pas une fraction de seconde.
    spent = video_written + sound_written + (pending + 1) * heaviest_frame +
            (plan.sound_bits_per_second / 8U) * kSoundSecondsInFlight + kIndexBaseBytes +
            frames * kIndexBytesPerFrame;
  }
};

bool VideoCaptureSupported() { return System().complete(); }

ro::core::Result<Mp4Writer> Mp4Writer::Open(const Mp4Plan& plan) {
  if (plan.width < 2 || plan.height < 2 || plan.width % 2 != 0 || plan.height % 2 != 0 ||
      plan.frames_per_second <= 0 || plan.bits_per_second == 0) {
    return Fail(ErrorCode::kInvalidArgument, "taille ou cadence de vidéo impossible");
  }
  if (!VideoCaptureSupported()) {
    return Fail(ErrorCode::kNotFound, "ce Windows n'a pas Media Foundation");
  }
  auto session = std::make_unique<Session>();
  session->plan = plan;
  // Avant la première image rendue, on la suppose lourde : c'est une image clé.
  session->heaviest_frame = plan.bits_per_second / 8U /
                            static_cast<std::size_t>(plan.frames_per_second) * kFirstFrameWeight;
  session->com_ready = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
  HRESULT done = System().startup(MF_VERSION, MFSTARTUP_LITE);
  if (FAILED(done)) {
    return Refused("démarrage de Media Foundation", done);
  }
  session->system_ready = true;

  std::error_code no_temp;
  const std::filesystem::path folder = std::filesystem::temp_directory_path(no_temp);
  if (no_temp) {
    return Fail(ErrorCode::kIoFailure, "dossier temporaire introuvable");
  }
  // ⚠ LE PRÉFIXE ET L'EXTENSION DES PORTEURS DU PRESSE-PAPIER : leur ménage
  // emporte aussi le fichier qu'un arrêt brutal du client aurait laissé.
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  session->path = folder / ("moonclient_take_" + std::to_string(stamp) + ".mp4");
  done = System().create_file(MF_ACCESSMODE_READWRITE, MF_OPENMODE_DELETE_IF_EXIST,
                              MF_FILEFLAGS_NONE, session->path.c_str(), &session->bytes);
  ComPtr<IMFAttributes> container;
  if (SUCCEEDED(done)) {
    done = System().create_attributes(&container, 1);
  }
  if (SUCCEEDED(done)) {
    done = container->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
  }
  if (SUCCEEDED(done)) {
    done = System().create_sink_writer(nullptr, session->bytes.Get(), container.Get(),
                                       &session->writer);
  }
  if (FAILED(done)) {
    return Refused("ouverture du fichier MP4", done);
  }
  if (done = session->DescribeOutput(); FAILED(done)) {
    return Refused("encodeur H.264", done);
  }
  done = session->DescribeInput();
  if (done == MF_E_TOPO_CODEC_NOT_FOUND) {
    return Fail(ErrorCode::kNotFound, "ce Windows n'a pas d'encodeur H.264");
  }
  if (FAILED(done)) {
    return Refused("format des images données à l'encodeur", done);
  }
  if (plan.sound_rate_hz > 0) {
    done = session->DescribeSound();
    if (done == MF_E_TOPO_CODEC_NOT_FOUND) {
      return Fail(ErrorCode::kNotFound, "ce Windows n'a pas d'encodeur AAC");
    }
    if (FAILED(done)) {
      return Refused("encodeur AAC", done);
    }
  }
  if (done = session->writer->BeginWriting(); FAILED(done)) {
    return Refused("départ de l'encodage", done);
  }
  return Mp4Writer(std::move(session));
}

ro::core::Result<bool> Mp4Writer::Add(const ro::formats::Image& image, std::uint32_t at_ms) {
  const Mp4Plan& plan = session_->plan;
  if (image.width < plan.width || image.height < plan.height) {
    return Fail(ErrorCode::kInvalidArgument, "image plus petite que la vidéo");
  }
  if (!session_->first_ms.has_value()) {
    session_->first_ms = at_ms;
  }
  // ⚠ LES HEURES MONTENT TOUJOURS : deux images datées de la même milliseconde
  // feraient refuser la seconde.
  const LONGLONG ticks = std::max(static_cast<LONGLONG>(at_ms - *session_->first_ms) * kTicksPerMs,
                                  session_->last_ticks + 1);
  const std::size_t size = Nv12Bytes(plan.width, plan.height);

  ComPtr<IMFMediaBuffer> buffer;
  HRESULT done = System().create_memory_buffer(static_cast<DWORD>(size), &buffer);
  BYTE* into = nullptr;
  if (SUCCEEDED(done)) {
    done = buffer->Lock(&into, nullptr, nullptr);
  }
  if (SUCCEEDED(done)) {
    WriteNv12(image, plan.width, plan.height, {into, size});
    static_cast<void>(buffer->Unlock());
    done = buffer->SetCurrentLength(static_cast<DWORD>(size));
  }
  ComPtr<IMFSample> sample;
  if (SUCCEEDED(done)) {
    done = System().create_sample(&sample);
  }
  if (SUCCEEDED(done)) {
    done = sample->AddBuffer(buffer.Get());
  }
  if (SUCCEEDED(done)) {
    done = sample->SetSampleTime(ticks);
  }
  if (SUCCEEDED(done)) {
    done = sample->SetSampleDuration(kTicksPerSecond / plan.frames_per_second);
  }
  if (SUCCEEDED(done)) {
    done = session_->writer->WriteSample(session_->track, sample.Get());
  }
  if (FAILED(done)) {
    return Refused("encodage d'une image", done);
  }
  session_->last_ticks = ticks;
  ++session_->frames;
  session_->Recount();
  return session_->spent < plan.largest_bytes - plan.largest_bytes / kReserveDivisor;
}

std::size_t Mp4Writer::spent_bytes() const noexcept { return session_->spent; }

ro::core::Result<void> Mp4Writer::AddSound(std::span<const std::int16_t> stereo) {
  const Mp4Plan& plan = session_->plan;
  if (plan.sound_rate_hz <= 0) {
    return Fail(ErrorCode::kInvalidArgument, "vidéo sans piste de son");
  }
  const std::size_t frame_count = stereo.size() / kSoundChannels;
  if (frame_count == 0) {
    return {};
  }
  const auto bytes = static_cast<DWORD>(frame_count * kSoundFrameBytes);
  ComPtr<IMFMediaBuffer> buffer;
  HRESULT done = System().create_memory_buffer(bytes, &buffer);
  BYTE* into = nullptr;
  if (SUCCEEDED(done)) {
    done = buffer->Lock(&into, nullptr, nullptr);
  }
  if (SUCCEEDED(done)) {
    std::memcpy(into, stereo.data(), bytes);
    static_cast<void>(buffer->Unlock());
    done = buffer->SetCurrentLength(bytes);
  }
  ComPtr<IMFSample> sample;
  if (SUCCEEDED(done)) {
    done = System().create_sample(&sample);
  }
  if (SUCCEEDED(done)) {
    done = sample->AddBuffer(buffer.Get());
  }
  const auto rate = static_cast<std::uint64_t>(plan.sound_rate_hz);
  const auto ticks_at = [rate](std::uint64_t frame) {
    return static_cast<LONGLONG>(frame * static_cast<std::uint64_t>(kTicksPerSecond) / rate);
  };
  const std::uint64_t first = session_->sound_frames;
  if (SUCCEEDED(done)) {
    done = sample->SetSampleTime(ticks_at(first));
  }
  if (SUCCEEDED(done)) {
    done = sample->SetSampleDuration(ticks_at(first + frame_count) - ticks_at(first));
  }
  if (SUCCEEDED(done)) {
    done = session_->writer->WriteSample(session_->sound_track, sample.Get());
  }
  if (FAILED(done)) {
    return Refused("encodage du son", done);
  }
  session_->sound_frames += frame_count;
  session_->Recount();
  return {};
}

std::uint64_t Mp4Writer::sound_ms() const noexcept {
  const auto rate = static_cast<std::uint64_t>(std::max(1, session_->plan.sound_rate_hz));
  return session_->sound_frames * 1000U / rate;
}

std::uint64_t Mp4Writer::video_ms() const noexcept {
  return session_->last_ticks < 0 ? 0U
                                  : static_cast<std::uint64_t>(session_->last_ticks / kTicksPerMs);
}

ro::core::Result<std::vector<std::uint8_t>> Mp4Writer::Finish() {
  if (session_->frames == 0) {
    return Fail(ErrorCode::kInvalidArgument, "vidéo sans image");
  }
  if (const HRESULT done = session_->writer->Finalize(); FAILED(done)) {
    return Refused("fermeture du fichier MP4", done);
  }
  // Fermer la vidéo a fermé son fichier : il se relit par son chemin.
  session_->writer.Reset();
  session_->bytes.Reset();
  std::error_code unread;
  const std::uintmax_t size = std::filesystem::file_size(session_->path, unread);
  if (unread || size == 0) {
    return Fail(ErrorCode::kIoFailure, "fichier MP4 vide ou introuvable");
  }
  std::vector<std::uint8_t> file(static_cast<std::size_t>(size));
  std::ifstream from(session_->path, std::ios::binary);
  from.read(reinterpret_cast<char*>(file.data()), static_cast<std::streamsize>(file.size()));
  if (!from) {
    return Fail(ErrorCode::kUnexpectedEnd, "fichier MP4 tronqué à la relecture");
  }
  return file;
}

#else

struct Mp4Writer::Session {};

bool VideoCaptureSupported() { return false; }

ro::core::Result<Mp4Writer> Mp4Writer::Open(const Mp4Plan& /*plan*/) {
  return Fail(ErrorCode::kNotFound, "aucun encodeur vidéo sur ce système");
}
ro::core::Result<bool> Mp4Writer::Add(const ro::formats::Image& /*image*/,
                                      std::uint32_t /*at_ms*/) {
  return Fail(ErrorCode::kNotFound, "aucun encodeur vidéo sur ce système");
}
std::size_t Mp4Writer::spent_bytes() const noexcept { return 0; }
ro::core::Result<void> Mp4Writer::AddSound(std::span<const std::int16_t> /*stereo*/) {
  return Fail(ErrorCode::kNotFound, "aucun encodeur vidéo sur ce système");
}
std::uint64_t Mp4Writer::sound_ms() const noexcept { return 0; }
std::uint64_t Mp4Writer::video_ms() const noexcept { return 0; }
ro::core::Result<std::vector<std::uint8_t>> Mp4Writer::Finish() {
  return Fail(ErrorCode::kNotFound, "aucun encodeur vidéo sur ce système");
}

#endif

Mp4Writer::Mp4Writer(std::unique_ptr<Session> session) : session_(std::move(session)) {}
Mp4Writer::Mp4Writer(Mp4Writer&&) noexcept = default;
Mp4Writer& Mp4Writer::operator=(Mp4Writer&&) noexcept = default;
Mp4Writer::~Mp4Writer() = default;

}  // namespace moonclient
