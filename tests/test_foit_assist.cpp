// test_foit_assist.cpp - the assist moves of a team: the move list in a .foit, the pad input made from a move's command, the lookup by name.
#include <cstdio>
#include <string>
#include <vector>

#include "foit.h"
#include "foit_rt.h"
#include "foit_vm.h"

using namespace zengine;
using namespace zengine::foit;

static int g_fail = 0, g_checks = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        ++g_checks;                                                    \
        if (!(c)) {                                                    \
            ++g_fail;                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);   \
        }                                                              \
    } while (0)

namespace {

Step makeStep(uint8_t dir) {
    Step s;
    s.b0 = dir;
    s.b1 = s.b2 = rt::DirNever;
    return s;
}

// quarter circle forward + a punch: the newest step (index 0) is "forward + LP pressed", then down-forward, then down
Command qcfPunch(uint8_t button, uint8_t request) {
    Command c;
    c.a = 13;
    c.steps = {makeStep(rt::DirRight), makeStep(rt::DirDownRight), makeStep(rt::DirDown)};
    c.steps[0].t[button] = request;
    c.steps[0].flags = 0;
    return c;
}

// feeds the made input to a ring the way the runtime does and asks whether the command matches
bool performs(const Command& cmd, bool facingRight) {
    std::vector<std::pair<uint8_t, uint32_t>> seq;
    if (!rt::synthesizeCommand(cmd, facingRight, seq)) return false;
    rt::InputRing ring;
    ring.reset(64);
    rt::Sample prev;
    for (const auto& d : seq) {
        prev = rt::composeSample(prev, d.first, d.second);
        ring.push(prev);
    }
    vm::Context cx;
    int age = 0, ticks = 0;
    return rt::matchCommand(cmd, ring, 0, facingRight, cx, &age, &ticks);
}

}  // namespace

int main() {
    {   // QCF + LP: both facings produce an input the command accepts; the directions are mirrored when the character faces left
        const Command c = qcfPunch(rt::SlotLP, rt::BtnEdge);
        CHECK(performs(c, true));
        CHECK(performs(c, false));
        std::vector<std::pair<uint8_t, uint32_t>> r, l;
        CHECK(rt::synthesizeCommand(c, true, r) && rt::synthesizeCommand(c, false, l));
        CHECK(r.size() == l.size() && r.size() == 5);   // two ticks for each older step, one for the last
        CHECK(r.front().first == rt::DirDown && l.front().first == rt::DirDown);
        CHECK(r.back().first == rt::DirRight && l.back().first == rt::DirLeft);
        CHECK(r.back().second == (1u << rt::SlotLP));
        CHECK(r.front().second == 0);
    }
    {   // a kick request and a derived one (two punches) both end up as real buttons
        const Command k = qcfPunch(rt::SlotHK, rt::BtnPressed);
        CHECK(performs(k, true));
        Command pp = qcfPunch(rt::SlotPP, rt::BtnPressed);
        std::vector<std::pair<uint8_t, uint32_t>> seq;
        CHECK(rt::synthesizeCommand(pp, true, seq));
        const uint32_t last = seq.back().second;
        CHECK(((last >> 0) & 1u) + ((last >> 1) & 1u) + ((last >> 2) & 1u) == 2);
        CHECK(performs(pp, true));
    }
    {   // a step that can never match makes the command impossible; an empty command too
        Command never = qcfPunch(rt::SlotLP, rt::BtnEdge);
        never.steps[1].b0 = rt::DirNever;
        std::vector<std::pair<uint8_t, uint32_t>> seq;
        CHECK(!rt::synthesizeCommand(never, true, seq));
        CHECK(!rt::synthesizeCommand(Command(), true, seq));
    }
    {   // the lookup: exact name, then name_Assist, then a prefix that is an assist; empty name = the first assist of the list
        Character ch;
        auto add = [&](const char* n) {
            MoveRecord m;
            m.name = n;
            ch.moves.push_back(m);
        };
        add("Annie_sLP");
        add("Annie_DestructionPillar_AssistL");
        add("Annie_CrescentCut_AssistM");
        add("Annie_fMP_Assist");
        CHECK(rt::findAssistMove(ch, "") == 1);
        CHECK(rt::findAssistMove(ch, "Annie_CrescentCut_AssistM") == 2);
        CHECK(rt::findAssistMove(ch, "Annie_fMP") == 3);
        CHECK(rt::findAssistMove(ch, "Annie_DestructionPillar") == 1);
        CHECK(rt::findAssistMove(ch, "Annie_sLP") == 0);
        CHECK(rt::findAssistMove(ch, "Nobody_Else") == -1);
        Character none;
        CHECK(rt::findAssistMove(none, "") == -1);
    }
    std::printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
