// Testes do núcleo (rodam no PC): g++ -std=c++20 ... ; veja tests/run.sh
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "engine.hpp"
#include "png.hpp"
#include "project_io.hpp"
#include "brush_dynamics.hpp"

using namespace pd;
static int g_fail = 0, g_run = 0;
#define CHECK(c) do { ++g_run; if (!(c)) { ++g_fail; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

static void testBrushDynamics() {
  std::array<float, 5> identity{{0.0f, 0.25f, 0.5f, 0.75f, 1.0f}};
  CHECK(near(evaluateBrushCurve(identity, 0.0f), 0.0f));
  CHECK(near(evaluateBrushCurve(identity, 0.5f), 0.5f));
  CHECK(near(evaluateBrushCurve(identity, 1.0f), 1.0f));

  BrushDynamics dynamics;
  auto& size = dynamics.targets[std::size_t(BrushDynamicTarget::Size)];
  size.enabled = true;
  size.sensors[0].enabled = true;
  size.sensors[0].sensor = BrushDynamicSensor::Pressure;
  size.sensors[0].curve = identity;
  BrushDynamicInput input;
  input.pressure = 0.0f;
  BrushDabModifiers low = evaluateBrushDynamics(dynamics, input);
  input.pressure = 1.0f;
  BrushDabModifiers high = evaluateBrushDynamics(dynamics, input);
  CHECK(low.size < high.size);
  CHECK(near(high.size, 2.0f, 0.02f));

  auto& opacity = dynamics.targets[std::size_t(BrushDynamicTarget::Opacity)];
  opacity.enabled = true;
  opacity.sensors[0].enabled = true;
  opacity.sensors[0].sensor = BrushDynamicSensor::Speed;
  opacity.sensors[0].curve = identity;
  input.speed = 0.0f;
  const auto slow = evaluateBrushDynamics(dynamics, input);
  input.speed = 1.0f;
  const auto fast = evaluateBrushDynamics(dynamics, input);
  CHECK(slow.opacity < fast.opacity);

  const auto neutral = evaluateBrushDynamics(BrushDynamics{}, input);
  CHECK(near(neutral.size, 1.0f) && near(neutral.opacity, 1.0f) &&
        near(neutral.angle, 0.0f) && near(neutral.spacing, 1.0f) && near(neutral.scatter, 0.0f));
}

static void testMathEasing() {
  Mat3 m = Mat3::translate({10, 5}) * Mat3::rotate(0.7f) * Mat3::scale(2, 3);
  Vec2 p{4, -2}, q = m.inverse().apply(m.apply(p));
  CHECK(near(q.x, p.x) && near(q.y, p.y));
  CHECK(near(applyEasing(Easing::Linear, 0.3f), 0.3f));
  CHECK(applyEasing(Easing::EaseIn, 0.5f) < 0.5f);
  CHECK(applyEasing(Easing::EaseOut, 0.5f) > 0.5f);
  CHECK(near(applyEasing(Easing::EaseInOut, 0.5f), 0.5f));
}

static void testKeyframes() {
  KeyTrack t{KeyKind::MoveScale, {}};
  t.set(10, {100, 0, 1, 1, 0}, Easing::Linear);
  t.set(0, {0, 0, 1, 1, 0}, Easing::Linear);
  CHECK(t.keys.size() == 2 && t.keys[0].frame == 0);
  CHECK(near(t.eval(5)[0], 50));
  CHECK(near(t.eval(-4)[0], 0) && near(t.eval(99)[0], 100));
  t.keys[0].ease = Easing::EaseIn;
  CHECK(t.eval(5)[0] < 50);
  t.reverse(0, 10);
  CHECK(near(t.eval(0)[0], 100) && near(t.eval(10)[0], 0));
  CHECK(t.remove(0) && t.keys.size() == 1);
}

static void testBrush() {
  Bitmap bm(512, 512);
  BrushParams p; p.size = 20; p.opacity = 0.5f; p.hardness = 1; p.smoothing = 0;
  Stroke s(bm, p);
  for (int i = 0; i <= 40; ++i) s.add({50.f + i * 8, 100.f}, 1.0f);
  s.finish();
  std::uint8_t px[4];
  bm.getPixel(150, 100, px);
  CHECK(px[3] > 100 && px[3] <= 130);        // opacidade do traço não acumula (≈ 0.5 * 255)
  bm.getPixel(150, 160, px);
  CHECK(px[3] == 0);
  auto deltas = s.takeDeltas();
  CHECK(!deltas.empty());
  Movie m; m.width = m.height = 512;
  Id art = m.newArt();
  Bitmap& b2 = *m.art(art);
  TileCmd cmd(art, deltas);
  cmd.redo(m);
  b2.getPixel(150, 100, px);
  CHECK(px[3] > 100);
  cmd.undo(m);
  b2.getPixel(150, 100, px);
  CHECK(px[3] == 0 && b2.empty());

  Stroke e(bm, BrushParams{BrushKind::Erase, 40, 1, 1, 0.1f, 0, 0, 0});
  Stroke s2(bm, p); (void)s2;
  e.add({150, 100}, 1); e.finish();
  bm.getPixel(150, 100, px);
  CHECK(px[3] == 0);
}

static void testRopeStabilizer() {
  RopeStabilizer direct;
  direct.reset({0.0f, 10.0f}, 0.25f);
  const auto raw = direct.update({12.0f, 14.0f}, 0.75f, 1.0f / 60.0f, 0.0f, 24.0f);
  CHECK(near(raw.position.x, 12.0f) && near(raw.position.y, 14.0f));
  CHECK(near(raw.pressure, 0.75f));

  RopeStabilizer rope;
  rope.reset({0.0f, 100.0f}, 0.35f);
  float inputEnergy = 0.0f;
  float filteredEnergy = 0.0f;
  for (int i = 1; i <= 160; ++i) {
    const float noise = std::sin(float(i) * 1.73f) * 3.0f;
    inputEnergy += noise * noise;
    const auto out = rope.update({float(i) * 2.0f, 100.0f + noise},
                                 0.35f, 1.0f / 60.0f, 1.0f, 20.0f);
    const float filteredNoise = out.position.y - 100.0f;
    filteredEnergy += filteredNoise * filteredNoise;
  }
  CHECK(filteredEnergy < inputEnergy * 0.55f);

  const auto pressure = rope.update({322.0f, 100.0f}, 1.0f,
                                    1.0f / 60.0f, 1.0f, 20.0f);
  CHECK(pressure.pressure > 0.35f && pressure.pressure < 1.0f);
}

static void testBrushRopeEndpoint() {
  Bitmap bm(256, 128);
  BrushParams params;
  params.size = 12.0f;
  params.opacity = 1.0f;
  params.hardness = 1.0f;
  params.smoothing = 1.0f;
  params.stabilizer = StabilizerMode::Smoothing;
  Stroke stroke(bm, params);
  stroke.add({20.0f, 64.0f}, 1.0f);
  for (int i = 1; i <= 40; ++i) {
    const float y = 64.0f + std::sin(float(i) * 1.73f) * 2.0f;
    stroke.add({20.0f + float(i) * 4.0f, y}, 1.0f, 1.0f / 60.0f);
  }
  stroke.finish();
  std::uint8_t pixel[4]{};
  bm.getPixel(180, 64, pixel);
  CHECK(pixel[3] > 0);  // final dab reaches the actual pointer-up point
}

static void testBrushPreview() {
  for (int preset = 0; preset < int(BrushPreset::SoftEraser); ++preset) {
    const auto pixels = renderBrushPreview(preset, 120, 32);
    CHECK(pixels.size() == 120u * 32u);
    bool hasInk = false;
    for (std::uint32_t pixel : pixels) {
      if ((pixel >> 24) != 0) { hasInk = true; break; }
    }
    CHECK(hasInk);
  }
}

static void testEdit() {
  Movie m; m.fps = 12;
  Id tr = addTrack(m);
  Id fb = addFlipbook(m, tr, 0, 0);
  Content& c = *findContent(m, fb);
  CHECK(c.dur == 1 && c.ftracks.size() == 1 && c.ftracks[0].frames.empty());
  CHECK(addFlipbook(m, tr, 0, 0) == 0);  // sobreposição no mesmo início
  int t = addFrame(m, c, 0, 0);          // célula vazia -> cria aqui
  CHECK(t == 0 && c.ftracks[0].frames.size() == 1);
  t = addFrame(m, c, 0, 0);              // frame existente -> insere depois
  CHECK(t == 1 && c.ftracks[0].frames.size() == 2);
  setFrameDuration(c, 0, 1, 4);
  CHECK(frameAt(c.ftracks[0], 4) != nullptr);
  CHECK(splitFrame(m, c, 0, 3) && c.ftracks[0].frames.size() == 3);
  const int durationBeforeDuplicate = c.dur;
  t = duplicateFrame(m, c, 0, 0);
  CHECK(t == 1 && c.ftracks[0].frames.size() == 4 && c.ftracks[0].frames[1].art != c.ftracks[0].frames[0].art);
  CHECK(c.dur == durationBeforeDuplicate + 1);
  const Id firstArt = c.ftracks[0].frames[0].art;
  CHECK(flipFrames(c, 0, 0, 100) && c.ftracks[0].frames.back().art == firstArt);
  CHECK(deleteFrame(c, 0, 0));
  CHECK(c.dur == 4);  // apagar a exposição de dois frames reduz a duração em dois
  Id right = splitContent(m, fb, 3);
  CHECK(right != 0 && findContent(m, fb)->dur == 3 && findContent(m, right)->start == 3);
  CHECK(moveContent(m, right, 30, tr) && findContent(m, right)->start == 30);
  CHECK(!moveContent(m, right, 2, tr));  // sobrepõe o clip anterior
  Id dup = duplicateContent(m, fb);
  CHECK(dup != 0 && findContent(m, dup)->start >= findContent(m, fb)->end());
  CHECK(deleteContent(m, dup));
}

static void testPerform() {
  Movie m; Id tr = addTrack(m); Content& c = *findContent(m, addFlipbook(m, tr, 0, 12));
  PerformRecorder rec;
  c.ensureKeyTrack(KeyKind::MoveScale).set(3, {999, 0, 1, 1, 0}, Easing::Linear);  // será sobrescrita
  rec.begin(c, 0, 0.5f);
  for (int f = 0; f < 30; ++f) rec.sample(f, {float(f * 10), 0, 1, 1, 0});
  rec.end();
  const KeyTrack* kt = c.keyTrack(KeyKind::MoveScale);
  CHECK(kt && kt->keys.size() == 30 && c.dur == 30);
  CHECK(kt->eval(3)[0] < 999 && kt->eval(29)[0] < 290);  // filtro de movimento atrasa o valor
}

static void testIo() {
  Movie m; m.name = "T"; Id tr = addTrack(m); Content& c = *findContent(m, addFlipbook(m, tr, 0, 0));
  addFrame(m, c, 0, 0);
  Bitmap& bm = *m.art(c.ftracks[0].frames[0].art);
  BrushParams p; Stroke s(bm, p); s.add({100, 100}, 1); s.add({300, 200}, 1); s.finish();
  c.ensureKeyTrack(KeyKind::Opacity).set(2, {0.5f}, Easing::EaseOut);
  m.s.audioClips.push_back(AudioClip{m.newId(), "voice.wav", "/tmp/voice.wav", 12, 48, 0.75f});
  auto bytes = serializeMovie(m);
  Movie r;
  CHECK(deserializeMovie(bytes.data(), bytes.size(), r));
  CHECK(r.name == "T" && r.s.tracks.size() == 1);
  const Content& rc = r.s.tracks[0].contents[0];
  CHECK(rc.ftracks[0].frames.size() == 1 && rc.keys.size() == 1 && rc.keys[0].keys[0].ease == Easing::EaseOut);
  CHECK(r.s.audioClips.size() == 1 && r.s.audioClips[0].name == "voice.wav" && r.s.audioClips[0].start == 12);
  CHECK(r.duration() >= 60);
  std::uint8_t a[4], b[4];
  bm.getPixel(100, 100, a);
  r.art(rc.ftracks[0].frames[0].art)->getPixel(100, 100, b);
  CHECK(std::memcmp(a, b, 4) == 0 && a[3] > 0);
  bytes[10] ^= 0xFF; bytes.resize(bytes.size() / 2);
  Movie bad; CHECK(!deserializeMovie(bytes.data(), bytes.size(), bad));
}

static void testEngine() {
  const std::string dir = "/tmp/pd_engine_test";
  std::filesystem::remove_all(dir);
  Engine e(dir);
  e.setSurface(1000, 700);
  const std::string path = e.createMovie("Teste", 640, 360, 12, true);
  CHECK(std::filesystem::exists(path));
  std::string st = e.stateJson();
  CHECK(st.find("\"Flipbook\"") != std::string::npos);
  Id cid = 0;
  e.withMovie([&](Movie& m) { cid = m.s.tracks[0].contents[0].id; });
  CHECK(e.command("enterDraw", "", {double(cid)}));
  CHECK(e.command("brushSize", "", {30}));
  CHECK(e.command("audioAdd", "/tmp/test-audio.wav", {24, 36}));
  CHECK(e.stateJson().find("\"audio\":[{") != std::string::npos);
  Id audioId = 0;
  e.withMovie([&](Movie& m) { audioId = m.s.audioClips.back().id; });
  CHECK(e.command("audioMove", "", {double(audioId), 30}));
  CHECK(e.command("audioGain", "", {double(audioId), 0.5}));
  CHECK(e.command("audioDelete", "", {double(audioId)}));
  CHECK(e.command("color", "", {double(0xFFFF0000u)}));
  // desenha um traço em uma célula vazia: cria o quadro automaticamente
  e.touch({0, 0, 500, 350, 1, 2});
  for (int i = 1; i <= 20; ++i) e.touch({1, 0, 500.f + i * 6, 350.f, 0.8f, 2});
  e.touch({2, 0, 620, 350, 0.8f, 2});
  bool painted = false;
  e.withMovie([&](Movie& m) { const Frame& f = m.s.tracks[0].contents[0].ftracks[0].frames[0]; painted = !m.art(f.art)->empty(); });
  CHECK(painted);
  CHECK(e.stateJson().find("\"canUndo\":true") != std::string::npos);
  CHECK(e.command("undo", "", {}));
  e.withMovie([&](Movie& m) { CHECK(m.s.tracks[0].contents[0].ftracks[0].frames.empty()); });
  CHECK(e.command("redo", "", {}));
  e.withMovie([&](Movie& m) { CHECK(!m.s.tracks[0].contents[0].ftracks[0].frames.empty()); });
  // novo quadro + duplicar + reprodução
  CHECK(e.command("addFrame", "", {}));
  CHECK(e.command("dupFrame", "", {}));
  CHECK(e.drawLocalFrame() == 2);
  CHECK(e.command("delFrame", "", {}));
  CHECK(e.drawLocalFrame() == 1);
  e.withMovie([&](Movie& m) { CHECK(m.s.tracks[0].contents[0].ftracks[0].frames.size() == 2); });
  CHECK(e.command("exitDraw", "", {}));
  CHECK(e.command("play", "", {1}));
  for (int i = 0; i < 10; ++i) e.tick(0.05);
  CHECK(e.playheadFrame() > 0);
  CHECK(e.command("play", "", {0}));
  // keyframes
  CHECK(e.command("selectContent", "", {double(cid)}));
  CHECK(e.command("seek", "", {0}));
  CHECK(e.command("keyAdd", "", {0}));
  CHECK(e.command("seek", "", {8}));
  CHECK(e.command("keySet", "", {0, -1, 200, 50, 1.5, 1.5, 0.3}));
  CHECK(e.command("keyEaseAll", "", {0, 1}));
  CHECK(e.stateJson().find("\"keys\":[{\"kind\":0") != std::string::npos);
  // modo Perform: grava movimento enquanto o dedo está na tela
  CHECK(e.command("mode", "", {1}));
  CHECK(e.command("seek", "", {0}));
  e.touch({0, 7, 500, 350, 1, 1});
  for (int i = 0; i < 6; ++i) { e.tick(1.0 / 12.0); e.touch({1, 7, 500.f + i * 20, 350, 1, 1}); }
  e.touch({2, 7, 600, 350, 1, 1});
  CHECK(e.playheadFrame() >= 5);
  CHECK(!e.isPlaying());
  // miniatura e exportação
  Id art = 0;
  e.withMovie([&](Movie& m) { art = m.s.tracks[0].contents[0].ftracks[0].frames[0].art; });
  auto th = e.thumbnail(art, 48);
  CHECK(!th.empty());
  CHECK(e.exportPngSequence(dir + "/png"));
  CHECK(std::filesystem::exists(dir + "/png/frame_0001.png"));
  CHECK(e.saveMovie());
  Engine e2(dir);
  CHECK(e2.openMovie(path));
  CHECK(e2.stateJson().find("\"Teste\"") != std::string::npos);
  CHECK(e2.listMoviesJson().find("Teste") != std::string::npos);
  e.closeMovie();
}

int main() {
  testBrushDynamics(); testMathEasing(); testKeyframes(); testBrush(); testRopeStabilizer(); testBrushRopeEndpoint(); testBrushPreview(); testEdit(); testPerform(); testIo(); testEngine();
  std::printf("%d verificações, %d falhas\n", g_run, g_fail);
  return g_fail ? 1 : 0;
}
