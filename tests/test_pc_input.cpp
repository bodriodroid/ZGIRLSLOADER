// test_pc_input.cpp - the desktop bindings and video options (src/core/pc_input.*): the defaults are the loader's old fixed keys, rebinding moves a
// key between actions, the file round-trips, a damaged file keeps the defaults of the broken lines, the pad reads buttons and stick directions.
#include <cstdio>
#include <initializer_list>
#include <map>
#include <string>

#include "fight.h"
#include "zloc.h"
#include "pc_input.h"

using namespace zengine;

namespace {
int failures = 0;
#define CHECK(c)                                                                \
    do {                                                                        \
        if (!(c)) {                                                             \
            ++failures;                                                         \
            std::printf("FAIL line %d: %s\n", __LINE__, #c);                    \
        }                                                                       \
    } while (0)

uint16_t keys(const pcin::Config& c, int player, std::initializer_list<int> down) {
    uint8_t ks[pcin::sc::kMax] = {0};
    for (int k : down) ks[k] = 1;
    return pcin::heldFromKeys(c, player, ks, pcin::sc::kMax);
}
}  // namespace

int main() {
    using namespace pcin;

    // the action bits are the fight's button bits
    CHECK((1u << kUp) == fight::kUp && (1u << kDown) == fight::kDown && (1u << kLeft) == fight::kLeft && (1u << kRight) == fight::kRight);
    CHECK((1u << kLP) == fight::kLP && (1u << kMP) == fight::kMP && (1u << kHP) == fight::kHP);
    CHECK((1u << kLK) == fight::kLK && (1u << kMK) == fight::kMK && (1u << kHK) == fight::kHK && (1u << kStart) == fight::kStart);

    // defaults = what play.cpp had hard-wired
    const Config d = defaults();
    CHECK(keys(d, 0, {sc::A}) == fight::kLeft && keys(d, 0, {sc::D}) == fight::kRight && keys(d, 0, {sc::W}) == fight::kUp && keys(d, 0, {sc::S}) == fight::kDown);
    CHECK(keys(d, 0, {sc::J, sc::K, sc::L}) == (fight::kLP | fight::kMP | fight::kHP));
    CHECK(keys(d, 0, {sc::U, sc::I, sc::O}) == (fight::kLK | fight::kMK | fight::kHK));
    CHECK(keys(d, 0, {sc::Return}) == fight::kStart && keys(d, 0, {sc::Space}) == fight::kStart && keys(d, 0, {sc::R}) == fight::kStart);
    CHECK(keys(d, 1, {sc::Left}) == fight::kLeft && keys(d, 1, {sc::Up}) == fight::kUp);
    CHECK(keys(d, 1, {sc::N1}) == fight::kLP && keys(d, 1, {sc::KP6}) == fight::kHK && keys(d, 1, {sc::N4, sc::N5}) == (fight::kLK | fight::kMK));
    CHECK(keys(d, 1, {sc::J}) == 0 && keys(d, 0, {sc::N1}) == 0);   // each player only hears its own keys
    CHECK(keys(d, 0, {}) == 0);
    {
        uint8_t ks[4] = {1, 1, 1, 1};
        CHECK(heldFromKeys(d, 0, nullptr, 0) == 0);
        CHECK(heldFromKeys(d, 0, ks, 4) == 0);   // a key table shorter than the scancode is never read past its end
    }

    // rebinding: a key drives one action; taking it moves it
    Config c = defaults();
    CHECK(setKey(c, 0, kLP, 0, sc::N1) == -1);              // a free key
    CHECK(keys(c, 0, {sc::N1}) == fight::kLP && keys(c, 0, {sc::J}) == 0);
    CHECK(setKey(c, 0, kMP, 0, sc::N1) == kLP);             // taken from Light Punch
    CHECK(keys(c, 0, {sc::N1}) == fight::kMP);
    CHECK(c.player[0].key[kLP][0] == sc::kNone && c.player[0].key[kMP][0] == sc::N1);
    CHECK(setKey(c, 0, kMP, 1, sc::N1) == -1);              // the same action, another slot: the old slot is emptied, the key still drives it
    CHECK(c.player[0].key[kMP][0] == sc::kNone && c.player[0].key[kMP][1] == sc::N1 && keys(c, 0, {sc::N1}) == fight::kMP);
    CHECK(setKey(c, 0, kHK, 0, sc::Escape) == -2 && setKey(c, 0, kHK, 0, sc::F11) == -2 && setKey(c, 0, kHK, 0, 0) == -2 && setKey(c, 0, kHK, 0, 999) == -2);
    CHECK(c.player[0].key[kHK][0] == sc::O);                // refused: unchanged
    {
        Config c2 = defaults();                             // players are independent
        CHECK(setKey(c2, 1, kLP, 0, sc::J) == -1);
        CHECK(keys(c2, 0, {sc::J}) == fight::kLP && keys(c2, 1, {sc::J}) == fight::kLP);
    }
    clearKey(c, 0, kHK, 0);
    CHECK(keys(c, 0, {sc::O}) == 0);
    restoreKeys(c, 0);
    CHECK(keys(c, 0, {sc::J}) == fight::kLP && keys(c, 0, {sc::N1}) == 0);
    CHECK(c.player[1].key[kLP][0] == sc::N1);               // restoring player 1 leaves player 2 alone

    // the pad: buttons and stick directions
    PadSample s;
    CHECK(heldFromPad(d, 0, s) == 0);
    s.buttons = (1u << 0) | (1u << 10);                     // A + R1
    CHECK(heldFromPad(d, 0, s) == (fight::kLP | fight::kHK));
    s = PadSample{};
    s.buttons = 1u << 13;                                   // dpad left
    CHECK(heldFromPad(d, 0, s) == fight::kLeft);
    s = PadSample{};
    s.axis[0] = 20000;                                      // left stick right
    CHECK(heldFromPad(d, 0, s) == fight::kRight);
    s.axis[0] = 5000;                                       // inside the dead zone
    CHECK(heldFromPad(d, 0, s) == 0);
    s.axis[0] = -20000;
    s.axis[1] = 20000;                                      // left + down
    CHECK(heldFromPad(d, 0, s) == (fight::kLeft | fight::kDown));
    Config p = defaults();
    CHECK(setPad(p, 0, kLK, 0, axisBind(5, true)) == -1);   // right trigger -> Light Kick (it was free)
    s = PadSample{};
    s.axis[5] = 30000;
    CHECK((heldFromPad(p, 0, s) & fight::kLK) != 0);
    s.axis[5] = 100;
    CHECK((heldFromPad(p, 0, s) & fight::kLK) == 0);
    CHECK(setPad(p, 0, kHP, 0, 1) == kMP);                  // B moves from Medium Punch to Heavy Punch
    CHECK(setPad(p, 0, kHP, 0, 99) == -2 && setPad(p, 0, kHP, 0, -1) == -2);
    p.axisThreshold = 6000;
    s = PadSample{};
    s.axis[0] = 7000;
    CHECK(heldFromPad(p, 0, s) == fight::kRight);
    CHECK(padBindName(0) == "A" && padBindName(axisBind(0, false)) == "LStick left" && padBindName(axisBind(5, true)) == "R2" && padBindName(-1) == "-");

    // the game's own menu rows that ZDroid answers with its own screens
    CHECK(menuTopicOf("ACT_SOMETHING Ajustes de video Ajustes de video") == MenuTopic::Video);
    CHECK(menuTopicOf("videoSTEAM.ini OPT_VIDEO Video Settings") == MenuTopic::Video);
    CHECK(menuTopicOf("Ajustes de vídeo") == MenuTopic::Video);
    CHECK(menuTopicOf("controllersSTEAM.ini Elegir mandos") == MenuTopic::Controllers);
    CHECK(menuTopicOf("ACT_CONTROLLER_SELECT Choose Controllers") == MenuTopic::Controllers);
    CHECK(menuTopicOf("Elegir controlador") == MenuTopic::Controllers && menuTopicOf("USB GAMEPAD") == MenuTopic::Controllers);
    CHECK(menuTopicOf("ACT_MOVELISTS Listas de comandos") == MenuTopic::None);   // "comandos" is not "mandos"
    CHECK(menuTopicOf("ACT_MOVELISTS Command Lists") == MenuTopic::None);
    CHECK(menuTopicOf("ACT_BUTTONCONFIG Controls Controles") == MenuTopic::None);
    CHECK(menuTopicOf("Voice Settings") == MenuTopic::None && menuTopicOf("") == MenuTopic::None);

    // the file
    Config r = defaults();
    setKey(r, 0, kLP, 0, sc::N1);
    setPad(r, 1, kHP, 1, axisBind(4, true));
    r.padId[1] = "030000005e040000ea02000000000000";
    r.axisThreshold = 9000;
    const std::string text = serialize(r);
    Config back;
    CHECK(parse(text, back));
    CHECK(serialize(back) == text);
    CHECK(back.player[0].key[kLP][0] == sc::N1 && back.player[1].pad[kHP][1] == axisBind(4, true) && back.padId[1] == r.padId[1] && back.axisThreshold == 9000);
    // damaged / partial / foreign files keep the defaults of whatever is broken
    CHECK(!parse("", back) && serialize(back) == serialize(defaults()));
    CHECK(parse("garbage\nkey.p1.lp=abc\nkey.p9.lp=5\nkey.p1.nope=5\nkey.p1.mp=13,x,-4\npad.p1.hp=7777\nthreshold=1\n", back));
    CHECK(back.player[0].key[kLP][0] == sc::kNone);   // a line that was read but was not a number: unbound, not a guess
    CHECK(back.player[0].key[kMP][0] == sc::J && back.player[0].key[kMP][1] == sc::kNone);
    CHECK(back.player[0].pad[kHP][0] == kNoPad);
    CHECK(back.axisThreshold == 4000);   // clamped
    CHECK(parse("key.p1.hp=41,58\n", back) && back.player[0].key[kHP][0] == sc::kNone && back.player[0].key[kHP][1] == sc::kNone);   // reserved keys never load

    // names
    zengine::zloc::setLanguage("es");   // the label follows zloc's language
    const std::string lpEs = actionLabel(kLP, true);
    zengine::zloc::setLanguage("en");
    CHECK(std::string(actionId(kHP)) == "hp" && std::string(actionLabel(kStart, false)) == "Start" && lpEs == "Puño débil" && std::string(actionLabel(kLP, false)) == "Light Punch");
    CHECK(std::string(actionId(-5)) == "up" && std::string(actionId(99)) == "start");

    // video
    std::map<std::string, std::string> m;
    auto get = [&](const std::string& k) { auto it = m.find(k); return it == m.end() ? std::string() : it->second; };
    VideoPrefs v = videoFromSettings(get);
    CHECK(!v.fullscreen && v.sizeIndex == 2 && v.vsync && !v.smooth && !v.integerScale && !v.showFps);   // empty settings = the defaults
    m["ZD_PC_DISPLAY"] = "Fullscreen"; m["ZD_PC_WINSIZE"] = "1920x1080"; m["ZD_PC_VSYNC"] = "Off"; m["ZD_PC_FILTER"] = "Smooth"; m["ZD_PC_INTSCALE"] = "On"; m["ZD_PC_FPS"] = "On";
    v = videoFromSettings(get);
    CHECK(v.fullscreen && v.sizeIndex == 4 && !v.vsync && v.smooth && v.integerScale && v.showFps);
    m["ZD_PC_WINSIZE"] = "777x1";
    CHECK(videoFromSettings(get).sizeIndex == 2);
    CHECK(windowSizeText(0) == "640x360" && windowSizeText(99) == windowSizeText(kWindowSizeCount - 1) && windowSizeText(-3) == "640x360");
    CHECK(sizeIndexFitting(1920, 1080) == 4 && sizeIndexFitting(1366, 768) == 2 && sizeIndexFitting(640, 480) == 0 && sizeIndexFitting(100, 100) == 0 && sizeIndexFitting(3840, 2160) == kWindowSizeCount - 1);
    for (int i = 0; i < kWindowSizeCount; ++i) CHECK(kWindowSizes[i].w * 9 == kWindowSizes[i].h * 16);   // every preset is 16:9
    CHECK(VideoPrefs() == VideoPrefs() && VideoPrefs() != v);

    if (failures) {
        std::printf("pc_input: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("pc_input: ok\n");
    return 0;
}
