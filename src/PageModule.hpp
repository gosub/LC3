#pragma once
#include "plugin.hpp"

// ── Page constants ───────────────────────────────────────────────────────────

constexpr int NUM_KNOBS   = 16;   // two rows of eight
constexpr int NUM_BUTTONS = 8;

struct VoltRange { float min, max; const char* label; };
static const VoltRange VOLT_RANGES[] = {
    {  0.f, 10.f, "0 – 10 V"},
    {  0.f,  5.f, "0 – 5 V"},
    {  0.f,  2.f, "0 – 2 V"},
    {  0.f,  1.f, "0 – 1 V"},
    { -1.f,  1.f, "-1 – +1 V"},
    { -2.f,  2.f, "-2 – +2 V"},
    { -5.f,  5.f, "-5 – +5 V"},
    {-10.f, 10.f, "-10 – +10 V"},
};
static constexpr int NUM_VOLT_RANGES = sizeof(VOLT_RANGES) / sizeof(VOLT_RANGES[0]);

// How far one encoder step goes. Every range starts on a whole volt, so
// semitones and cents always fall on the 1 V/oct grid.
struct KnobStep {
    float volts;       // 0 = a fraction of the range instead
    int   divisions;
    int   saved;       // its number in patches, whatever the menu's order
    const char* label;
    float size(const VoltRange& r) const {
        return volts > 0.f ? volts : (r.max - r.min) / divisions;
    }
};
static const KnobStep KNOB_STEPS[] = {
    {0.f,          100, 0, "Coarse (range / 100)"},
    {0.f,         1000, 1, "Fine (range / 1000)"},
    {0.001f,         0, 4, "Ultrafine (0.001 V)"},
    {1.f / 12,       0, 2, "Semitone (1/12 V)"},
    {1.f / 1200,     0, 3, "Cent (1/1200 V)"},
};
static constexpr int NUM_KNOB_STEPS = sizeof(KNOB_STEPS) / sizeof(KNOB_STEPS[0]);

// How long an output takes to reach a new value, near or far. Off still
// has a little, against zipper noise.
struct KnobSlew { float seconds; const char* label; };
static const KnobSlew KNOB_SLEWS[] = {
    {0.025f, "Off"},
    {0.05f,  "50 ms"},
    {0.2f,   "200 ms"},
    {1.f,    "1 s"},
    {2.f,    "2 s"},
};
static constexpr int NUM_KNOB_SLEWS = sizeof(KNOB_SLEWS) / sizeof(KNOB_SLEWS[0]);

struct Rgb { uint8_t r, g, b; };

struct PageColor { Rgb rgb; const char* name; };
// In page order: page 1 is the first color, and so on, then around again.
static const PageColor PAGE_COLORS[] = {
    {{255,  80,   0}, "Orange"},
    {{  0, 170, 255}, "Azure"},
    {{ 40, 255,  40}, "Green"},
    {{255,   0, 140}, "Pink"},
    {{255, 200,   0}, "Yellow"},
    {{120,  40, 255}, "Violet"},
    {{  0, 255, 170}, "Aqua"},
    {{255,   0,   0}, "Red"},
};
static constexpr int NUM_PAGE_COLORS = sizeof(PAGE_COLORS) / sizeof(PAGE_COLORS[0]);

// LED brightness (0–1) for a control's position (0–1). Never dark, so the
// page's color shows on every control.
inline float ledBrightness(float level) {
    return 0.06f + 0.94f * level * level;
}

// ── Expander messages ────────────────────────────────────────────────────────

// One controller event, decoded by LC3. At most one per frame.
struct PageEvent {
    enum Type : uint8_t {
        NONE,
        KNOB,          // value = signed steps; active page only
        PRESS,         // active page only
        RELEASE,       // every page: a held gate ends where it began, even
                       // if the page changed in between
        RELEASE_ALL,   // the controller went away
    };
    Type   type;
    int8_t index;
    int8_t value;
};

// Left → right, one page further each hop.
struct ToPage {
    bool      valid;    // false = nothing received yet
    bool      temp;     // Temp is on (a level, not an edge)
    bool      hold;     // Hold is on (likewise)
    int       index;    // the receiver's own page index
    int       active;   // the page on the controller
    PageEvent event;
};

// What the controller shows for one page.
struct PageView {
    int     page;       // -1 = none
    Rgb     color;
    float   volts[NUM_KNOBS];
    float   levels[NUM_KNOBS];   // positions, 0–1
    uint8_t gates;               // one bit per button
};

// Right → left: the active page's view, on its way to LC3.
struct ToHost {
    int      count;     // pages from the sender rightward
    PageView view;
};

// ── PageModule ───────────────────────────────────────────────────────────────
// One page of controls: what LC3 and LC3+ have in common.
//
// Threads: menus run on the UI thread and only write single scalars (range,
// step, slew, momentary, poly, color); process() reconciles the rest of the state with them.

struct PageModule : Module {
    enum OutputIds {
        ENUMS(KNOB_OUTPUT, NUM_KNOBS),
        ENUMS(BUTTON_OUTPUT, NUM_BUTTONS),
        POLY_LOW_OUTPUT,       // knobs 1-8, or all 16
        POLY_HIGH_OUTPUT,      // knobs 9-16, or all 16
        POLY_BUTTON_OUTPUT,
        NUM_OUTPUTS
    };
    enum LightIds {
        ENUMS(KNOB_LIGHT, NUM_KNOBS * 3),
        ENUMS(BUTTON_LIGHT, NUM_BUTTONS * 3),
        NUM_PAGE_LIGHTS
    };

    static constexpr float SLEW_TAUS    = 5.f;     // time constants in a slew: 99.3 %
    static constexpr float GATE_VOLTAGE = 10.f;

    // Settings
    int  range[NUM_KNOBS];
    int  step[NUM_KNOBS];
    int  slew[NUM_KNOBS];
    bool momentary[NUM_BUTTONS];
    bool polyAll;                  // all 16 knobs on both poly outputs
    int  colorIndex;               // -1 = by page number

    // State
    float   volts[NUM_KNOBS];
    double  smoothed[NUM_KNOBS];   // the output; a float would stall short of
                                   // the target on a slow slew
    bool    direct[NUM_KNOBS];     // on its way without the slew
    uint8_t toggled;               // one bit per button
    uint8_t pressed;

    // Temp: the values to go back to
    bool    sampled;
    float   sampledVolts[NUM_KNOBS];
    uint8_t sampledToggled;

    // Hold: the outputs stand still, and smoothed with them
    bool    held;
    uint8_t heldToggled;

    // Place in the chain
    bool linked    = false;
    int  pageIndex = 0;
    bool active    = false;

    PageModule* rightPage = nullptr;
    dsp::ClockDivider lightDivider;

    PageModule() {
        rightExpander.producerMessage = new ToHost();
        rightExpander.consumerMessage = new ToHost();
        lightDivider.setDivision(128);
        resetPage();
    }

    ~PageModule() {
        delete (ToHost*) rightExpander.producerMessage;
        delete (ToHost*) rightExpander.consumerMessage;
    }

    // True for LC3+, which continues the chain of the module on its left.
    virtual bool isExpander() { return false; }

    void configPageOutputs() {
        for (int i = 0; i < NUM_KNOBS; i++)
            configOutput(KNOB_OUTPUT + i, string::f("Knob %d", i + 1));
        for (int i = 0; i < NUM_BUTTONS; i++)
            configOutput(BUTTON_OUTPUT + i, string::f("Button %d", i + 1));
        configOutput(POLY_LOW_OUTPUT, "Knobs 1–8 (poly)");
        configOutput(POLY_HIGH_OUTPUT, "Knobs 9–16 (poly)");
        configOutput(POLY_BUTTON_OUTPUT, "Buttons 1–8 (poly)");
    }

    void resetPage() {
        for (int i = 0; i < NUM_KNOBS; i++) {
            range[i] = step[i] = slew[i] = 0;
            direct[i] = false;
            volts[i] = sampledVolts[i] = 0.f;
            smoothed[i] = 0.0;
        }
        for (int i = 0; i < NUM_BUTTONS; i++)
            momentary[i] = true;
        polyAll = false;
        colorIndex = -1;
        toggled = pressed = sampledToggled = heldToggled = 0;
        sampled = held = false;
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        resetPage();
    }

    void onExpanderChange(const ExpanderChangeEvent& e) override {
        if (e.side != 1) return;
        PageModule* p = dynamic_cast<PageModule*>(rightExpander.module);
        rightPage = p && p->isExpander() ? p : nullptr;
        // Nothing a former neighbor said is true any more
        *(ToHost*) rightExpander.producerMessage = ToHost();
        *(ToHost*) rightExpander.consumerMessage = ToHost();
    }

    Rgb color() const {
        int c = colorIndex;
        if (c < 0) c = pageIndex % NUM_PAGE_COLORS;
        return PAGE_COLORS[c].rgb;
    }

    bool gate(int i) const {
        return ((momentary[i] ? pressed : toggled) >> i) & 1;
    }

    // What the jack sends: under Hold, not yet what the LED shows.
    bool outputGate(int i) const {
        return held && !momentary[i] ? (heldToggled >> i) & 1 : gate(i);
    }

    float level(int i) const {
        const VoltRange& r = VOLT_RANGES[range[i]];
        return clamp((volts[i] - r.min) / (r.max - r.min), 0.f, 1.f);
    }

    // ── one frame of the page ────────────────────────────────────────────────

    void applyMessage(const ToPage& msg) {
        linked    = true;
        pageIndex = msg.index;
        active    = msg.active == msg.index;

        if (msg.hold && !held) {
            heldToggled = toggled;
        } else if (!msg.hold && held) {
            // Everything at once, whatever the slew
            std::fill(direct, direct + NUM_KNOBS, true);
        }
        held = msg.hold;

        // Following the level rather than the edge, a page that joins the
        // chain late or was saved half way still ends up right.
        if (msg.temp && !sampled) {
            std::copy(volts, volts + NUM_KNOBS, sampledVolts);
            sampledToggled = toggled;
        } else if (!msg.temp && sampled) {
            std::copy(sampledVolts, sampledVolts + NUM_KNOBS, volts);
            toggled = sampledToggled;
            // Temp returns at once, whatever the slew
            std::fill(direct, direct + NUM_KNOBS, true);
        }
        sampled = msg.temp;

        const PageEvent& e = msg.event;
        const uint8_t bit = (uint8_t) (1 << (e.index & 7));
        switch (e.type) {
            case PageEvent::KNOB:
                if (active) turnKnob(e.index, e.value);
                break;
            case PageEvent::PRESS:
                if (active) {
                    pressed |= bit;
                    if (!momentary[e.index]) toggled ^= bit;
                }
                break;
            case PageEvent::RELEASE:     pressed &= ~bit; break;
            case PageEvent::RELEASE_ALL: pressed = 0;     break;
            case PageEvent::NONE:                         break;
        }
    }

    void unlink() {
        linked  = false;
        active  = false;
        pressed = 0;
    }

    void turnKnob(int i, int steps) {
        const VoltRange& r = VOLT_RANGES[range[i]];
        const float size = KNOB_STEPS[step[i]].size(r);
        float pos = std::round((volts[i] - r.min) / size) + steps;
        volts[i] = clamp(r.min + pos * size, r.min, r.max);
        direct[i] = false;
    }

    void updateOutputs(float sampleTime) {
        for (int i = 0; i < NUM_KNOBS; i++) {
            // A new range keeps the voltage, as far as it reaches
            const VoltRange& r = VOLT_RANGES[range[i]];
            if (volts[i] < r.min || volts[i] > r.max) {
                volts[i] = clamp(volts[i], r.min, r.max);
                direct[i] = true;    // not to linger outside the range
            }
            const double d = volts[i] - smoothed[i];
            if (held) {
                // stands still
            } else if (std::fabs(d) < 1e-3) {
                smoothed[i] = volts[i];
                direct[i] = false;
            } else {
                const float time = KNOB_SLEWS[direct[i] ? 0 : slew[i]].seconds;
                smoothed[i] += d * std::min(1.f, sampleTime * SLEW_TAUS / time);
            }
            outputs[KNOB_OUTPUT + i].setVoltage((float) smoothed[i]);
        }
        for (int i = 0; i < NUM_BUTTONS; i++) {
            if (momentary[i]) toggled &= ~(1 << i);
            outputs[BUTTON_OUTPUT + i].setVoltage(outputGate(i) ? GATE_VOLTAGE : 0.f);
        }
        updatePolyOutputs();
        if (lightDivider.process()) {
            const Rgb c = color();
            for (int i = 0; i < NUM_KNOBS; i++)
                setRgb(KNOB_LIGHT + i * 3, c, ledBrightness(level(i)));
            for (int i = 0; i < NUM_BUTTONS; i++)
                setRgb(BUTTON_LIGHT + i * 3, c, ledBrightness(gate(i) ? 1.f : 0.f));
        }
    }

    void updatePolyOutputs() {
        const int channels = polyAll ? NUM_KNOBS : NUM_KNOBS / 2;
        const int highFirst = polyAll ? 0 : NUM_KNOBS / 2;
        Output& low     = outputs[POLY_LOW_OUTPUT];
        Output& high    = outputs[POLY_HIGH_OUTPUT];
        Output& buttons = outputs[POLY_BUTTON_OUTPUT];
        low.setChannels(channels);
        high.setChannels(channels);
        buttons.setChannels(NUM_BUTTONS);
        for (int c = 0; c < channels; c++) {
            low.setVoltage((float) smoothed[c], c);
            high.setVoltage((float) smoothed[highFirst + c], c);
        }
        for (int c = 0; c < NUM_BUTTONS; c++)
            buttons.setVoltage(outputGate(c) ? GATE_VOLTAGE : 0.f, c);
    }

    void setRgb(int light, Rgb c, float brightness) {
        lights[light + 0].setBrightness(c.r / 255.f * brightness);
        lights[light + 1].setBrightness(c.g / 255.f * brightness);
        lights[light + 2].setBrightness(c.b / 255.f * brightness);
    }

    PageView view() const {
        PageView v;
        v.page  = pageIndex;
        v.color = color();
        v.gates = 0;
        for (int i = 0; i < NUM_KNOBS; i++) {
            v.volts[i]  = volts[i];
            v.levels[i] = level(i);
        }
        for (int i = 0; i < NUM_BUTTONS; i++)
            v.gates |= gate(i) << i;
        return v;
    }

    // ── chain ────────────────────────────────────────────────────────────────

    // Pass a message on to the next page, if there is one.
    void forwardRight(const ToPage& msg) {
        if (!rightPage) return;
        ToPage* out = (ToPage*) rightPage->leftExpander.producerMessage;
        *out = msg;
        out->index = msg.index + 1;
        rightPage->leftExpander.requestMessageFlip();
    }

    // This page and what the right side reports, as seen from the left.
    ToHost report() const {
        ToHost r;
        if (rightPage) {
            r = *(const ToHost*) rightExpander.consumerMessage;
        } else {
            r.count = 0;
            r.view.page = -1;
        }
        r.count++;
        if (active) r.view = view();
        return r;
    }

    // ── saved data ───────────────────────────────────────────────────────────

    json_t* dataToJson() override {
        json_t* root = json_object();
        json_t* jRange   = json_array();
        json_t* jStep    = json_array();
        json_t* jSlew    = json_array();
        json_t* jVolts   = json_array();
        json_t* jSampled = json_array();
        json_t* jHeld    = json_array();
        for (int i = 0; i < NUM_KNOBS; i++) {
            json_array_append_new(jRange,   json_integer(range[i]));
            json_array_append_new(jStep,    json_integer(KNOB_STEPS[step[i]].saved));
            json_array_append_new(jSlew,    json_integer(slew[i]));
            json_array_append_new(jVolts,   json_real(volts[i]));
            json_array_append_new(jSampled, json_real(sampledVolts[i]));
            json_array_append_new(jHeld,    json_real(smoothed[i]));
        }
        json_t* jMomentary = json_array();
        for (int i = 0; i < NUM_BUTTONS; i++)
            json_array_append_new(jMomentary, json_boolean(momentary[i]));
        json_object_set_new(root, "range",          jRange);
        json_object_set_new(root, "step",           jStep);
        json_object_set_new(root, "slew",           jSlew);
        json_object_set_new(root, "volts",          jVolts);
        json_object_set_new(root, "momentary",      jMomentary);
        json_object_set_new(root, "toggled",        json_integer(toggled));
        json_object_set_new(root, "polyAll",        json_boolean(polyAll));
        json_object_set_new(root, "color",          json_integer(colorIndex));
        json_object_set_new(root, "sampled",        json_boolean(sampled));
        json_object_set_new(root, "sampledVolts",   jSampled);
        json_object_set_new(root, "sampledToggled", json_integer(sampledToggled));
        json_object_set_new(root, "held",           json_boolean(held));
        if (held) {
            json_object_set_new(root, "heldVolts",   json_incref(jHeld));
            json_object_set_new(root, "heldToggled", json_integer(heldToggled));
        }
        json_decref(jHeld);
        return root;
    }

    void dataFromJson(json_t* root) override {
        json_t* j;
        for (int i = 0; i < NUM_KNOBS; i++) {
            if ((j = json_array_get(json_object_get(root, "range"), i)))
                range[i] = clamp((int) json_integer_value(j), 0, NUM_VOLT_RANGES - 1);
            if ((j = json_array_get(json_object_get(root, "step"), i)))
                for (int s = 0; s < NUM_KNOB_STEPS; s++)
                    if (KNOB_STEPS[s].saved == json_integer_value(j)) step[i] = s;
            if ((j = json_array_get(json_object_get(root, "slew"), i)))
                slew[i] = clamp((int) json_integer_value(j), 0, NUM_KNOB_SLEWS - 1);
            if ((j = json_array_get(json_object_get(root, "volts"), i)))
                volts[i] = smoothed[i] = (float) json_number_value(j);
            if ((j = json_array_get(json_object_get(root, "sampledVolts"), i)))
                sampledVolts[i] = (float) json_number_value(j);
        }
        for (int i = 0; i < NUM_BUTTONS; i++)
            if ((j = json_array_get(json_object_get(root, "momentary"), i)))
                momentary[i] = json_boolean_value(j);
        if ((j = json_object_get(root, "toggled")))
            toggled = (uint8_t) json_integer_value(j);
        if ((j = json_object_get(root, "polyAll")))
            polyAll = json_boolean_value(j);
        if ((j = json_object_get(root, "color")))
            colorIndex = clamp((int) json_integer_value(j), -1, NUM_PAGE_COLORS - 1);
        if ((j = json_object_get(root, "sampled")))
            sampled = json_boolean_value(j);
        if ((j = json_object_get(root, "sampledToggled")))
            sampledToggled = (uint8_t) json_integer_value(j);
        if ((j = json_object_get(root, "held")))
            held = json_boolean_value(j);
        if ((j = json_object_get(root, "heldToggled")))
            heldToggled = (uint8_t) json_integer_value(j);
        for (int i = 0; held && i < NUM_KNOBS; i++)
            if ((j = json_array_get(json_object_get(root, "heldVolts"), i)))
                smoothed[i] = json_number_value(j);
    }
};

// ── PageWidget ───────────────────────────────────────────────────────────────

// The page number in the page's color: bright while on the controller.
struct PageNumber : widget::TransparentWidget {
    PageModule* module = nullptr;
    int preview = 1;               // shown in the module browser

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 2.5f);
        nvgFillColor(args.vg, nvgRGB(0x0a, 0x0a, 0x0a));
        nvgFill(args.vg);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1) return;
        std::string text = "-";
        NVGcolor c = nvgRGB(0x60, 0x60, 0x60);
        if (!module || module->linked) {
            text = string::f("%d", module ? module->pageIndex + 1 : preview);
            Rgb rgb = module ? module->color() : PAGE_COLORS[preview - 1].rgb;
            c = nvgRGB(rgb.r, rgb.g, rgb.b);
            if (module && !module->active) c = nvgTransRGBAf(c, 0.4f);
        }
        std::shared_ptr<window::Font> font = APP->window->loadFont(
            asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if (!font || font->handle < 0) return;
        nvgFontFaceId(args.vg, font->handle);
        nvgFontSize(args.vg, 15.f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg, c);
        nvgText(args.vg, box.size.x / 2, box.size.y / 2, text.c_str(), NULL);
    }
};

struct PageWidget : ModuleWidget {
    // Same numbers as tools/gen_panel.py. One row per column of the
    // controller: upper knob, lower knob, button.
    static constexpr float COL0 = 8.32f, COL_PITCH = 12.f;
    static constexpr float ROW0 = 30.f, ROW_PITCH = 10.2f;
    static constexpr float POLY_ROW = 116.8f;

    void addScrews() {
        float right = box.size.x - 2 * RACK_GRID_WIDTH;
        float bottom = RACK_GRID_HEIGHT - RACK_GRID_WIDTH;
        for (float x : {RACK_GRID_WIDTH, right})
            for (float y : {0.f, bottom})
                addChild(createWidget<ScrewSilver>(Vec(x, y)));
    }

    // The page number and the jacks, in an 8HP block starting at x0 (mm).
    void addPage(PageModule* module, float x0, int previewPage) {
        PageNumber* number = createWidget<PageNumber>(mm2px(Vec(x0 + 20.2f, 14.f)));
        number->box.size = mm2px(Vec(10.f, 5.5f));
        number->module  = module;
        number->preview = previewPage;
        addChild(number);

        for (int i = 0; i < NUM_KNOBS; i++)
            addJack(module, x0, i / 8, i % 8, PageModule::KNOB_OUTPUT + i,
                    PageModule::KNOB_LIGHT + i * 3);
        for (int i = 0; i < NUM_BUTTONS; i++)
            addJack(module, x0, 2, i, PageModule::BUTTON_OUTPUT + i,
                    PageModule::BUTTON_LIGHT + i * 3);
        for (int i = 0; i < 3; i++)
            addOutput(createOutputCentered<PJ301MPort>(
                mm2px(Vec(x0 + COL0 + COL_PITCH * i, POLY_ROW)), module,
                PageModule::POLY_LOW_OUTPUT + i));
    }

    void addJack(PageModule* module, float x0, int col, int row, int output, int light) {
        Vec p(x0 + COL0 + COL_PITCH * col, ROW0 + ROW_PITCH * row);
        addOutput(createOutputCentered<PJ301MPort>(mm2px(p), module, output));
        addChild(createLightCentered<SmallLight<RedGreenBlueLight>>(
            mm2px(p.plus(Vec(4.3f, -4.2f))), module, light));
    }

    void appendContextMenu(Menu* menu) override {
        PageModule* m = getModule<PageModule>();
        menu->addChild(new MenuSeparator);

        appendKnobMenu(menu, "Knob ranges", m->range, labels(VOLT_RANGES));
        appendKnobMenu(menu, "Knob steps", m->step, labels(KNOB_STEPS));
        appendKnobMenu(menu, "Knob slew", m->slew, labels(KNOB_SLEWS));

        menu->addChild(createSubmenuItem("Button modes", "", [=](Menu* sub) {
            appendModeMenu(sub, "All buttons", m, 0, NUM_BUTTONS);
            sub->addChild(new MenuSeparator);
            for (int i = 0; i < NUM_BUTTONS; i++)
                appendModeMenu(sub, string::f("Button %d", i + 1), m, i, i + 1);
        }));

        menu->addChild(createBoolPtrMenuItem("All 16 knobs on both poly outputs", "", &m->polyAll));

        std::vector<std::string> colors = {"By page number"};
        for (const PageColor& c : PAGE_COLORS) colors.push_back(c.name);
        menu->addChild(createIndexSubmenuItem("Page color", colors,
            [=]() { return m->colorIndex + 1; },
            [=](int v) { m->colorIndex = v - 1; }));
    }

    template <typename T, size_t N>
    static std::vector<std::string> labels(const T (&options)[N]) {
        std::vector<std::string> v;
        for (const T& o : options) v.push_back(o.label);
        return v;
    }

    // A setting that every knob has: for all of them, a row, or one.
    static void appendKnobMenu(Menu* menu, std::string title, int* setting,
                               std::vector<std::string> options) {
        menu->addChild(createSubmenuItem(title, "", [=](Menu* sub) {
            appendKnobItem(sub, "All knobs", setting, options, 0, NUM_KNOBS);
            appendKnobItem(sub, "Upper row (1–8)", setting, options, 0, 8);
            appendKnobItem(sub, "Lower row (9–16)", setting, options, 8, 16);
            sub->addChild(new MenuSeparator);
            for (int i = 0; i < NUM_KNOBS; i++)
                appendKnobItem(sub, string::f("Knob %d", i + 1), setting, options, i, i + 1);
        }));
    }

    // Setting of knobs first..last-1; the right text is empty when they differ.
    static void appendKnobItem(Menu* menu, std::string label, int* setting,
                               std::vector<std::string> options, int first, int last) {
        auto common = [=]() {
            for (int i = first; i < last; i++)
                if (setting[i] != setting[first]) return -1;
            return setting[first];
        };
        int c = common();
        menu->addChild(createSubmenuItem(label, c < 0 ? "" : options[c], [=](Menu* sub) {
            for (int o = 0; o < (int) options.size(); o++)
                sub->addChild(createCheckMenuItem(options[o], "",
                    [=]() { return common() == o; },
                    [=]() { for (int i = first; i < last; i++) setting[i] = o; }));
        }));
    }

    static void appendModeMenu(Menu* menu, std::string label, PageModule* m, int first, int last) {
        auto common = [=]() {
            for (int i = first; i < last; i++)
                if (m->momentary[i] != m->momentary[first]) return -1;
            return m->momentary[first] ? 0 : 1;
        };
        static const char* NAMES[] = {"Momentary", "Toggle"};
        int c = common();
        menu->addChild(createSubmenuItem(label, c < 0 ? "" : NAMES[c], [=](Menu* sub) {
            for (int t = 0; t < 2; t++)
                sub->addChild(createCheckMenuItem(NAMES[t], "",
                    [=]() { return common() == t; },
                    [=]() { for (int i = first; i < last; i++) m->momentary[i] = t == 0; }));
        }));
    }
};
