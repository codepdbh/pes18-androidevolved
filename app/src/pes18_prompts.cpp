// PES18-NX (2026-12-26): see pes18_prompts.h.
//
// WHERE THE PICTURES ARE (all in dt11_x36.cpk):
//   - common/menu/font/ext_fnt.bin: a font of 102 small pictures (U+E000 ...), 8 bits of its own palette. Every button inside a text comes
//     from it, in every language;
//   - common/menu/mode/keyConfig.bin: Command Configuration's drawing of the controller, one picture with the eight boxes the game
//     writes into;
//   - common/menu/general/sideSelectX36.bin: Select Sides' small controller, its shade and its outline.
// (The set pieces' help cards, game2dPlayGuide_*, are photographs without buttons.)
//
// HOW: nothing on the card changes and nothing of the game's art is in the port. The game's file is unpacked in memory, our pictures
// (pes18_prompt_art.inc, tools/pes18_prompt_art.py) go over the old ones, and the read filter hands out the result. It is packed as plain
// deflate blocks, so it is larger: the font and Select Sides move to the place of the pictures the Xbox 360 version has but never reads (the
// PlayStation, Windows and Xbox One controllers), and the archive's table of contents says so to the game. A file that is not the one
// known (its size and CRC) is left as it is.
#include "renut_pch.h"

#include "pes18_prompts.h"

#include <rex/cvar.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/read_filter.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <rex/hook.h>
#include <rex/memory.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

extern "C" int stbi_zlib_decode_buffer(char* out, int out_size, const char* in, int in_size);  // the SDK's stb_image

REXCVAR_DEFINE_BOOL(pes18_switch_prompts, true, "PES18/Input",
                    "The Switch's buttons and controller in the game's texts and pictures. false: the Xbox 360's")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pes18_prompt_style, "", "PES18/Input",
                      "The button pictures: \"switch\" (the Switch's own look) or \"game\" (the game's look, with the Switch's names). Empty: asked at "
                      "the first start on the console (switch elsewhere). Read when the game loads its button font");

extern "C" {
REX_EXTERN(__imp__sub_825B62A8);
REX_EXTERN(__imp__sub_825B6348);
}

namespace pes18 {
namespace {

struct FontPicture {
  uint16_t code;
  uint8_t w, h;
  uint32_t at, pixels;
};
struct FontColour {
  uint8_t index;
  uint8_t rgba[4];
};
#include "pes18_prompt_art.inc"

uint32_t Crc(const std::vector<uint8_t>& b) {
  uint32_t c = ~0u;
  for (const uint8_t x : b) {
    c ^= x;
    for (int k = 0; k < 8; ++k) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}
uint32_t Be(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t Le(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }
void PutBe(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
void PutLe(uint8_t* p, uint32_t v) { p[3] = uint8_t(v >> 24), p[2] = uint8_t(v >> 16), p[1] = uint8_t(v >> 8), p[0] = uint8_t(v); }

// The game's packed file: 3 bytes, "WESYS", the packed and the whole size (little-endian), zlib's stream.
std::vector<uint8_t> Unpack(const std::vector<uint8_t>& b) {
  if (b.size() < 24 || std::memcmp(b.data() + 3, "WESYS", 5) != 0 || Le(&b[12]) > (4u << 20))
    return {};
  std::vector<uint8_t> out(Le(&b[12]));
  const int n = stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data()), int(out.size()), reinterpret_cast<const char*>(&b[16]), int(b.size() - 16));
  return n == int(out.size()) ? out : std::vector<uint8_t>{};
}
std::vector<uint8_t> Pack(const std::vector<uint8_t>& raw, const uint8_t* old_head) {
  std::vector<uint8_t> out(old_head, old_head + 16);
  out.push_back(0x78), out.push_back(0x01);
  uint32_t a = 1, b = 0;
  for (const uint8_t x : raw) a = (a + x) % 65521, b = (b + a) % 65521;
  for (size_t i = 0; i < raw.size();) {
    const size_t n = std::min<size_t>(raw.size() - i, 65535);
    const uint8_t head[5] = {uint8_t(i + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)};
    out.insert(out.end(), head, head + 5);
    out.insert(out.end(), raw.begin() + ptrdiff_t(i), raw.begin() + ptrdiff_t(i + n));
    i += n;
  }
  out.resize(out.size() + 4);
  PutBe(&out[out.size() - 4], b << 16 | a);
  PutLe(&out[8], uint32_t(out.size() - 16)), PutLe(&out[12], uint32_t(raw.size()));
  return out;
}

// ---- the archive (CRI CPK) ----
struct Cell {  // a number of a row of the table of contents
  size_t at = 0;
  int size = 0;
};
struct Row {
  std::string name;
  uint64_t offset = 0;
  uint32_t size = 0;
  Cell offset_cell, size_cell, extract_cell;
};
struct Table {
  std::vector<uint8_t> bytes, mask;  // clear, and what the file has over them
  std::vector<Row> rows;             // the wanted ones
};
uint64_t Number(const std::vector<uint8_t>& b, Cell c) {
  uint64_t v = 0;
  for (int i = 0; i < c.size && c.at + size_t(i) < b.size(); ++i) v = v << 8 | b[c.at + size_t(i)];
  return v;
}

template <class Want>
bool ParseTable(std::vector<uint8_t> bytes, Table& t, Want want) {
  t.mask.assign(bytes.size(), 0);
  if (bytes.size() < 40) return false;
  if (std::memcmp(bytes.data(), "@UTF", 4) != 0) {
    uint32_t m = 0x655F;
    for (size_t i = 0; i < bytes.size(); ++i, m = m * 0x4115 & 0xFFFF) t.mask[i] = uint8_t(m), bytes[i] ^= uint8_t(m);
  }
  if (std::memcmp(bytes.data(), "@UTF", 4) != 0) return false;
  t.bytes = std::move(bytes);
  const std::vector<uint8_t>& b = t.bytes;
  const auto u16 = [&](size_t at) { return size_t(Number(b, {at, 2})); };
  const auto u32 = [&](size_t at) { return size_t(Number(b, {at, 4})); };
  const size_t rows_at = 8 + u16(10), text = 8 + u32(12), columns = u16(24), row_size = u16(26), rows = u32(28);
  if (rows_at + rows * row_size > b.size() || text >= b.size()) return false;
  const auto string = [&](size_t o) {
    std::string s;
    for (size_t p = text + o; p < b.size() && b[p]; ++p) s += char(b[p]);
    return s;
  };
  constexpr int kSizes[16] = {1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 4, 8, 0, 0, 0, 0};
  int name = -1, offset = -1, size = -1, extract = -1, o_n = 0, s_n = 0, e_n = 0, in_row = 0;
  size_t p = 32;
  for (size_t i = 0; i < columns && p + 5 <= b.size(); ++i) {
    const uint8_t f = b[p];
    const std::string n = string(u32(p + 1));
    const int w = kSizes[f & 15];
    p += 5;
    if ((f & 0xF0) == 0x30) p += size_t(w);
    if ((f & 0xF0) != 0x50) continue;
    if (n == "FileName") name = in_row;
    if (n == "FileOffset") offset = in_row, o_n = w;
    if (n == "FileSize") size = in_row, s_n = w;
    if (n == "ExtractSize") extract = in_row, e_n = w;
    in_row += w;
  }
  if (name < 0 || offset < 0 || size < 0) return false;
  for (size_t i = 0; i < rows; ++i) {
    const size_t at = rows_at + i * row_size;
    Row r{string(u32(at + size_t(name)))};
    if (!want(r.name)) continue;
    r.offset_cell = {at + size_t(offset), o_n}, r.size_cell = {at + size_t(size), s_n};
    if (extract >= 0) r.extract_cell = {at + size_t(extract), e_n};
    r.offset = Number(b, r.offset_cell), r.size = uint32_t(Number(b, r.size_cell));
    t.rows.push_back(std::move(r));
  }
  return true;
}

// The one number of the archive's header a name gives (its table has one row).
uint64_t HeaderNumber(const std::vector<uint8_t>& b, const char* wanted) {
  const auto n = [&](size_t at, int size) { return size_t(Number(b, {at, size})); };
  constexpr int kSizes[16] = {1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 4, 8, 0, 0, 0, 0};
  size_t row = 8 + n(10, 2), text = 8 + n(12, 4), p = 32;
  for (size_t i = 0, c = n(24, 2); i < c && p + 5 <= b.size(); ++i) {
    const uint8_t f = b[p];
    const size_t s = text + n(p + 1, 4);
    const int w = kSizes[f & 15];
    p += 5;
    const size_t at = (f & 0xF0) == 0x30 ? p : row;
    if (s < b.size() && std::strncmp(reinterpret_cast<const char*>(&b[s]), wanted, b.size() - s) == 0) return Number(b, {at, w});
    if ((f & 0xF0) == 0x30) p += size_t(w);
    if ((f & 0xF0) == 0x50) row += size_t(w);
  }
  return 0;
}

// ---- what the filter hands out ----
struct Patch {
  uint64_t at = 0;
  std::vector<uint8_t> bytes;
};
std::vector<Patch> g_patches;       // made once
std::vector<uint8_t> g_font_file;   // the game's, unpacked, until the style is known
uint8_t g_font_head[16];
uint64_t g_font_at = 0;             // where the game reads the font now (0: untouched)
uint32_t g_font_size = 0;           // packed as we do
std::vector<uint8_t> g_font;        // made at its first read

bool ReadAt(rex::filesystem::File* f, uint64_t at, std::vector<uint8_t>& out, size_t n) {
  out.resize(n);
  size_t got = 0;
  return XSUCCEEDED(f->ReadSync(std::span<uint8_t>(out), size_t(at), &got)) && got == n;
}

// A package with its picture changed: the texture was the last thing in it.
std::vector<uint8_t> WithPicture(std::vector<uint8_t> raw, uint32_t at, const uint8_t* packed, uint32_t packed_size, uint32_t whole) {
  const uint32_t head = Le(&raw[8]), entry = head + Be(&raw[head + 0x1C]);
  raw.resize(at);
  raw.resize(at + 8);
  PutBe(&raw[at], whole), PutBe(&raw[at + 4], packed_size);
  raw.insert(raw.end(), packed, packed + packed_size);
  PutBe(&raw[entry + 4], packed_size + 8);
  while (raw.size() % 4) raw.push_back(0);
  PutLe(&raw[12], uint32_t(raw.size() - head)), PutBe(&raw[head + 12], uint32_t(raw.size() - head));
  while (raw.size() % 16) raw.push_back(0);
  return raw;
}

void Build(rex::filesystem::Entry& entry) {
  const auto from = std::chrono::steady_clock::now();
  rex::filesystem::File* f = nullptr;
  if (XFAILED(entry.Open(rex::filesystem::FileAccess::kGenericRead, &f)) || !f) {
    REXLOG_WARN("[pes18 prompts] {} could not be opened: the Xbox 360's pictures stay", entry.name());
    return;
  }
  const char* why = [&]() -> const char* {
    std::vector<uint8_t> b;
    Table header, toc;
    if (!ReadAt(f, 16, b, 2032)) return "no header";
    if (std::memcmp(b.data(), "@UTF", 4) != 0) {
      uint32_t m = 0x655F;
      for (uint8_t& x : b) x ^= uint8_t(m), m = m * 0x4115 & 0xFFFF;
    }
    const uint64_t toc_at = HeaderNumber(b, "TocOffset"), content = HeaderNumber(b, "ContentOffset"), toc_size = HeaderNumber(b, "TocSize");
    if (!toc_at || toc_size < 64 || toc_size > (4u << 20) || !ReadAt(f, toc_at + 16, b, size_t(toc_size - 16))) return "no table of contents";
    static constexpr std::array<std::string_view, 7> kNames = {"ext_fnt.bin",       "keyConfig.bin",    "sideSelectX36.bin", "sideSelectPs3.bin",
                                                             "sideSelectPs4.bin", "sideSelectWin.bin", "sideSelectX1.bin"};
    if (!ParseTable(std::move(b), toc, [](const std::string& n) { return std::find(kNames.begin(), kNames.end(), n) != kNames.end(); }))
      return "an unknown table of contents";
    if (toc.rows.size() != kNames.size()) return "not the files known";
    const uint64_t base = std::min(toc_at, content);
    std::array<Row*, 7> r{};
    for (Row& x : toc.rows) r[size_t(std::find(kNames.begin(), kNames.end(), x.name) - kNames.begin())] = &x;
    if (std::find(r.begin(), r.end(), nullptr) != r.end()) return "not the files known";
    const auto end = [](const Row& x) { return (x.offset + x.size + 2047) & ~uint64_t(2047); };
    // The unused controllers and the Xbox 360's own lie one after the other: room for two files.
    const uint64_t room = r[3]->offset;
    if (end(*r[3]) != r[4]->offset || end(*r[4]) != r[5]->offset || end(*r[5]) != r[6]->offset || end(*r[6]) != r[2]->offset)
      return "the files are not in the places known";
    const auto load = [&](const Row& x, uint32_t size, uint32_t crc, uint8_t* head) {
      std::vector<uint8_t> packed;
      if (!ReadAt(f, base + x.offset, packed, x.size) || packed.size() < 16) return std::vector<uint8_t>{};
      std::memcpy(head, packed.data(), 16);
      packed = Unpack(packed);
      if (packed.size() != size || Crc(packed) != crc) packed.clear();
      return packed;
    };
    uint8_t head[16];
    std::vector<Patch> made;
    const auto move = [&](const Row& x, uint64_t to, uint32_t size) {
      const auto cell = [&](Cell c, uint64_t v) {
        if (!c.size) return;
        Patch p{toc_at + 16 + c.at, std::vector<uint8_t>(size_t(c.size))};
        for (int i = c.size - 1; i >= 0; --i, v >>= 8) p.bytes[size_t(i)] = uint8_t(v) ^ toc.mask[c.at + size_t(i)];
        made.push_back(std::move(p));
      };
      cell(x.offset_cell, to), cell(x.size_cell, size), cell(x.extract_cell, size);
    };
    std::vector<uint8_t> config = load(*r[1], kKeyConfigSize, kKeyConfigCrc, head);
    if (config.empty()) return "another keyConfig.bin";
    config = Pack(WithPicture(std::move(config), kKeyConfigAt, kKeyConfigPacked, sizeof(kKeyConfigPacked), kKeyConfigRaw), head);
    if (r[1]->offset + config.size() > end(*r[1])) return "keyConfig.bin has no room";
    move(*r[1], r[1]->offset, uint32_t(config.size()));
    made.push_back({base + r[1]->offset, std::move(config)});
    std::vector<uint8_t> sides = load(*r[2], kSideSelectSize, kSideSelectCrc, head);
    if (sides.empty()) return "another sideSelectX36.bin";
    sides = Pack(WithPicture(std::move(sides), kSideSelectAt, kSideSelectPacked, sizeof(kSideSelectPacked), kSideSelectRaw), head);
    std::vector<uint8_t> font = load(*r[0], kFontSize, kFontCrc, g_font_head);
    if (font.empty()) return "another ext_fnt.bin";
    const uint64_t font_at = (room + sides.size() + 2047) & ~uint64_t(2047);
    const uint32_t font_size = uint32_t(Pack(font, g_font_head).size());
    if (font_at + font_size > end(*r[2])) return "no room for the font";
    move(*r[2], room, uint32_t(sides.size()));
    made.push_back({base + room, std::move(sides)});
    move(*r[0], font_at, font_size);
    g_font_at = base + font_at, g_font_size = font_size, g_font_file = std::move(font);
    g_patches = std::move(made);
    return nullptr;
  }();
  f->Destroy();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
  if (why)
    REXLOG_WARN("[pes18 prompts] {}: {}: the Xbox 360's pictures stay", entry.name(), why);
  else
    REXLOG_INFO("[pes18 prompts] the Switch's pictures are ready ({:.0f} ms)", ms);
}

void MakeFont() {
  PromptStyleWait();
  const bool game = REXCVAR_GET(pes18_prompt_style) == "game";
  const auto put = [](const auto& pictures, const auto& colours, const uint8_t* pixels) {
    for (const FontPicture& p : pictures) std::memcpy(&g_font_file[p.at], pixels + p.pixels, size_t(p.w) * p.h);
    for (const FontColour& c : colours) std::memcpy(&g_font_file[kFontPalette + 4u * c.index], c.rgba, 4);
  };
  if (game)
    put(kFontGame, kFontGameColours, kFontGamePixels);
  else
    put(kFontSwitch, kFontSwitchColours, kFontSwitchPixels);
  g_font = Pack(g_font_file, g_font_head);
  g_font_file = {};
  REXLOG_INFO("[pes18 prompts] the button font: {}", game ? "the game's look, the Switch's names" : "the Switch's look");
}

void Over(uint64_t offset, std::span<uint8_t> data, uint64_t at, const std::vector<uint8_t>& bytes) {
  const uint64_t a = std::max(offset, at), b = std::min(offset + data.size(), at + bytes.size());
  if (a < b)
    std::memcpy(data.data() + (a - offset), bytes.data() + (a - at), size_t(b - a));
}

void Filter(rex::filesystem::Entry& entry, uint64_t offset, std::span<uint8_t> data) {
  const std::string& name = entry.name();
  constexpr std::string_view kArchive = "dt11_x36.cpk";
  if (name.size() != kArchive.size() || !std::equal(name.begin(), name.end(), kArchive.begin(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? char(a + 32) : a) == b; }))
    return;
  static std::once_flag once, font;
  std::call_once(once, [&] { Build(entry); });
  for (const Patch& p : g_patches) Over(offset, data, p.at, p.bytes);
  if (g_font_at && offset < g_font_at + g_font_size && offset + data.size() > g_font_at) {
    std::call_once(font, MakeFont);
    Over(offset, data, g_font_at, g_font);
  }
}

std::mutex g_style_mutex;
std::condition_variable g_style_cv;
}  // namespace

bool PromptStylePending() {
#if REX_PLATFORM_SWITCH
  std::lock_guard lock(g_style_mutex);
  return REXCVAR_GET(pes18_switch_prompts) && REXCVAR_GET(pes18_prompt_style).empty();
#else
  return false;
#endif
}

void PromptStyleChosen(const char* style) {
  {
    std::lock_guard lock(g_style_mutex);
    rex::cvar::SetFlagByName("pes18_prompt_style", style);
  }
  g_style_cv.notify_all();
  REXLOG_INFO("[pes18 prompts] chosen at the first start: {}", style);
}

void PromptStyleWait() {
#if REX_PLATFORM_SWITCH
  std::unique_lock lock(g_style_mutex);
  if (!REXCVAR_GET(pes18_switch_prompts) || !REXCVAR_GET(pes18_prompt_style).empty())
    return;
  REXLOG_INFO("[pes18 prompts] the game waits for the choice of the button pictures");
  g_style_cv.wait(lock, [] { return !REXCVAR_GET(pes18_prompt_style).empty(); });
#endif
}

void PromptsInstall() {
  if (REXCVAR_GET(pes18_switch_prompts))
    rex::filesystem::SetReadFilter(Filter);
}

void PromptsMatchByPlace(uint8_t* base, bool by_place) {
  // The game's commands (sub_82D88DC0, sub_82D89140) go from Command Configuration's button (0 X, 1 A, 2 B, 3 Y, then the shoulders) to a row
  // of the button pictures (2 Y, 3 B, 4 A, 5 X). Turned, the picture is the Switch button in that place. The menus' prompts do not use it.
  constexpr uint32_t kTable = 0x821350DCu;
  if (!REXCVAR_GET(pes18_switch_prompts))
    return;
  static constexpr uint32_t kLetters[4] = {5, 4, 3, 2}, kPlaces[4] = {2, 3, 4, 5};
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t now = REX_LOAD_U32(kTable + 4 * i);
    if (now != kLetters[i] && now != kPlaces[i]) return;  // not the table known
  }
  // The table is in the game's constants, which are read-only.
  rex::memory::BaseHeap* heap = REX_KERNEL_MEMORY()->LookupHeap(kTable);
  if (!heap || !heap->Protect(kTable, 16, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite)) {
    REXLOG_WARN("[pes18 prompts] the match's prompts stay by letter: their table could not be made writable");
    return;
  }
  for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(kTable + 4 * i, by_place ? kPlaces[i] : kLetters[i]);
}

// The game's texts (all.str): the manager at [0x83DE9864] has a map from a text group's number to the group (its lock at +48; as
// sub_82D8AB70 reads it), a group's list at +4: the count, then from +8 twelve bytes a text, its address last. The title's START becomes the
// picture of +, and "Xbox 360" goes from the controller's names. The new text is never the longer one: it goes over the old.
void PromptsTextsFrame(PPCContext& ctx, uint8_t* base) {
  static std::atomic<uint32_t> done{0};  // more than one of its threads asks, at the start
  if (!REXCVAR_GET(pes18_switch_prompts))
    return;
  const uint32_t manager = REX_LOAD_U32(0x83DE9864u);
  if (!manager || REX_LOAD_U32(manager + 8) == done.load(std::memory_order_relaxed)) [[likely]]
    return;
  const PPCContext saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 160;
  REX_STORE_U32(ctx.r1.u32, saved.r1.u32);
  const uint32_t sp = ctx.r1.u32;
  ctx.r3.u64 = manager + 48;
  __imp__sub_825B62A8(ctx, base);  // lock
  done = REX_LOAD_U32(manager + 8);
  uint32_t changed = 0, texts = 0;
  static constexpr std::string_view kStart = "START", kPlus = "\xEE\x80\x88", kXbox = "Xbox\xC2\xA0" "360", kSpace = "\xC2\xA0", kPer = "per\xC2\xA0";
  const uint32_t head = REX_LOAD_U32(manager + 4);
  const auto fix = [&](uint32_t at) {
    char* const t = reinterpret_cast<char*>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(at));
    std::string s(t, strnlen(t, 4096));
    if (s.size() == 4096) return;
    const std::string before = s;
    if (const size_t p = s.find(kStart); p != std::string::npos) s.replace(p, kStart.size(), kPlus);
    for (size_t p; (p = s.find(kXbox)) != std::string::npos;) {
      size_t n = kXbox.size();
      const auto ends = [&](std::string_view w) { return p >= w.size() && s.compare(p - w.size(), w.size(), w) == 0; };
      if (ends(kPer)) p -= kPer.size(), n += kPer.size();
      if (s.compare(p + n, kSpace.size(), kSpace) == 0) n += kSpace.size();
      else if (s.compare(p + n, 1, "-") == 0) n += 1;
      else if (ends(kSpace)) p -= kSpace.size(), n += kSpace.size();
      s.replace(p, n, n == kXbox.size() ? "Switch" : "");  // by itself it is the console
    }
    if (s == before) return;
    std::memcpy(t, s.c_str(), s.size() + 1);
    ++changed;
  };
  // The tree, without its order: left, parent, right, the number, the group; the head is its own end.
  std::vector<uint32_t> open;
  if (head) open.push_back(REX_LOAD_U32(head + 4));
  for (uint32_t nodes = 0; !open.empty() && nodes < 4096; ++nodes) {
    const uint32_t n = open.back();
    open.pop_back();
    if (!n || n == head) continue;
    open.push_back(REX_LOAD_U32(n)), open.push_back(REX_LOAD_U32(n + 8));
    const uint32_t group = REX_LOAD_U32(n + 16), list = group ? REX_LOAD_U32(group + 4) : 0, count = list ? REX_LOAD_U32(list) : 0;
    if (count > 65536) continue;
    texts += count;
    for (uint32_t i = 0; i < count; ++i)
      if (const uint32_t at = REX_LOAD_U32(list + 16 + 12 * i)) fix(at);
  }
  ctx.r1.u64 = sp;
  ctx.r3.u64 = manager + 48;
  __imp__sub_825B6348(ctx, base);  // unlock
  ctx = saved;
  REXLOG_INFO("[pes18 prompts] {} text groups, {} texts: {} name the Switch's buttons now", done.load(), texts, changed);
}

}  // namespace pes18
