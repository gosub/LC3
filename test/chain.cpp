// The modules in a real Rack engine, wired as neighbors, with a simulated
// Launch Control 3 as a MIDI driver: controller messages in, voltages and
// LED / screen messages out.

// A test is a host, not a plugin, so it needs what rack.hpp marks internal;
// these come first, without the guard.
#include <context.hpp>
#include <engine/Engine.hpp>
#undef PRIVATE

#include "../src/LC3.cpp"
#include "../src/LC3Plus.cpp"

#include <cstdio>
#include <map>

Plugin* pluginInstance = nullptr;

void hostInit() {
    contextSet(new Context);
    APP->engine = new engine::Engine;
    APP->engine->setSampleRate(48000.f);
}

// ── simulated controller ─────────────────────────────────────────────────────

struct FakeInput : midi::InputDevice {
    std::string getName() override { return "Launch Control 3 DAW"; }
};

struct FakeDevice : midi::OutputDevice {
    std::string getName() override { return "Launch Control 3 DAW"; }

    bool daw = false;
    int  dawMessages = 0;
    int  badMessages = 0;
    std::map<int, bool> relative;
    std::map<int, int>  leds;       // control index -> 0xRRGGBB, 7 bits each
    std::string text[2];

    void sendMessage(const midi::Message& m) override {
        const std::vector<uint8_t>& b = m.bytes;
        static const std::vector<uint8_t> HEADER = {0xF0, 0, 0x20, 0x29, 2, 0x16};
        if (b.size() == 3 && b[0] == 0x9F && b[1] == 0x0C) {
            daw = b[2] > 0;
            dawMessages++;
        } else if (b.size() == 3 && b[0] == 0xB6) {
            relative[b[1]] = b[2] > 0;
        } else if (b.size() > 8 && std::equal(HEADER.begin(), HEADER.end(), b.begin())
                   && b.back() == 0xF7) {
            for (size_t i = 1; i + 1 < b.size(); i++)
                if (b[i] > 0x7F) badMessages++;
            if (b[6] == 0x01 && b[7] == 0x53 && b.size() == 13)
                leds[b[8]] = b[9] << 16 | b[10] << 8 | b[11];
            else if (b[6] == 0x06 && b[7] == 0x35 && b[8] < 2)
                text[b[8]] = std::string(b.begin() + 9, b.end() - 1);
            else if (b[6] != 0x04)
                badMessages++;
        } else {
            badMessages++;
        }
    }
};

struct FakeDriver : midi::Driver {
    FakeInput in;
    FakeDevice out;
    std::string getName() override { return "Fake"; }
    std::vector<int> getInputDeviceIds() override { return {0, 1, 2}; }
    std::vector<int> getOutputDeviceIds() override { return {0, 1, 2}; }
    std::string name(int id) {
        static const char* NAMES[] = {"Launch Control XL 3 DAW", "Launch Control 3 MIDI",
                                      "Launch Control 3 DAW"};
        return id >= 0 && id < 3 ? NAMES[id] : "";
    }
    std::string getInputDeviceName(int id) override { return name(id); }
    std::string getOutputDeviceName(int id) override { return name(id); }
    midi::InputDevice* subscribeInput(int id, midi::Input* p) override {
        if (id != 2) return nullptr;
        in.subscribe(p);
        return &in;
    }
    void unsubscribeInput(int id, midi::Input* p) override { in.unsubscribe(p); }
    midi::OutputDevice* subscribeOutput(int id, midi::Output* p) override {
        if (id != 2) return nullptr;
        out.subscribe(p);
        return &out;
    }
    void unsubscribeOutput(int id, midi::Output* p) override { out.unsubscribe(p); }
};

static FakeDriver* driver;

static void cc(uint8_t status, int number, int value) {
    midi::Message m;
    m.bytes = {status, (uint8_t) number, (uint8_t) value};
    driver->in.onMessage(m);
}
static void turn(int knob, int steps) { cc(0xBF, 77 + knob, 64 + steps); }
static void button(int i, bool down)  { cc(0xB0, 37 + i, down ? 127 : 0); }
static void temp(bool down)          { cc(0xB0, 66, down ? 127 : 0); }
static void hold(bool down)           { cc(0xB0, 103, down ? 127 : 0); }
static void tapPage(bool next)        { int n = next ? 106 : 107; cc(0xB0, n, 127); cc(0xB0, n, 0); }

// ── checks ───────────────────────────────────────────────────────────────────

static int failures = 0;

static void check(const char* what, bool ok) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

static void run(float seconds = 0.1f) {
    for (int n = (int) (seconds * 48000 / 64); n > 0; n--)
        APP->engine->stepBlock(64);
}

static float knob(PageModule* m, int i) { return m->outputs[PageModule::KNOB_OUTPUT + i].getVoltage(); }
static float gate(PageModule* m, int i) { return m->outputs[PageModule::BUTTON_OUTPUT + i].getVoltage(); }
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

static void join(Module* left, Module* right) {
    left->rightExpander.moduleId = right->id;
    right->leftExpander.moduleId = left->id;
}
static void split(Module* left, Module* right) {
    left->rightExpander.moduleId = right->leftExpander.moduleId = -1;
}

int main() {
    random::init();
    hostInit();
    driver = new FakeDriver;
    midi::addDriver(-100, driver);
    FakeDevice& dev = driver->out;

    LC3* a = new LC3;
    LC3Plus* b = new LC3Plus;
    LC3Plus* c = new LC3Plus;
    for (Module* m : std::initializer_list<Module*>{a, b, c}) APP->engine->addModule(m);
    join(a, b);
    join(b, c);
    run();

    check("the DAW port is found and DAW mode entered", a->midiOutput.deviceId == 2 && dev.daw);
    check("both encoder rows are relative", dev.relative[69] && dev.relative[72]);
    check("pages are numbered along the chain", a->pageIndex == 0 && b->pageIndex == 1 && c->pageIndex == 2);
    check("the screen shows page 1 of 3", dev.text[0] == "PAGE 1/3");
    check("every LED was sent", dev.leds.size() == 29);
    check("page down dark, page up lit", dev.leds[107] == 0 && dev.leds[106] != 0);

    // Knobs
    turn(0, 25); turn(15, 1); turn(15, 9);
    run();
    check("knob 1 at 2.5 V", near(knob(a, 0), 2.5f));
    check("knob 16 adds its steps", near(knob(a, 15), 1.f));
    check("the screen shows the knob", dev.text[1] == "KNB16 1.000V");
    check("other pages stay", near(knob(b, 0), 0.f));
    turn(1, 63); turn(1, 63);
    run();
    check("a knob stops at the end of its range", near(knob(a, 1), 10.f));
    a->range[1] = 6;
    run();
    check("a narrower range limits the voltage", near(knob(a, 1), 5.f));
    a->range[2] = 6;
    run();
    check("a bipolar range keeps 0 V", near(knob(a, 2), 0.f));
    turn(2, -10);
    run();
    check("and goes below it", near(knob(a, 2), -1.f));

    // Buttons
    a->momentary[1] = false;
    button(0, true); button(1, true);
    run();
    check("buttons send 10 V", near(gate(a, 0), 10.f) && near(gate(a, 1), 10.f));
    button(0, false); button(1, false);
    run();
    check("momentary falls, toggle stays", near(gate(a, 0), 0.f) && near(gate(a, 1), 10.f));

    // Pages
    int page1 = dev.leds[13];
    tapPage(true);
    run();
    check("page up shows page 2", dev.text[0] == "PAGE 2/3" && dev.leds[13] != page1 && dev.leds[107] != 0);
    turn(0, 10);
    run();
    check("knobs act on page 2 only", near(knob(b, 0), 1.f) && near(knob(a, 0), 2.5f));
    button(0, true); tapPage(true);
    run();
    check("a gate held across a page change stays", near(gate(b, 0), 10.f) && near(gate(c, 0), 0.f));
    button(0, false);
    run();
    check("and ends on release", near(gate(b, 0), 0.f));
    tapPage(true);
    run();
    check("the last page is the end", dev.text[0] == "PAGE 3/3" && dev.leds[106] == 0);

    // Temp, momentary
    b->momentary[3] = false;
    temp(true); turn(5, 20); tapPage(false); turn(0, 30); button(3, true); button(3, false);
    run();
    check("Function held: controls still move", near(knob(c, 5), 2.f) && near(knob(b, 0), 4.f) && near(gate(b, 3), 10.f));
    check("the screen says so", dev.text[0] == "PAGE 2/3 TEMP");
    const int functionOn = dev.leds[66];
    temp(false);
    run();
    check("Function released: every page returns",
          near(knob(c, 5), 0.f) && near(knob(b, 0), 1.f) && near(gate(b, 3), 0.f) && near(knob(a, 0), 2.5f));

    check("the Function LED is dimmer again", dev.leds[66] != 0 && dev.leds[66] != functionOn);

    // Temp, toggle
    a->temp.mode = Latch::TOGGLE;
    temp(true); temp(false); turn(0, 50);
    run();
    check("toggle: stays on after the release", near(knob(b, 0), 6.f) && a->temp.on);
    // Save and load in this state
    json_t* ja = a->dataToJson();
    json_t* jb = b->dataToJson();
    a->dataFromJson(ja);
    b->dataFromJson(jb);
    json_t* ja2 = a->dataToJson();
    json_t* jb2 = b->dataToJson();
    check("saved data survives a round trip", json_equal(ja, ja2) && json_equal(jb, jb2));
    temp(true); temp(false);
    run();
    check("second press returns, also after loading", near(knob(b, 0), 1.f));

    // Temp, auto
    a->temp.mode = Latch::AUTO;
    temp(true); turn(0, 50); temp(false);
    run();
    check("auto: moved while held, it returns on release", !a->temp.on && near(knob(b, 0), 1.f));
    temp(true); temp(false);
    run();
    check("auto: a tap latches", a->temp.on);
    turn(0, 50);
    run();
    check("auto: latched, controls move", near(knob(b, 0), 6.f));
    temp(true);
    run();
    check("auto: the next press returns", !a->temp.on && near(knob(b, 0), 1.f));
    temp(false);
    run();
    check("auto: its release changes nothing", !a->temp.on);
    temp(true); button(0, true); button(0, false); temp(false);
    run();
    check("auto: a button counts as a control", !a->temp.on);

    // A patch saved with Function held
    a->temp.mode = Latch::MOMENTARY;
    temp(true); turn(0, 50);
    run();
    LC3Plus* d = new LC3Plus;
    json_t* held = b->dataToJson();
    d->dataFromJson(held);
    temp(false);
    run();
    APP->engine->addModule(d);
    join(c, d);
    run();
    check("a page saved half way returns", near(knob(d, 0), 1.f));
    check("a longer chain is counted", dev.text[0] == "PAGE 2/4");

    // Chain edits
    button(2, true);
    run();
    split(a, b);
    run();
    check("a detached page releases its gates and is unlinked", near(gate(b, 2), 0.f) && !b->linked && !d->linked);
    check("LC3 falls back to its own page", dev.text[0] == "PAGE 1/1");
    button(2, false);
    join(a, b);
    run();
    check("attached again, the page is back", dev.text[0] == "PAGE 2/4");
    APP->engine->bypassModule(b, true);
    turn(1, 1);
    run();
    check("a bypassed page keeps the chain", d->linked && near(knob(b, 1), 0.f) && dev.text[0] == "PAGE 2/4");
    APP->engine->bypassModule(b, false);
    turn(1, 1);
    run();
    check("no event is applied twice", near(knob(b, 1), 0.2f));

    // Step sizes, on page 2
    auto exact = [](float x, float y) { return std::fabs(x - y) < 2e-5f; };
    b->range[4] = 6;             // -5 - +5 V
    b->volts[4] = 0.f;
    b->step[4]  = 3;
    turn(4, 7);
    run();
    check("a semitone step", exact(knob(b, 4), 7.f / 12));
    for (int i = 0; i < 17; i++) turn(4, 1);
    run();
    check("24 semitones are exactly 2 V", exact(knob(b, 4), 2.f));
    b->step[4] = 4;
    turn(4, -1);
    run();
    check("a cent step", exact(knob(b, 4), 2.f - 1.f / 1200));
    b->step[4] = 3;
    turn(4, 1);
    run();
    check("back on the semitone grid", exact(knob(b, 4), 25.f / 12));
    b->range[4] = 0;
    b->volts[4] = 1.f;
    b->step[4]  = 1;
    turn(4, 1);
    run();
    check("a fine step", exact(knob(b, 4), 1.01f));
    b->step[4] = 2;
    turn(4, 3);
    run();
    check("an ultrafine step", exact(knob(b, 4), 1.013f));
    b->step[4] = 3;
    turn(4, 63); turn(4, 63);
    run();
    check("semitones stop at the top of the range", exact(knob(b, 4), 10.f));
    json_t* steps = b->dataToJson();
    b->step[4] = 0;
    b->dataFromJson(steps);
    check("the step is saved", b->step[4] == 3);
    check("under its lasting number", json_integer_value(json_array_get(json_object_get(steps, "step"), 4)) == 2);

    // Slew, on page 2
    b->range[6] = 0; b->step[6] = 0; b->slew[6] = 4;   // 2 s
    b->volts[6] = 0.f;
    run();
    temp(true);                 // momentary: sampled at 0 V
    turn(6, 50); turn(6, 50);
    run(0.4f);
    check("a slew is under way", knob(b, 6) > 5.5f && knob(b, 6) < 7.f);
    check("the screen shows the target", dev.text[1] == "KNB7 10.00V");
    run(1.6f);
    check("nearly there after its time", knob(b, 6) > 9.9f && knob(b, 6) < 10.f);
    run(2.f);
    check("and it arrives exactly", knob(b, 6) == 10.f);
    temp(false);
    run(0.06f);
    check("Temp returns without the slew", knob(b, 6) == 0.f);
    turn(6, 50);
    run(0.1f);
    check("the next turn slews again", knob(b, 6) > 0.5f && knob(b, 6) < 2.f);
    run(4.f);
    b->range[6] = 3;             // 0 - 1 V
    run(0.06f);
    check("a narrower range takes effect at once", knob(b, 6) == 1.f);
    json_t* slews = b->dataToJson();
    b->slew[6] = 0;
    b->dataFromJson(slews);
    check("the slew is saved", b->slew[6] == 4);

    // Hold, on page 2
    for (int i = 0; i < NUM_KNOBS; i++) {
        b->range[i] = b->step[i] = 0;
        b->volts[i] = 2.f;
        b->slew[i]  = 0;
        b->direct[i] = true;
    }
    b->slew[8] = 4;
    b->momentary[5] = false;
    b->momentary[6] = true;
    a->volts[9] = 0.f;
    run();
    const int holdOff = dev.leds[103];
    hold(true); hold(false);
    turn(8, 30); turn(9, 10); button(5, true); button(5, false); button(6, true);
    run();
    check("hold: a tap latches, the outputs stand still",
          a->hold.on && near(knob(b, 8), 2.f) && near(knob(b, 9), 2.f) && near(gate(b, 5), 0.f));
    check("hold: a momentary button is live", near(gate(b, 6), 10.f));
    button(6, false);
    check("hold: screen and LED", dev.text[0] == "PAGE 2/4 HOLD" && dev.leds[103] != holdOff);
    json_t* heldPage = b->dataToJson();
    LC3Plus loaded;
    loaded.dataFromJson(heldPage);
    loaded.updateOutputs(1.f / 48000);
    check("hold: saved and loaded, still held", near(knob(&loaded, 8), 2.f) && near(loaded.volts[8], 5.f)
          && near(gate(&loaded, 5), 0.f));
    tapPage(false); turn(9, 20);
    run();
    check("hold: other pages too", near(a->volts[9], 2.f) && near(knob(a, 9), 0.f));
    tapPage(true);
    hold(true);
    run(0.06f);
    check("hold: all come out at once, without the slew", near(knob(b, 8), 5.f)
          && near(knob(b, 9), 3.f) && near(gate(b, 5), 10.f) && near(knob(a, 9), 2.f));
    hold(false);
    turn(8, -30);
    run(0.1f);
    check("hold: afterwards the slew is back", knob(b, 8) < 4.9f && knob(b, 8) > 3.f);
    run(5.f);
    hold(true); turn(8, 10);
    run();
    check("hold: held with movement", near(knob(b, 8), 2.f));
    hold(false);
    run(0.06f);
    check("hold: ends with the release", !a->hold.on && near(knob(b, 8), 3.f));

    // Temp and Hold together
    a->temp.mode = Latch::AUTO;
    hold(true); hold(false); temp(true); temp(false);
    turn(8, 40);
    run();
    check("both: the screen", dev.text[0] == "PAGE 2/4 T+H");
    hold(true); hold(false);
    run(0.06f);
    check("both: the end of Hold brings the variation", near(knob(b, 8), 7.f));
    temp(true); temp(false);
    run(0.06f);
    check("both: the end of Temp goes back", near(knob(b, 8), 3.f));
    hold(true); hold(false); temp(true); temp(false);
    turn(8, 40);
    temp(true); temp(false);
    run();
    hold(true); hold(false);
    run();
    check("both: Temp first, nothing came out", near(knob(b, 8), 3.f) && !a->hold.on && !a->temp.on);

    // A patch from before: "hold" is what Temp was called
    json_t* old = json_pack("{s:b, s:i}", "hold", 1, "holdMode", 2);
    LC3 oldModule;
    oldModule.dataFromJson(old);
    check("an older patch: its hold is Temp", oldModule.temp.on && oldModule.temp.mode == Latch::TOGGLE
          && !oldModule.hold.on && oldModule.hold.mode == Latch::AUTO);
    a->temp.mode = Latch::MOMENTARY;
    json_t* both = a->dataToJson();
    a->hold.mode = Latch::TOGGLE;
    a->dataFromJson(both);
    check("the modes are saved apart", a->hold.mode == Latch::AUTO && a->temp.mode == Latch::MOMENTARY);

    // Poly outputs, on page 2
    engine::Output* poly = &b->outputs[PageModule::POLY_LOW_OUTPUT];
    for (int i = 0; i < 3; i++) poly[i].channels = 1;   // as if patched
    for (int i = 0; i < NUM_KNOBS; i++) {
        b->range[i] = 0;
        b->slew[i]  = 0;
        b->volts[i] = i * 0.5f;
    }
    button(6, true);
    run();
    auto carries = [&](int out, int channels, int first) {
        bool ok = poly[out].getChannels() == channels;
        for (int i = 0; i < channels; i++)
            ok = ok && near(poly[out].getVoltage(i), (first + i) * 0.5f);
        return ok;
    };
    check("poly: knobs 1-8 and 9-16", carries(0, 8, 0) && carries(1, 8, 8));
    bool gates = poly[2].getChannels() == 8;
    for (int i = 0; i < 8; i++)
        gates = gates && near(poly[2].getVoltage(i), gate(b, i));
    check("poly: the buttons", gates && near(poly[2].getVoltage(6), 10.f));
    button(6, false);
    b->polyAll = true;
    run();
    check("poly: all 16 on both", carries(0, 16, 0) && carries(1, 16, 0));
    json_t* polyJson = b->dataToJson();
    b->polyAll = false;
    b->dataFromJson(polyJson);
    check("poly: the option is saved", b->polyAll);
    b->polyAll = false;
    run();
    check("poly: back to 8", carries(0, 8, 0) && carries(1, 8, 8));

    // Controller
    dev.leds.clear();
    cc(0xB6, 30, 2);
    run();
    check("back from a custom mode, all LEDs again", dev.leds.size() == 29);
    button(4, true);
    run();
    a->midiInput.setDeviceId(-1);
    a->midiOutput.setDeviceId(-1);
    run();
    check("without the controller no gate hangs", near(gate(b, 4), 0.f));
    a->selectController();
    run();
    check("reconnected", dev.daw);
    check("no malformed message", dev.badMessages == 0);
    APP->engine->removeModule(a);
    check("removing LC3 leaves DAW mode", !dev.daw);

    printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
