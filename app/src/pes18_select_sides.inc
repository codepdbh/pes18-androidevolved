// PES18-NX (2026-12-22): Select Sides for eight local players (included by pes18_players.cpp).
//
// THE SCREEN (static read + PC runs, docs/pes18-eight-players-feasibility.md). sub_82BBD0D0 builds it: four row widgets
// (sub_82CA7DB0) at +96..+108, each made for one USER (its index is the widget's owner: [[w + 88] + 220]) and doing its
// own pad's input, drawing and name. So rows 5-8 are the same widgets made for users 4-7. They are kept in g_sides (a
// sidecar for the one live screen): the screen's own four-entry fields have other fields right behind them.
// A row's fields: +96 its pad is connected, +104 its personal data (name), +112 its column (0 HOME, 1 middle, 2 AWAY),
// +123 its layout has loaded.
//
// THE LAYOUT is played by Konami's Flash player (afp_mc_...). A node's clip id is [[node + 52] + 8], its object
// sub_83300FF8(id): +44 the definition it plays, +52 parent, +56 first child, +64 next, +268 its package. Properties by
// pointer (sub_8331E760 get / sub_83320128 set): 4096 position, 4098 depth, 4099 scale, 4100 colour (multiply), 4101
// colour (add), 4104 global position, 4137 name. 'sideSelectX36' holds four slots (sideSelectWindow_0..3) and four
// backgrounds (plate_0..3, a 66.67-pixel square scaled 14.22 x 1.74), a row's layout following its slot's transform.
//
// THE MATCH. The side table (24 users: the side, the personal data and the controller of each) is what the match
// engine reads: it makes 24 human slots of 128 bytes and takes controllers 0-7 (sub_83951020, sub_82A8EC70), so users
// 5-8 need only their entries here.
REXCVAR_DEFINE_BOOL(pes18_sides_eight_rows, true, "PES18/Input",
                    "Select Sides shows eight rows (User 1-8) when pes18_local_players is above 4. false: the game's four")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(pes18_diag_sides, false, "PES18/Input",
                    "Diagnostic: log the Select Sides clips, the sides handed to the match and the match's human slots")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(pes18_test_pads, "", "PES18/Input",
                      "Test only: presses of users 1-8 as 'user@seconds:BUTTON[@hold],...' (seconds from the first pad "
                      "read; A B X Y START BACK UP DOWN LEFT RIGHT LB RB LSUP LSDOWN LSLEFT LSRIGHT RT LT), on pads that "
                      "input_test_connected_users connects")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_82BBD0D0);
REX_EXTERN(__imp__sub_82BBDB00);
REX_EXTERN(__imp__sub_82BBEB68);
REX_EXTERN(__imp__sub_82BBEC28);
REX_EXTERN(__imp__sub_82CA7DB0);
REX_EXTERN(__imp__sub_82DA3CC8);
REX_EXTERN(__imp__sub_82D9DDA0);
REX_EXTERN(__imp__sub_8331E760);
REX_EXTERN(__imp__sub_83320128);
REX_EXTERN(__imp__sub_83300FF8);
REX_EXTERN(__imp__sub_8331BB58);
REX_EXTERN(__imp__sub_8391F0B8);
REX_EXTERN(__imp__sub_83C73370);
REX_EXTERN(__imp__sub_82DA0350);
REX_EXTERN(__imp__sub_82DA7CE0);
REX_EXTERN(__imp__sub_82D9EE60);
REX_EXTERN(__imp__sub_832E55A8);
REX_EXTERN(__imp__sub_832CBE98);
REX_EXTERN(__imp__sub_832CBE38);
REX_EXTERN(__imp__sub_83951020);

namespace {
constexpr uint32_t kPropPos = 4096, kPropDepth = 4098, kPropScale = 4099, kPropColour = 4100, kPropAdd = 4101,
                   kPropGlobal = 4104, kPropName = 4137;

bool SidesDiag() {
  static const bool on = REXCVAR_GET(pes18_diag_sides);
  return on;
}
bool SidesEight() {
  static const bool on = REXCVAR_GET(pes18_sides_eight_rows) && REXCVAR_GET(pes18_local_players) > 4;
  return on;
}

// The live screen and its rows 5-8 (the UI thread's only).
struct SidesExtra {
  uint32_t screen = 0;
  uint32_t row[4] = {};  // users 4-7's widgets
  bool laid_out = false;
} g_sides;

bool GuestHeap(uint32_t a) { return a >= 0x40000000u && a < 0x80000000u && !(a & 3); }

std::string GuestText(uint8_t* base, uint32_t at, uint32_t max) {
  std::string s;
  for (uint32_t i = 0; at && i < max; ++i) {
    const char c = char(REX_LOAD_U8(at + i));
    if (!c)
      break;
    s.push_back(c >= 32 && c < 127 ? c : '?');
  }
  return s;
}

// The walk of an MSVC std::map / std::set in guest memory (sub_82D930F0): f(node) in order; `isnil` is that byte's offset.
template <typename F>
void ForGuestTree(uint8_t* base, uint32_t head, uint32_t isnil, int limit, F&& f) {
  if (!GuestHeap(head) || !REX_LOAD_U8(head + isnil))
    return;
  uint32_t n = REX_LOAD_U32(head);
  for (int i = 0; i < limit && GuestHeap(n) && !REX_LOAD_U8(n + isnil); ++i) {
    f(n);
    uint32_t r = REX_LOAD_U32(n + 8);
    if (!GuestHeap(r))
      return;
    if (!REX_LOAD_U8(r + isnil)) {
      n = r;
      for (uint32_t l; GuestHeap(l = REX_LOAD_U32(n)) && !REX_LOAD_U8(l + isnil);)
        n = l;
    } else {
      uint32_t p = REX_LOAD_U32(n + 4);
      while (GuestHeap(p) && !REX_LOAD_U8(p + isnil) && n == REX_LOAD_U32(p + 8)) {
        n = p;
        p = REX_LOAD_U32(n + 4);
      }
      n = p;
    }
  }
}

// Guest calls from a hook, below the hooked function's frame; the context comes back as it was.
struct GuestCalls {
  PPCContext& ctx;
  uint8_t* base;
  const PPCContext saved;
  uint32_t buf;  // 512 bytes of the frame, for arguments passed by pointer
  GuestCalls(PPCContext& c, uint8_t* b) : ctx(c), base(b), saved(c) {
    ctx.r1.u64 = saved.r1.u32 - 1024;
    REX_STORE_U32(ctx.r1.u32, saved.r1.u32);
    buf = ctx.r1.u32 + 256;
  }
  ~GuestCalls() { ctx = saved; }

  uint32_t Clip(uint32_t id) {
    ctx.r3.u64 = id;
    __imp__sub_83300FF8(ctx, base);
    return ctx.r3.u32;
  }
  bool Get(uint32_t id, uint32_t prop, float* out, int n) {
    for (int i = 0; i < 4; ++i)
      REX_STORE_U32(buf + 4 * i, 0);
    ctx.r3.u64 = id;
    ctx.r4.u64 = prop;
    ctx.r5.u64 = buf;
    __imp__sub_8331E760(ctx, base);
    const bool ok = ctx.r3.s32 == 0;
    for (int i = 0; i < n; ++i)
      out[i] = std::bit_cast<float>(uint32_t(REX_LOAD_U32(buf + 4 * i)));
    return ok;
  }
  bool Set(uint32_t id, uint32_t prop, std::initializer_list<float> v) {
    uint32_t at = buf;
    for (float f : v) {
      REX_STORE_U32(at, std::bit_cast<uint32_t>(f));
      at += 4;
    }
    ctx.r3.u64 = id;
    ctx.r4.u64 = prop;
    ctx.r5.u64 = buf;
    __imp__sub_83320128(ctx, base);
    return ctx.r3.s32 == 0;
  }
  std::string Name(uint32_t id) {
    REX_STORE_U8(buf, 0);
    ctx.r3.u64 = id;
    ctx.r4.u64 = kPropName;
    ctx.r5.u64 = buf;
    ctx.r6.u64 = 256;
    __imp__sub_8331E760(ctx, base);
    return GuestText(base, buf, 255);
  }
  // The code the library's own entry points put around their work: the clip's layer current, then the caller's again.
  template <typename F>
  void InLayer(uint32_t clip_object, F&& f) {
    constexpr uint32_t kPlayer = 0x83E4B078u;
    const uint32_t w20 = REX_LOAD_U32(kPlayer + 20), w44 = REX_LOAD_U32(kPlayer + 44), w48 = REX_LOAD_U32(kPlayer + 48);
    ctx.r3.u64 = REX_LOAD_U32(clip_object);
    __imp__sub_832CBE98(ctx, base);
    f();
    REX_STORE_U32(kPlayer + 20, w20);
    REX_STORE_U32(kPlayer + 44, w44);
    ctx.r3.u64 = w48;
    __imp__sub_832CBE38(ctx, base);
  }
  // A new, empty child clip.
  uint32_t NewChild(uint32_t id, const char* name) {
    uint32_t at = buf + 64;
    for (const char* c = name; *c; ++c)
      REX_STORE_U8(at++, uint8_t(*c));
    REX_STORE_U8(at, 0);
    ctx.r3.u64 = id;
    ctx.r4.u64 = buf + 64;
    ctx.r5.s64 = -1;  // the next free depth
    __imp__sub_8331BB58(ctx, base);
    return ctx.r3.s32 > 0 ? ctx.r3.u32 : 0;
  }
  // The position, scale and colours of every clip of one tree to the same place of another (the same movie, loaded twice).
  int CopyTree(uint32_t from, uint32_t to, int depth) {
    int n = 0;
    uint32_t a = REX_LOAD_U32(from + 56), b = REX_LOAD_U32(to + 56);
    for (int i = 0; i < 32 && GuestHeap(a) && GuestHeap(b); ++i, a = REX_LOAD_U32(a + 64), b = REX_LOAD_U32(b + 64)) {
      const uint32_t ia = REX_LOAD_U32(a + 264), ib = REX_LOAD_U32(b + 264);
      float v[4];
      if (ia && ib)
        for (uint32_t prop : {kPropPos, kPropScale, kPropColour, kPropAdd}) {
          const bool four = prop == kPropColour || prop == kPropAdd;
          if (Get(ia, prop, v, 4))
            n += four ? Set(ib, prop, {v[0], v[1], v[2], v[3]}) : Set(ib, prop, {v[0], v[1]});
        }
      if (depth < 4)
        n += CopyTree(a, b, depth + 1);
    }
    return n;
  }
};

uint32_t NodeClip(uint8_t* base, uint32_t node) {
  const uint32_t w = GuestHeap(node) ? REX_LOAD_U32(node + 52) : 0;
  return GuestHeap(w) ? REX_LOAD_U32(w + 8) : 0;
}
// A layout node's name: the std::string at +16 (buffer or pointer +20, size +36, capacity +40).
std::string NodeName(uint8_t* base, uint32_t node) {
  const uint32_t size = REX_LOAD_U32(node + 36), cap = REX_LOAD_U32(node + 40);
  if (size > 96 || cap < size)
    return {};
  return GuestText(base, cap >= 16 ? REX_LOAD_U32(node + 20) : node + 20, size);
}
// The root clip of a component's own layout ([component + 88] + 124: its node).
uint32_t ComponentClip(uint8_t* base, uint32_t component) {
  const uint32_t inst = GuestHeap(component) ? REX_LOAD_U32(component + 88) : 0;
  return GuestHeap(inst) ? NodeClip(base, REX_LOAD_U32(inst + 124)) : 0;
}

void LogClipTree(GuestCalls& g, uint32_t obj, int depth, int& budget) {
  uint8_t* base = g.base;
  for (int i = 0; GuestHeap(obj) && i < 64 && budget > 0; ++i, obj = REX_LOAD_U32(obj + 64)) {
    --budget;
    const uint32_t id = REX_LOAD_U32(obj + 264), def = REX_LOAD_U32(obj + 44);
    float p[2] = {}, s[2] = {}, b[4] = {}, m[4] = {}, a[4] = {};
    std::string name;
    if (id) {
      g.Get(id, kPropPos, p, 2);
      g.Get(id, kPropScale, s, 2);
      g.Get(id, kPropColour, m, 4);
      g.Get(id, kPropAdd, a, 4);
      name = g.Name(id);
    } else {
      for (int k = 0; k < 2; ++k)
        p[k] = std::bit_cast<float>(uint32_t(REX_LOAD_U32(obj + 144 + 4 * k)));
    }
    g.InLayer(obj, [&] {
      g.ctx.r3.u64 = g.buf + 128;
      g.ctx.r4.u64 = obj;
      g.ctx.r5.u64 = 0;
      __imp__sub_832E55A8(g.ctx, base);
    });
    for (int k = 0; k < 4; ++k)
      b[k] = std::bit_cast<float>(uint32_t(REX_LOAD_U32(g.buf + 128 + 4 * k)));
    REXLOG_INFO(
        "[pes18 sides tree] {:>{}}'{}' {:08X} id {:08X} pos {:.1f},{:.1f} scale {:.3f},{:.3f} box x {:.1f}..{:.1f} y "
        "{:.1f}..{:.1f} mul {:.2f},{:.2f},{:.2f},{:.2f} add {:.2f},{:.2f},{:.2f},{:.2f} flags {:08X} tag {} frame {}",
        "", depth * 2, name, obj, id, p[0], p[1], s[0], s[1], b[0], b[1], b[2], b[3], m[0], m[1], m[2], m[3], a[0], a[1],
        a[2], a[3], REX_LOAD_U32(obj + 32), GuestHeap(def) ? (REX_LOAD_U32(def) >> 1) & 0x3FF : 0,
        REX_LOAD_U16(obj + 86));
    if (depth < 7)
      LogClipTree(g, REX_LOAD_U32(obj + 56), depth + 1, budget);
  }
}

// ---- the match's side table ----

uint32_t SideTable(GuestCalls& g) {
  uint8_t* base = g.base;
  __imp__sub_831CB940(g.ctx, base);
  const uint32_t holder = g.ctx.r3.u32;
  const uint32_t obj = GuestHeap(holder) ? REX_LOAD_U32(holder + 52) : 0;
  return obj ? obj + 0x36518 : 0;  // +44 the count, +45 + u the side, +69 + u the personal data, +117 + u the controller
}

// Rows 5-8 into the table's entries 4-7, in the form sub_82BBE068 gives entries 0-3. Returns how many have a side.
int ApplyExtraRows(PPCContext& ctx, uint8_t* base, uint32_t screen) {
  if (!screen || g_sides.screen != screen)
    return 0;
  GuestCalls g(ctx, base);
  const uint32_t t = SideTable(g);
  if (!t)
    return 0;
  int given = 0;
  std::string log;
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t w = g_sides.row[i], user = 4 + i;
    const uint32_t column = w ? REX_LOAD_U32(w + 112) : 1;
    const uint8_t side = w && REX_LOAD_U8(w + 96) ? (column == 0 ? 1 : column == 2 ? 2 : 0) : 0;
    REX_STORE_U8_C(t + 45 + user, side);
    REX_STORE_U8_C(t + 69 + user, side ? uint8_t(REX_LOAD_U32(w + 104)) : 32);
    REX_STORE_U8_C(t + 117 + user, side ? uint8_t(user) : 255);
    given += side != 0;
  }
  if (SidesDiag()) {
    for (uint32_t u = 0; u < 8; ++u)
      log += fmt::format(" {}:{}/{}/{}", u + 1, REX_LOAD_U8(t + 45 + u), REX_LOAD_U8(t + 69 + u), REX_LOAD_U8(t + 117 + u));
    REXLOG_INFO("[pes18 sides] users 5-8: {} with a side; user:side/data/controller{} (count {}, leads {} {})", given, log,
                REX_LOAD_U8(t + 44), REX_LOAD_U8(t + 169), REX_LOAD_U8(t + 170));
  }
  return given;
}

// ---- the layout: eight rows between the header and the LB / RB bar ----

constexpr float kRowPitch = 60.f;  // the four-row screen's is 120; its backgrounds are 116 high
constexpr float kSlotY = 0.5f;     // the slots' (so the rows') height; the rows' own clips below make up for the width

// Backgrounds 5-8. A plate node draws a movie of its own (the image named by its [node + 100]) in a child clip '_r' made at
// run time (sub_82DD1F10, sub_82DD1FF8): the same here, in children of plate 4, so below every row.
struct PlateClone {
  uint32_t image = 0;  // its '_r'
};
PlateClone g_plate_clones[4];
uint32_t g_plate_source = 0;  // plate 4's '_r'
int g_plate_copies = 0;       // how often its tree still has to be copied (the loaded movie builds itself over a frame or two)

uint32_t ChildNamed(GuestCalls& g, uint32_t id, const char* name) {
  uint8_t* base = g.base;
  const uint32_t obj = id ? g.Clip(id) : 0;
  uint32_t c = obj ? REX_LOAD_U32(obj + 56) : 0;
  for (int i = 0; i < 32 && GuestHeap(c); ++i, c = REX_LOAD_U32(c + 64))
    if (const uint32_t cid = REX_LOAD_U32(c + 264); cid && g.Name(cid) == name)
      return cid;
  return 0;
}

int ClonePlates(GuestCalls& g, uint32_t node, uint32_t plate, float plate_y) {
  PPCContext& ctx = g.ctx;
  uint8_t* base = g.base;
  g_plate_source = ChildNamed(g, plate, "_r");
  float scale[2];
  if (!g_plate_source || !g.Get(g_plate_source, kPropScale, scale, 2))
    return 0;
  // The movie's name, from the node itself (its virtual + 108: r4 the image's id, r5 a std::string).
  const uint32_t str = g.buf + 160;
  REX_STORE_U32(str, 0);
  REX_STORE_U32(str + 16, 0);
  REX_STORE_U32(str + 20, 15);
  ctx.r3.u64 = node;
  ctx.r4.u64 = REX_LOAD_U32(node + 100);
  ctx.r5.u64 = str;
  {
    const uint32_t fn = REX_LOAD_U32(REX_LOAD_U32(node) + 108);
    REX_CALL_INDIRECT_FUNC(fn);
  }
  const uint32_t name = REX_LOAD_U32(str + 20) >= 16 ? REX_LOAD_U32(str) : str;
  if (ctx.r3.s32 < 0 || !name || !REX_LOAD_U8(name))
    return 0;
  if (SidesDiag())
    REXLOG_INFO("[pes18 sides] the backgrounds' movie: '{}'", GuestText(base, name, 64));
  int made = 0;
  for (int i = 0; i < 4; ++i) {
    const std::string clip = "pes18_plate_" + std::to_string(4 + i);
    const uint32_t id = g.NewChild(plate, clip.c_str());
    if (!id || !g.Set(id, kPropPos, {0.f, kRowPitch * float(i + 1) / plate_y}))
      continue;
    const uint32_t image = g.NewChild(id, "_r");
    if (!image)
      continue;
    REX_STORE_U32(g.buf + 192 + 8, image);  // sub_8391F0B8 reads only the clip id of the wrapper it is given
    ctx.r3.u64 = g.buf + 192;
    ctx.r4.u64 = name;
    __imp__sub_8391F0B8(ctx, base);
    if (ctx.r3.s32 < 0 || !g.Set(image, kPropScale, {scale[0], scale[1]}))
      continue;
    g_plate_clones[i].image = image;
    ++made;
  }
  ctx.r3.u64 = str;
  __imp__sub_83C73370(ctx, base);  // the string's destructor
  g_plate_copies = 30;
  return made;
}

// A row's own clips, for a 60-line row: the controller's three places, their outlines, the arrows and the names smaller
// by the same amount both ways (the slot halves the height only). In the row's coordinates: 948 wide, 116 high, y doubled.
// A clip whose position or scale is set no longer follows its timeline at all, fades included, so nothing that fades
// (padColor, arrows) is set itself: its children are. A layout node ('arrow_0', 'personalDataName', 'text') draws in a
// child '_r' that the game keeps at the inverse of the node's scale; that is the clip to scale for those.
struct RowClip {
  uint32_t id;     // the clip, or the parent of `child`
  int child;       // -1: the clip itself; else its n-th child, looked up each time (a new label makes new children)
  bool image;      // the clip's '_r'
  uint32_t image_id;
  float x, y, sx, sy;
  bool pos;
};
struct RowClips {
  std::vector<RowClip> placed;
  uint32_t outline[3] = {};  // each place's 'padColor'; its second child is the outline, coloured by an added RGB
};
RowClips g_row_clips[8];
constexpr size_t kRowClipCount = 3 + 3 * (2 + 4 + 2) + 2;

// Users 5-8: blue, magenta, orange, purple. Users 1, 3 and 4 keep the game's cyan, yellow and green; user 2's pink-red is
// made a plain red, to stand apart from user 6's magenta. (A negative value: the game's.)
constexpr float kRowColour[8][3] = {{-1, -1, -1}, {0.91f, 0.10f, 0.17f}, {-1, -1, -1}, {-1, -1, -1},
                                    {0.13f, 0.40f, 1.00f}, {1.00f, 0.16f, 0.83f}, {1.00f, 0.52f, 0.00f}, {0.56f, 0.20f, 0.92f}};

void CollectRow(GuestCalls& g, uint32_t root, RowClips& out) {
  // Sizes as shown (of the four-row screen's; the controller is 100 x 72 there, 70 x 50 here), everything level with the
  // middle of the 56-line background. The name stands outside, at its own size: left of the controller on HOME, right of
  // it on AWAY (each column has its own name clip, so it follows the user's side).
  constexpr float kIcon = 0.70f, kArrow = 0.80f, kText = 0.8f, kMiddle = 28.f;
  constexpr float kArrowIn = 47.6f;                       // the arrows' inner edges, from the controller's middle
  constexpr float kNameWidth = 84.f, kNameEdge = 66.f;    // the name's box, and its inner edge from there
  constexpr float kNameMiddle = 15.5f;                    // the letters' middle in the box's 28 lines
  constexpr float up = 1.f / kSlotY;
  auto add = [&](uint32_t id, int child, bool image, bool pos, float x, float y, float sx, float sy) {
    if (id)
      out.placed.push_back({id, child, image, 0, x, y, sx, sy, pos});
  };
  const uint32_t window = ChildNamed(g, root, "window"), shapes = ChildNamed(g, window, "silhouette");
  const float icon_x = 59.f * (1.f - kIcon);  // centred where it was
  auto shape = [&](uint32_t id, float x) { add(id, -1, false, true, x + icon_x, (kMiddle - 42.f * kIcon) * up, kIcon, kIcon * up); };
  shape(ChildNamed(g, shapes, "instance1"), 94.7f);
  shape(ChildNamed(g, shapes, "centerShape"), 414.6f);
  shape(ChildNamed(g, shapes, "instance2"), 734.7f);
  const uint32_t group = ChildNamed(g, ChildNamed(g, window, "p_pad"), "group");
  for (int i = 0; i < 3; ++i) {
    const uint32_t pad = ChildNamed(g, group, i == 0 ? "c_pad_0" : i == 1 ? "c_pad_1" : "c_pad_2");
    out.outline[i] = ChildNamed(g, pad, "padColor");  // at 94.7, 27.3: the controller and its outline inside it
    for (int c = 0; c < 2; ++c)
      add(out.outline[i], c, false, true, icon_x, (kMiddle - 42.f * kIcon) * up - 27.3f, kIcon, kIcon * up);
    // 'arrows' is at 154, 72.7: each image (18 x 42.7) from there, level with the controller's middle.
    const uint32_t arrows = ChildNamed(g, pad, "arrows");
    const float arrow_y = kMiddle * up - 72.7f - 21.3f * kArrow * up;
    for (int c = 0; c < 2; ++c) {
      const uint32_t arrow = ChildNamed(g, arrows, c == 0 ? "arrow_0" : "arrow_1");
      add(arrow, -1, false, true, c == 0 ? -kArrowIn - 18.f * kArrow : kArrowIn, arrow_y, 0.27f, 0.64f);
      add(arrow, -1, true, false, 0.f, 0.f, kArrow / 0.27f, kArrow * up / 0.64f);
    }
    const uint32_t name = ChildNamed(g, pad, "personalDataName");  // a box of 66.7 x 28 by its scale
    add(name, -1, false, true, i == 2 ? 154.f + kNameEdge : 154.f - kNameEdge - kNameWidth, (kMiddle - kNameMiddle) * up, kNameWidth / 66.667f, 1.f);
    add(name, -1, true, false, 0.f, 0.f, 66.667f / kNameWidth, up);
  }
  const uint32_t text = ChildNamed(g, window, "text");  // 900 wide
  add(text, -1, false, true, 24.1f + 450.f * (1.f - kText), (kMiddle - 14.f * kText) * up, 13.501f, 1.f);
  add(text, -1, true, false, 0.f, 0.f, kText / 13.501f, kText * up);
}

float ClipFloat(uint8_t* base, uint32_t at) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(at))); }

// Each frame: whatever the layout's timeline or the game's nodes have put back.
void KeepRows(GuestCalls& g) {
  uint8_t* base = g.base;
  static uint32_t frame = 0;
  ++frame;
  auto off = [](float a, float b) { return std::fabs(a - b) > 0.004f; };
  for (int r = 0; r < 8; ++r) {
    for (RowClip& c : g_row_clips[r].placed) {
      uint32_t id = c.id, obj = g.Clip(id);
      if (!obj)
        continue;
      if (c.image) {
        obj = c.image_id ? g.Clip(c.image_id) : 0;
        if (!obj) {  // not loaded yet, or made again
          if ((frame + uint32_t(r)) % 8 != 0)
            continue;
          c.image_id = ChildNamed(g, c.id, "_r");
          obj = c.image_id ? g.Clip(c.image_id) : 0;
          if (!obj)
            continue;
        }
        id = c.image_id;
      } else if (c.child >= 0) {
        obj = REX_LOAD_U32(obj + 56);
        for (int i = 0; i < c.child && GuestHeap(obj); ++i)
          obj = REX_LOAD_U32(obj + 64);
        id = GuestHeap(obj) ? REX_LOAD_U32(obj + 264) : 0;
        if (!id)
          continue;
      }
      if (c.pos && (off(ClipFloat(base, obj + 144), c.x) || off(ClipFloat(base, obj + 148), c.y)))
        g.Set(id, kPropPos, {c.x, c.y});
      if (off(ClipFloat(base, obj + 240), c.sx) || off(ClipFloat(base, obj + 244), c.sy))
        g.Set(id, kPropScale, {c.sx, c.sy});
    }
    const float* rgb = kRowColour[r];
    if (rgb[0] < 0.f)
      continue;
    for (uint32_t id : g_row_clips[r].outline) {
      const uint32_t obj = id ? g.Clip(id) : 0;
      uint32_t c = obj ? REX_LOAD_U32(obj + 56) : 0;
      c = GuestHeap(c) ? REX_LOAD_U32(c + 64) : 0;  // the second child
      const uint32_t cid = GuestHeap(c) ? REX_LOAD_U32(c + 264) : 0;
      if (cid && (off(ClipFloat(base, c + 192), rgb[0]) || off(ClipFloat(base, c + 196), rgb[1]) ||
                  off(ClipFloat(base, c + 200), rgb[2])))
        g.Set(cid, kPropAdd, {rgb[0], rgb[1], rgb[2], 0.f});
    }
  }
  // Backgrounds 5-8 as the game keeps the fourth's image: its scale each frame, its pieces while they settle.
  const uint32_t from = g_plate_source ? g.Clip(g_plate_source) : 0;
  int n = 0;
  if (from)
    for (const PlateClone& p : g_plate_clones) {
      const uint32_t to = p.image ? g.Clip(p.image) : 0;
      if (!to)
        continue;
      const float sx = ClipFloat(base, from + 240), sy = ClipFloat(base, from + 244);
      if (off(ClipFloat(base, to + 240), sx) || off(ClipFloat(base, to + 244), sy)) {
        g.Set(p.image, kPropScale, {sx, sy});
        g_plate_copies = std::max(g_plate_copies, 10);
      }
      if (g_plate_copies > 0)
        n += g.CopyTree(from, to, 0);
    }
  if (g_plate_copies > 0)
    --g_plate_copies;
}

void LayOutEight(PPCContext& ctx, uint8_t* base, uint32_t screen) {
  for (RowClips& r : g_row_clips)
    r = {};
  for (PlateClone& p : g_plate_clones)
    p = {};
  g_plate_source = 0;
  g_plate_copies = 0;
  const uint32_t vec = REX_LOAD_U32(screen + 88) + 104;
  const uint32_t rec = REX_LOAD_U32(vec);
  const uint32_t elem = rec && rec < REX_LOAD_U32(vec + 4) ? REX_LOAD_U32(rec + 56) : 0;
  if (!GuestHeap(elem)) {
    REXLOG_WARN("[pes18 sides] no layout element: four rows left as they are");
    return;
  }
  uint32_t slot[4] = {}, plate[4] = {}, last_plate = 0;
  ForGuestTree(base, REX_LOAD_U32(elem + 100 + 120), 45, 64, [&](uint32_t n) {
    const uint32_t node = REX_LOAD_U32(n + 40);
    if (!GuestHeap(node))
      return;
    const std::string name = NodeName(base, node);
    if (name.size() == 7 && name.starts_with("plate_") && name[6] >= '0' && name[6] < '4') {
      plate[name[6] - '0'] = NodeClip(base, node);
      if (name[6] == '3')
        last_plate = node;
    }
    if (name.size() == 18 && name.starts_with("sideSelectWindow_") && name[17] >= '0' && name[17] < '4')
      slot[name[17] - '0'] = NodeClip(base, node);
  });
  GuestCalls g(ctx, base);
  float p0[2], ps[2], ss[2];
  if (!plate[0] || !plate[1] || !plate[2] || !plate[3] || !slot[0] || !slot[1] || !slot[2] || !slot[3] ||
      !g.Get(plate[0], kPropPos, p0, 2) || !g.Get(plate[0], kPropScale, ps, 2) || !g.Get(slot[0], kPropScale, ss, 2)) {
    REXLOG_WARN("[pes18 sides] the layout's slots or plates are not as expected: four rows left as they are");
    return;
  }
  const float plate_y = ps[1] * (kRowPitch - 4.f) / 116.f;  // the same 4-line gap between the backgrounds
  for (int i = 0; i < 4; ++i) {
    const float y = p0[1] + kRowPitch * float(i);
    g.Set(plate[i], kPropPos, {p0[0], y});
    g.Set(plate[i], kPropScale, {ps[0], plate_y});
    g.Set(slot[i], kPropPos, {p0[0], y});
    g.Set(slot[i], kPropScale, {ss[0], ss[1] * kSlotY});
  }
  const int plates = ClonePlates(g, last_plate, plate[3], plate_y);
  // Rows 5-8 hang on slot 4 too, each moved down by whole rows (in the row's own, unscaled, coordinates).
  int rows = 0;
  for (int i = 0; i < 4; ++i)
    if (const uint32_t id = ComponentClip(base, g_sides.row[i]))
      rows += g.Set(id, kPropPos, {0.f, kRowPitch / kSlotY * float(i + 1)});
  size_t clips = 0;
  for (int r = 0; r < 8; ++r) {
    CollectRow(g, ComponentClip(base, r < 4 ? REX_LOAD_U32(screen + 96 + 4 * r) : g_sides.row[r - 4]), g_row_clips[r]);
    clips += g_row_clips[r].placed.size();
  }
  KeepRows(g);
  if (plates != 4 || rows != 4 || clips != 8 * kRowClipCount || SidesDiag())
    REXLOG_INFO("[pes18 sides] eight rows: {} backgrounds made, {} rows placed, {} of {} clips found", plates, rows, clips,
                8 * kRowClipCount);
}

int64_t SidesNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
int64_t g_sides_tree_at = 0;  // pes18_diag_sides: when to log the clips next (0: no more)
int g_sides_trees = 0;

// Every frame of the screen.
std::atomic<uint32_t> g_test_reads[8], g_test_held[8];  // pes18_test_pads: the reads of each user, those with a press

void SidesFrame(PPCContext& ctx, uint8_t* base, uint32_t screen) {
  {
    GuestCalls g(ctx, base);
    KeepRows(g);
  }
  static int64_t next = 0;
  if (SidesDiag() && SidesNowMs() >= next) {
    next = SidesNowMs() + 2000;
    std::string log;
    for (int r = 0; r < 8; ++r) {
      const uint32_t w = r < 4 ? REX_LOAD_U32(screen + 96 + 4 * r) : g_sides.row[r - 4];
      log += fmt::format(" {}:[column {} connected {} data {} reads {}/{}]", r + 1, REX_LOAD_U32(w + 112),
                         REX_LOAD_U8(w + 96), REX_LOAD_U32(w + 104), g_test_reads[r].load(), g_test_held[r].load());
    }
    REXLOG_INFO("[pes18 sides state]{}", log);
  }
  if (SidesDiag() && g_sides_tree_at && SidesNowMs() >= g_sides_tree_at) {
    g_sides_tree_at = ++g_sides_trees < 3 ? SidesNowMs() + 6000 : 0;
    GuestCalls g(ctx, base);
    for (int r : {0, 1, 4, 5}) {
      const uint32_t w = r < 4 ? REX_LOAD_U32(screen + 96 + 4 * r) : g_sides.row[r - 4];
      const uint32_t id = ComponentClip(base, w), obj = id ? g.Clip(id) : 0;
      REXLOG_INFO("[pes18 sides tree] row {} widget {:08X} connected {} data {} column {} clip {:08X}", r + 1, w,
                  REX_LOAD_U8(w + 96), REX_LOAD_U32(w + 104), REX_LOAD_U32(w + 112), id);
      int budget = 80;
      if (obj)
        LogClipTree(g, REX_LOAD_U32(obj + 56), 1, budget);
    }
  }
}
}  // namespace

// ---- menus of users 5-8 (the pause menu and what it opens) ----
//
// A menu component belongs to a user ([component + 88] + 220): it reads that user's pad, and it is kept in that user's
// focus list and moved with that user's cursor on the screen. Lists and cursors exist for users 0-3 only: a pause menu
// opened by user 5's START showed and answered nothing but START. Such a component goes into user 0's list and cursor (a
// menu covers what is under it, as another user's would) while its real owner is remembered here: the pad reads, and
// everybody who asks for the owner, get that user. Not for Select Sides' rows 5-8, which stand beside rows 1-4.
REX_EXTERN(__imp__sub_82DA5808);
REX_EXTERN(__imp__sub_82DA5958);
REX_EXTERN(__imp__sub_82D99BB8);
REX_EXTERN(__imp__sub_82D99C18);
REX_EXTERN(__imp__sub_82D9A600);
REX_EXTERN(__imp__sub_82D9BDF0);
REX_EXTERN(__imp__sub_82D9F6F0);
REX_EXTERN(__imp__sub_82DA7948);
REX_EXTERN(__imp__sub_82DA8068);
REX_EXTERN(__imp__sub_8360EF18);
namespace {
struct MenuOwner {
  uint32_t component, user;
};
std::vector<MenuOwner> g_menu_owners;              // few or none; the UI thread's
std::atomic<uint32_t> g_menu_owner_count{0};       // its size, for the other threads' quick "none"
thread_local bool g_making_rows = false;           // Select Sides' rows 5-8 are being made
thread_local uint32_t g_pad_owner = 0;             // the pad to read in place of user 0's (0: none)
thread_local int g_focus_lists = 0;                // inside the focus lists: the owner they index by, not the real one

uint32_t MenuOwnerOf(uint32_t component) {
  if (g_menu_owner_count.load(std::memory_order_relaxed) == 0)
    return 0;
  for (const MenuOwner& m : g_menu_owners)
    if (m.component == component)
      return m.user;
  return 0;
}
void ForgetMenuOwner(uint32_t component) {
  if (g_menu_owner_count.load(std::memory_order_relaxed) == 0)
    return;
  std::erase_if(g_menu_owners, [&](const MenuOwner& m) { return m.component == component; });
  g_menu_owner_count = uint32_t(g_menu_owners.size());
}
void RememberMenuOwner(uint32_t component, uint32_t user) {
  ForgetMenuOwner(component);
  g_menu_owners.push_back({component, user});
  g_menu_owner_count = uint32_t(g_menu_owners.size());
}
struct PadOwner {  // the pads read in this scope are the component's real owner's
  const uint32_t before = g_pad_owner;
  explicit PadOwner(uint32_t component) {
    if (const uint32_t user = MenuOwnerOf(component))
      g_pad_owner = user;
  }
  ~PadOwner() { g_pad_owner = before; }
};
struct FocusLists {
  FocusLists() { ++g_focus_lists; }
  ~FocusLists() { --g_focus_lists; }
};
}  // namespace
// The components' constructor (r7: the user).
REX_HOOK_RAW(sub_82DA5808) {
  const uint32_t user = ctx.r7.u32;
  if (user >= 4 && user < 8 && !g_making_rows && SidesEight()) {
    RememberMenuOwner(ctx.r3.u32, user);
    ctx.r7.u64 = 0;
  }
  __imp__sub_82DA5808(ctx, base);
}
REX_HOOK_RAW(sub_82DA5958) {  // the destructor
  ForgetMenuOwner(ctx.r3.u32);
  __imp__sub_82DA5958(ctx, base);
}
REX_HOOK_RAW(sub_82D99BB8) {  // a component given to a user (r4)
  const uint32_t component = ctx.r3.u32, user = ctx.r4.u32;
  const bool row = std::find(std::begin(g_sides.row), std::end(g_sides.row), component) != std::end(g_sides.row);
  if (user >= 4 && user < 8 && !row && SidesEight()) {
    RememberMenuOwner(component, user);
    ctx.r4.u64 = 0;
  } else {
    ForgetMenuOwner(component);
  }
  __imp__sub_82D99BB8(ctx, base);
}
REX_HOOK_RAW(sub_82D99C18) {  // whose is it?
  const uint32_t user = g_focus_lists ? 0 : MenuOwnerOf(ctx.r3.u32);
  if (user)
    ctx.r3.u64 = user;
  else
    __imp__sub_82D99C18(ctx, base);
}
REX_HOOK_RAW(sub_82DA7948) {
  FocusLists lists;
  __imp__sub_82DA7948(ctx, base);
}
REX_HOOK_RAW(sub_82DA8068) {
  FocusLists lists;
  __imp__sub_82DA8068(ctx, base);
}
REX_HOOK_RAW(sub_82D9A600) {  // the directions held
  PadOwner pad(ctx.r3.u32);
  __imp__sub_82D9A600(ctx, base);
}
REX_HOOK_RAW(sub_82D9BDF0) {  // the fast repeat
  PadOwner pad(ctx.r3.u32);
  __imp__sub_82D9BDF0(ctx, base);
}
REX_HOOK_RAW(sub_82D9F6F0) {  // the buttons, and what they do
  PadOwner pad(ctx.r3.u32);
  __imp__sub_82D9F6F0(ctx, base);
}
REX_HOOK_RAW(sub_8360EF18) {  // a user's pad (r3: a pointer to the user)
  const uint32_t at = ctx.r3.u32;
  if (!g_pad_owner || REX_LOAD_U32(at) != 0) {
    __imp__sub_8360EF18(ctx, base);
    return;
  }
  REX_STORE_U32(at, g_pad_owner);
  __imp__sub_8360EF18(ctx, base);
  REX_STORE_U32(at, 0);
}

// The screen's constructor (r4, r5: passed on to each row): rows 5-8 made as its own loop makes rows 1-4. Not for the
// online kinds of the screen (+115, +117).
REX_HOOK_RAW(sub_82BBD0D0) {
  const uint32_t a4 = ctx.r4.u32, a5 = ctx.r5.u32, front = ctx.r6.u32;
  __imp__sub_82BBD0D0(ctx, base);
  const uint32_t screen = ctx.r3.u32;
  pes18::ControllersSidesMade(screen, screen && front == 1 && !REX_LOAD_U8(screen + 115) && !REX_LOAD_U8(screen + 117));
#line 736  // pgo_keep_lines
  g_sides = {};
  if (!SidesEight() || !screen || REX_LOAD_U8(screen + 115) || REX_LOAD_U8(screen + 117))
    return;
  GuestCalls g(ctx, base);
  uint32_t taken = 0;
  for (int r = 0; r < 4; ++r)
    if (const uint32_t w = REX_LOAD_U32(screen + 96 + 4 * r); w && REX_LOAD_U32(w + 104) < 32)
      taken |= 1u << REX_LOAD_U32(w + 104);
  uint32_t made[4] = {}, data = 4;
  for (uint32_t i = 0; i < 4; ++i) {
    while (data < 32 && (taken >> data) & 1)
      ++data;
    ctx.r3.u64 = a4;
    ctx.r4.u64 = a5;
    ctx.r5.u64 = REX_LOAD_U8(screen + 112);
    ctx.r6.u64 = 4 + i;  // the user
    ctx.r7.u64 = data++;
    ctx.r8.u64 = 0;
    ctx.r9.u64 = 1;
    ctx.r10.u64 = 1;
    g_making_rows = true;
    __imp__sub_82CA7DB0(ctx, base);
    g_making_rows = false;
    made[i] = ctx.r3.u32;
    if (!made[i]) {
      REXLOG_WARN("[pes18 sides] row {} could not be made", 5 + i);
      return;  // the rows made so far are not attached; the game's four stand
    }
  }
  for (uint32_t i = 0; i < 4; ++i) {
    ctx.r3.u64 = screen;
    ctx.r4.u64 = REX_LOAD_U32(0x83D32278u);  // "sideSelectX36"
    ctx.r5.u64 = 3;
    ctx.r6.u64 = made[i];
    __imp__sub_82DA3CC8(ctx, base);
    g_sides.row[i] = made[i];
  }
  g_sides.screen = screen;
}

// "Every row has loaded": rows 5-8 too, then the eight-row layout once.
REX_HOOK_RAW(sub_82BBDB00) {
  const uint32_t screen = ctx.r3.u32;
  const bool ours = screen && g_sides.screen == screen;
  if (ours)
    for (uint32_t w : g_sides.row)
      if (!REX_LOAD_U8(w + 123)) {
        ctx.r3.u64 = 0;
        return;
      }
  __imp__sub_82BBDB00(ctx, base);
  if (ours && ctx.r3.u32 == 1 && !g_sides.laid_out) {
    g_sides.laid_out = true;
    for (uint32_t w : g_sides.row)
      REX_STORE_U8(w + 122, 1);  // redraw, as the function asks of rows 1-4
    LayOutEight(ctx, base, screen);
    g_sides_trees = 0;
    g_sides_tree_at = SidesDiag() ? SidesNowMs() + 3000 : 0;
  }
}

REX_HOOK_RAW(sub_82D9DDA0) {
  const uint32_t self = ctx.r3.u32;
  if (self)
    pes18::ControllersComponentFrame(self, REX_LOAD_U32(self));
#line 799  // pgo_keep_lines
  __imp__sub_82D9DDA0(ctx, base);
  if (self && self == g_sides.screen && g_sides.laid_out)
    SidesFrame(ctx, base, self);
}

REX_HOOK_RAW(sub_82BBEB68) {
  pes18::ControllersSidesClosed(ctx.r3.u32);
#line 805  // pgo_keep_lines
  if (ctx.r3.u32 == g_sides.screen)
    g_sides = {};
  __imp__sub_82BBEB68(ctx, base);
}

// The menus' move of the choice (r3 the component, r4 left / right, r5 up / down). The game finds the next choice from the
// user's cursor on the screen, kept in an object with room for users 0-3: rows 5-8 step their column by one instead, by
// the same call the search ends in (sub_82D9EE60: the component's own checks and the state it plays).
REX_HOOK_RAW(sub_82DA0350) {
  const uint32_t w = ctx.r3.u32;
  const bool ours = w && g_sides.screen && std::find(std::begin(g_sides.row), std::end(g_sides.row), w) != std::end(g_sides.row);
  if (!ours) {
    __imp__sub_82DA0350(ctx, base);
    return;
  }
  const uint32_t inst = REX_LOAD_U32(w + 88);
  const int32_t step = ctx.r4.s32 < 0 ? -1 : ctx.r4.s32 > 0 ? 1 : 0;
  const int32_t column = int32_t(REX_LOAD_U32(inst + 172)), next = column + step;
  ctx.r3.u64 = 0;
  if (!step || column < 0 || next < 0 || next > 2 || !REX_LOAD_U8(w + 96))
    return;
  {
    GuestCalls g(ctx, base);
    ctx.r3.u64 = w;
    ctx.r4.u64 = REX_LOAD_U32(inst + 132);
    ctx.r5.u64 = uint32_t(next);
    __imp__sub_82D9EE60(ctx, base);
  }
  ctx.r3.u64 = 1;  // moved within the same element
}
// May a component take input this frame (r3 out: 1 no)? A dialog takes the focus of the rows it covers, through lists of
// users 0-3; rows 5-8 are in none of them, so they answer when at least one of rows 1-4 has the focus ([88] + 9, bit 0).
REX_EXTERN(__imp__sub_82D9A568);
REX_HOOK_RAW(sub_82D9A568) {
  const uint32_t w = ctx.r3.u32;
  __imp__sub_82D9A568(ctx, base);
  if (ctx.r3.u32 || !g_sides.screen || std::find(std::begin(g_sides.row), std::end(g_sides.row), w) == std::end(g_sides.row))
    return;
  uint32_t focus = 0;
  for (int r = 0; r < 4; ++r)
    focus |= REX_LOAD_U8(REX_LOAD_U32(REX_LOAD_U32(g_sides.screen + 96 + 4 * r) + 88) + 9) & 1;
  ctx.r3.u64 = !focus;
}
// A component shown or hidden: the focus lists (four users) looked at again. Not for a component of users 4-7: the
// function indexes the lists by the user without a check, and those components are in none of them.
REX_HOOK_RAW(sub_82DA7CE0) {
  const uint32_t c = ctx.r4.u32;
  if (c && uint32_t(REX_LOAD_U32(REX_LOAD_U32(c + 88) + 220)) - 4u < 4u)
    return;
  FocusLists lists;
  __imp__sub_82DA7CE0(ctx, base);
}

// The rows applied to the match: entries 4-7 before the game's code (it counts the sides over all 24), the count after.
REX_HOOK_RAW(sub_82BBE068) {
  const uint32_t screen = ctx.r3.u32;
  const int given = ApplyExtraRows(ctx, base, screen);
  __imp__sub_82BBE068(ctx, base);
  if (g_sides.screen != screen) {
    Pes18AssignExtraUsers(ctx, base, "sub_82BBE068");
    return;
  }
  GuestCalls g(ctx, base);
  if (const uint32_t t = SideTable(g); t && given)
    REX_STORE_U8_C(t + 44, uint8_t(REX_LOAD_U8(t + 44) + given));
}
// The screen's messages (one of them writes the rows' data and controllers back without sub_82BBE068).
REX_HOOK_RAW(sub_82BBEC28) {
  const uint32_t screen = ctx.r3.u32, id = REX_LOAD_U32(ctx.r4.u32 + 4);
  __imp__sub_82BBEC28(ctx, base);
  if (id == 0x01081003u)
    ApplyExtraRows(ctx, base, screen);
}

// ---- the screen's rules that count its rows ----
//
// "Normal" has no limit. "Role Control" (LB / RB; the byte at screen + 114) has three roles a side (the match table's 2 x 3
// bytes at +141), so three users a side, and the screen's own functions count rows 1-4 only: the same rules over all
// eight. The game also hides the rows past six connected pads in that mode (+121): not done, they stay in the middle.
REX_EXTERN(__imp__sub_82BBD8B8);
REX_EXTERN(__imp__sub_82BBC7A8);
REX_EXTERN(__imp__sub_82BBC8E0);
REX_EXTERN(__imp__sub_82BBC650);
REX_EXTERN(__imp__sub_82CA6528);
REX_EXTERN(__imp__sub_82CA6F80);
REX_EXTERN(__imp__sub_82CA6BB8);
REX_EXTERN(__imp__sub_82CA6C40);
REX_EXTERN(__imp__sub_831E53D0);
namespace {
constexpr int kRolesASide = 3;
uint32_t SidesRow(uint8_t* base, int r) {
  return r < 4 ? REX_LOAD_U32(g_sides.screen + 96 + 4 * r) : g_sides.row[r - 4];
}
// The connected users in one column (0 HOME, 2 AWAY).
int UsersInColumn(uint8_t* base, uint32_t column) {
  int n = 0;
  for (int r = 0; r < 8; ++r)
    n += REX_LOAD_U8(SidesRow(base, r) + 96) && REX_LOAD_U32(SidesRow(base, r) + 112) == column;
  return n;
}
}  // namespace
// Too many on a side: the last ones back to the middle (not the main user); 1 when somebody was moved.
REX_HOOK_RAW(sub_82BBD8B8) {
  if (!g_sides.screen || ctx.r3.u32 != g_sides.screen) {
    __imp__sub_82BBD8B8(ctx, base);
    return;
  }
  uint32_t moved = 0;
  const bool roles = REX_LOAD_U8(g_sides.screen + 114) != 0;
  {
    GuestCalls g(ctx, base);
    for (int r = 0; r < 8; ++r)
      REX_STORE_U8(SidesRow(base, r) + 121, 0);
    for (uint32_t column : {0u, 2u})
      for (int r = 7, over = roles ? UsersInColumn(base, column) - kRolesASide : 0; r >= 0 && over > 0; --r) {
        const uint32_t w = SidesRow(base, r);
        if (!REX_LOAD_U8(w + 96) || REX_LOAD_U32(w + 112) != column)
          continue;
        ctx.r3.u64 = w;
        __imp__sub_82CA6528(ctx, base);
        if (ctx.r3.u8 == 1)
          continue;
        ctx.r3.u64 = w;
        __imp__sub_82CA6F80(ctx, base);
        moved = 1;
        --over;
      }
  }
  ctx.r3.u64 = moved;
}
// Is there room on a side (r4: 1 HOME, 2 AWAY) for one more?
REX_HOOK_RAW(sub_82BBC7A8) {
  if (!g_sides.screen || ctx.r3.u32 != g_sides.screen) {
    __imp__sub_82BBC7A8(ctx, base);
    return;
  }
  ctx.r3.u64 = !REX_LOAD_U8(g_sides.screen + 114) || UsersInColumn(base, ctx.r4.u32 == 1 ? 0 : 2) < kRolesASide;
}
// Is a side (r4: 0 HOME, 1 AWAY) full? (the arrows)
REX_HOOK_RAW(sub_82BBC8E0) {
  if (!g_sides.screen || ctx.r3.u32 != g_sides.screen || ctx.r4.u32 > 1) {
    __imp__sub_82BBC8E0(ctx, base);
    return;
  }
  ctx.r3.u64 = REX_LOAD_U8(g_sides.screen + 114) && UsersInColumn(base, ctx.r4.u32 == 0 ? 0 : 2) >= kRolesASide;
}
// What a change of sides resets, for a change by users 5-8 alone (the function looks at rows 1-4).
REX_HOOK_RAW(sub_82BBC650) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_82BBC650(ctx, base);
  if (!screen || screen != g_sides.screen)
    return;
  GuestCalls g(ctx, base);
  bool data = false, sides = false;
  for (uint32_t w : g_sides.row) {
    ctx.r3.u64 = w;
    __imp__sub_82CA6BB8(ctx, base);
    data |= ctx.r3.u8 != 0;
    ctx.r3.u64 = w;
    __imp__sub_82CA6C40(ctx, base);
    sides |= ctx.r3.u8 != 0;
  }
  __imp__sub_831CB940(ctx, base);
  const uint32_t holder = ctx.r3.u32;
  if (data && REX_LOAD_U32(holder + 52))
    REX_STORE_U8(REX_LOAD_U32(holder + 52) + 0x176D8, 0);
  if (sides && !REX_LOAD_U8(screen + 112) && REX_LOAD_U32(holder + 56)) {
    ctx.r3.u64 = REX_LOAD_U32(holder + 56);
    ctx.r4.u64 = 1;
    __imp__sub_831E53D0(ctx, base);
  }
}

// ---- the match's cursors and radar rings ----

// A player's colour (r3 out, r4 the user's index, r5 set for the grey of a footballer nobody steers): the game has six
// and gives white to users 7 and 8. Users 5-8 get their Select Sides colours, a little lighter for the grass.
REX_EXTERN(__imp__sub_83A22878);
REX_HOOK_RAW(sub_83A22878) {
  // The game's packing (sub_82D56500): red, green, blue, alpha from the top byte down. 0: the game's own colour.
  constexpr auto rgb = [](uint32_t r, uint32_t g, uint32_t b) { return r << 24 | g << 16 | b << 8 | 0xFFu; };
  static constexpr uint32_t kColour[8] = {0, rgb(240, 42, 56), 0, 0, rgb(46, 116, 255), rgb(255, 53, 219), rgb(255, 138, 0),
                                          rgb(160, 64, 245)};
  const uint32_t user = ctx.r4.u32 & 0xFF, out = ctx.r3.u32;
  if (user > 7 || !kColour[user] || (ctx.r5.u32 & 0xFF) || !SidesEight()) {
    __imp__sub_83A22878(ctx, base);
    return;
  }
  REX_STORE_U32(out, kColour[user]);
}

// ---- diagnostics of the match (pes18_diag_sides): its human slots and each controller's input ----

namespace {
std::atomic<uint32_t> g_match_humans{0};
}
// The match engine's setup of its 24 human slots (r4: 128 bytes each).
REX_HOOK_RAW(sub_83951020) {
  const uint32_t humans = ctx.r4.u32;
  __imp__sub_83951020(ctx, base);
  if (SidesDiag() && humans && g_match_humans.exchange(humans) != humans)
    REXLOG_INFO("[pes18 match] human slots at {:08X}", humans);
}
// A frame's input of one controller (r3 the inputs: 2004 bytes each, a ring of 20-byte frames, its index at +2000; an
// enabled byte each at +48096; r4 the controller): once a second, the buttons each has pressed and its stick's reach.
// THE COMMAND CONFIGURATION (2026-12-23). The match looks up the face and shoulder actions through each user's saved Command Configuration:
// 18 bytes a user, the type at +1 (0 Type 1, 1 Type 2, 2 the user's own: the function of each of 8 buttons at +2 attacking, +10 defending).
// Actions 12/16 through ball, 13/17 lofted pass, 14/18 low pass, 15/19 shoot (attacking / defending).
// v0.92.0 turned the buttons under it, so a user with an own configuration (the Switch's player 1: bottom passes, left shoots already, the
// buttons by letter) had them turned twice. A user with a sideways Joy-Con is read with
// Type 1, in a copy: the saved one stays as it is, for the same user's other controllers.
REXCVAR_DEFINE_STRING(pes18_test_command_config, "", "PES18/Input",
                      "Test only: every user's Command Configuration in a match, bytes +1 to +17 in hex (type, 8 attacking, 8 defending)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_82A8EC70);
REX_EXTERN(__imp__sub_82A8E7A8);
REX_HOOK_RAW(sub_82A8EC70) {
  const uint32_t inputs = ctx.r3.u32, c = ctx.r4.u32, config = inputs + 48104 + 18 * c;
  if (c == 0)
    pes18::ControllersMatchBeat();
#line 1024  // pgo_keep_lines
  static const std::string test = REXCVAR_GET(pes18_test_command_config);
  if (c < 8 && test.size() == 34) [[unlikely]]
    for (uint32_t i = 0; i < 17; ++i)
      REX_STORE_U8(config + 1 + i, uint8_t(std::strtoul(test.substr(2 * i, 2).c_str(), nullptr, 16)));
  // 2026-12-26: only a sideways Joy-Con is read as Type 1; any other controller keeps its user's own configuration.
  if (c < 8 && ((Pes18SidewaysMapped() & Pes18SinglesNow()) >> c & 1) && REX_LOAD_U8(inputs + 48096 + c)) {
#line 1029  // pgo_keep_lines
    const uint32_t sp = ctx.r1.u32;
    REX_STORE_U32(sp - 48, sp);  // a frame with the copy
    for (uint32_t i = 0; i < 18; ++i)
      REX_STORE_U8(sp - 32 + i, i == 1 ? uint8_t(0) : REX_LOAD_U8(config + i));
    ctx.r1.u64 = sp - 48;
    ctx.r3.u64 = inputs + 2004 * c;
    ctx.r5.u64 = sp - 32;
    __imp__sub_82A8E7A8(ctx, base);  // what the game's function goes on to, with its own configuration
    ctx.r1.u64 = sp;
  } else {
    __imp__sub_82A8EC70(ctx, base);
  }
  // The match's own confirm and back (actions 2 and 3: a help window, a replay) come from the low and the lofted pass button: with the
  // faces of a sideways Joy-Con turned they are put back, right confirms and bottom goes back as in the menus.
  if (c < 8 && ((Pes18SidewaysMapped() >> c) & 1) && REX_LOAD_U8(inputs + 48096 + c)) {
    const uint32_t ring = inputs + 2004 * c, at = ring + 20 * REX_LOAD_U32(ring + 2000), was = REX_LOAD_U32(at);
    REX_STORE_U32(at, (was & ~0xCu) | ((was & 4u) << 1) | ((was & 8u) >> 1));
  }
  if (!SidesDiag() || c >= 8)
    return;
  static std::array<std::string, 8> configs;
  std::string now;
  for (uint32_t i = 0; i < 18; ++i)
    now += fmt::format("{:02X}", REX_LOAD_U8(config + i));
  if (now != configs[c]) {
    configs[c] = now;
    REXLOG_INFO("[pes18 match] Command Configuration of user {}: {}", c + 1, now);
    std::string tables;  // the game's two fixed types: 8 attacking, 8 defending
    for (uint32_t i = 0; i < 32; ++i)
      tables += fmt::format("{}{:02X}", i % 8 ? "" : " ", REX_LOAD_U8(0x820598E0u + i));
    REXLOG_INFO("[pes18 match] the fixed types:{}", tables);
  }
  static uint32_t pressed[8] = {}, frames[8] = {};
  static float reach[8] = {};
  static int64_t next = 0;
  if (REX_LOAD_U8(inputs + 48096 + c)) {
    const uint32_t ring = inputs + 2004 * c, at = ring + 20 * REX_LOAD_U32(ring + 2000);
    ++frames[c];
    pressed[c] |= REX_LOAD_U32(at);
    for (int i = 1; i < 5; ++i)
      if (const float f = std::fabs(std::bit_cast<float>(uint32_t(REX_LOAD_U32(at + 4 * i)))); f < 1000.f)
        reach[c] = std::max(reach[c], f);
  }
  if (c != 7 || SidesNowMs() < next)
    return;
  next = SidesNowMs() + 1000;
  std::string in, slots;
  for (int i = 0; i < 8; ++i) {
    in += fmt::format(" {}:{}/{:X}/{:.2f}", i + 1, frames[i], pressed[i], reach[i]);
    frames[i] = pressed[i] = 0;
    reach[i] = 0.f;
  }
  if (const uint32_t h = g_match_humans.load())
    for (uint32_t u = 0; u < 8; ++u)
      slots += fmt::format(" {}:[side {} pad {} player {} data {}]", u + 1, REX_LOAD_U8(h + 128 * u),
                           int32_t(REX_LOAD_U32(h + 128 * u + 8)), int32_t(REX_LOAD_U32(h + 128 * u + 12)),
                           int32_t(REX_LOAD_U32(h + 128 * u + 88)));
  REXLOG_INFO("[pes18 match] input (frames/buttons/reach){} | slots{}", in, slots);
}

// The motors the game sets (r3 the user, r4 two halfwords): each user's strongest so far, when it grows.
REX_EXTERN(__imp__sub_8339EFC0);
REX_HOOK_RAW(sub_8339EFC0) {
  if (SidesDiag() && ctx.r3.u32 < 8 && ctx.r4.u32) {
    static std::atomic<uint32_t> most[8];
    const uint32_t user = ctx.r3.u32, a = REX_LOAD_U16(ctx.r4.u32), b = REX_LOAD_U16(ctx.r4.u32 + 2);
    if (a + b > most[user].load()) {
      most[user] = a + b;
      REXLOG_INFO("[pes18 match] vibration of user {}: {} {}", user + 1, a, b);
    }
  }
  __imp__sub_8339EFC0(ctx, base);
}

// ---- the eight-pad test driver ----

namespace {
struct TestPress {
  uint32_t user;
  double at, hold;
  uint16_t buttons;
  int axis;  // -1 none, 0 left x, 1 left y, 2 left trigger, 3 right trigger
  int value;
};
}  // namespace

void Pes18StartTestPads() {
  const std::string script = REXCVAR_GET(pes18_test_pads);
  if (script.empty())
    return;
  static const struct { const char* name; uint16_t bits; int axis, value; } kNames[] = {
      {"UP", 1, -1, 0},      {"DOWN", 2, -1, 0},    {"LEFT", 4, -1, 0},   {"RIGHT", 8, -1, 0},  {"START", 0x10, -1, 0},
      {"BACK", 0x20, -1, 0}, {"LB", 0x100, -1, 0},  {"RB", 0x200, -1, 0}, {"A", 0x1000, -1, 0}, {"B", 0x2000, -1, 0},
      {"X", 0x4000, -1, 0},  {"Y", 0x8000, -1, 0},  {"LSLEFT", 0, 0, -32767}, {"LSRIGHT", 0, 0, 32767},
      {"LSDOWN", 0, 1, -32767}, {"LSUP", 0, 1, 32767}, {"LT", 0, 2, 255}, {"RT", 0, 3, 255}};
  auto presses = std::make_shared<std::vector<TestPress>>();
  for (size_t at = 0; at < script.size();) {
    const size_t end = std::min(script.find(',', at), script.size());
    const std::string item = script.substr(at, end - at);
    at = end + 1;
    const size_t a = item.find('@'), c = item.find(':');
    if (a == std::string::npos || c == std::string::npos || c < a)
      continue;
    const size_t h = item.find('@', c);
    const std::string name = item.substr(c + 1, h == std::string::npos ? std::string::npos : h - c - 1);
    for (const auto& k : kNames)
      if (name == k.name)
        presses->push_back({uint32_t(std::atoi(item.c_str())) - 1, std::atof(item.c_str() + a + 1),
                            h == std::string::npos ? 0.2 : std::atof(item.c_str() + h + 1), k.bits, k.axis, k.value});
  }
  REXLOG_INFO("[pes18 pads] {} scripted presses", presses->size());
  rex::input::SetStateFilter([presses](uint32_t user, rex::input::X_INPUT_STATE* state) {
    static const auto t0 = std::chrono::steady_clock::now();
    static std::atomic<uint32_t> packet{100};
    if (user < 8)
      ++g_test_reads[user];
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    for (const TestPress& p : *presses) {
      if (p.user != user || now < p.at || now > p.at + p.hold + 0.1)
        continue;
      state->packet_number = ++packet;  // pressed, or just let go
      if (now >= p.at + p.hold)
        continue;
      if (user < 8)
        ++g_test_held[user];
      state->gamepad.buttons = uint16_t(state->gamepad.buttons | p.buttons);
      if (p.axis == 0) state->gamepad.thumb_lx = int16_t(p.value);
      if (p.axis == 1) state->gamepad.thumb_ly = int16_t(p.value);
      if (p.axis == 2) state->gamepad.left_trigger = uint8_t(p.value);
      if (p.axis == 3) state->gamepad.right_trigger = uint8_t(p.value);
    }
  });
}

