#include "PageModule.hpp"
#include "lc3_protocol.hpp"
#include <app/MidiDisplay.hpp>
#include <atomic>

// A mode that a button turns on and off.
// AUTO: a tap latches it; moving a control meanwhile makes it end with the
// release.
struct Latch {
    enum Mode { AUTO, MOMENTARY, TOGGLE, NUM_MODES };
    int  mode = AUTO;
    bool on   = false;
    bool down = false;
    bool used  = false;    // a control moved while the button was down
    bool began = false;    // turned on by the present press

    // True while the finger, not a latch, is what keeps it on.
    bool isMomentary() const { return on && down && began && mode != TOGGLE; }

    void press(bool nowDown) {
        if (nowDown == down) return;
        down = nowDown;
        if (down) {
            used  = false;
            began = !on;
            on    = !on;
        } else if (began && (mode == MOMENTARY || (mode == AUTO && used))) {
            on = false;
        }
    }

    // The button is gone, or its release went unseen.
    void letGo() {
        if (isMomentary()) on = false;
        down = false;
    }

    // Every frame, for a change of mode.
    void update() {
        if (mode == MOMENTARY) on = down;
    }

    // Saved while the button is down, it comes back off.
    void toJson(json_t* root, const char* onKey, const char* modeKey) const {
        json_object_set_new(root, onKey,   json_boolean(on && !isMomentary()));
        json_object_set_new(root, modeKey, json_integer(mode));
    }

    void fromJson(json_t* root, const char* onKey, const char* modeKey) {
        json_t* j;
        if ((j = json_object_get(root, onKey)))
            on = json_boolean_value(j);
        if ((j = json_object_get(root, modeKey)))
            mode = clamp((int) json_integer_value(j), 0, NUM_MODES - 1);
    }
};

// The controller's connection, and page 1. Reads the device's DAW port,
// passes events and the modes along the chain, and shows the active
// page on the LEDs and the small screen.
struct LC3 : PageModule {
    enum LightIds {
        TEMP_LIGHT = NUM_PAGE_LIGHTS,
        HOLD_LIGHT,
        NUM_LIGHTS
    };

    midi::InputQueue midiInput;
    midi::Output     midiOutput;

    // Settings
    Latch temp;                  // Function: changes are temporary
    Latch hold;                  // Track left: the outputs stand still

    // State
    int  currentPage = 0;        // as chosen; may exceed a shortened chain
    int  lastTouched = -1;       // 0–15 knob, 16–23 button: the screen's subject
    bool releaseAll  = false;    // owed to every page

    // Device feedback. A cache entry is what the LED shows; -1 = unknown.
    static constexpr int NUM_LEDS = NUM_KNOBS + NUM_BUTTONS + 5;
    int32_t sentLeds[NUM_LEDS];
    char    sentTitle[40], sentLine[40];
    bool    sentTextValid = false;
    int     nextLed = 0;
    dsp::Timer ledTimer, textTimer;

    int connectedDriver = -1, connectedIn = -1, connectedOut = -1;
    std::atomic<bool> reconnected{false};   // set by the menu
    bool inDawMode = false;

    LC3() {
        config(0, 0, NUM_OUTPUTS, NUM_LIGHTS);
        configPageOutputs();
        configLight(TEMP_LIGHT, "Temp: changes go back when it ends");
        configLight(HOLD_LIGHT, "Hold: outputs stand still, changes come out when it ends");
        linked = active = true;
        forgetSent();
    }

    ~LC3() { leaveDawMode(); }

    void onRemove(const RemoveEvent& e) override { leaveDawMode(); }

    void onAdd(const AddEvent& e) override {
        if (midiInput.getDeviceId() < 0 && midiOutput.getDeviceId() < 0)
            selectController();
    }

    void onReset(const ResetEvent& e) override {
        PageModule::onReset(e);
        currentPage  = 0;
        temp         = Latch();
        hold         = Latch();
        lastTouched  = -1;
        releaseAll   = true;
        if (midiInput.getDeviceId() < 0 && midiOutput.getDeviceId() < 0)
            selectController();
    }

    void onUnBypass(const UnBypassEvent& e) override { releaseControls(); }

    // ── device selection ─────────────────────────────────────────────────────

    static bool isController(const std::string& name) {
        std::string s = string::lowercase(name);
        if (s.find("xl") != std::string::npos) return false;   // Launch Control XL 3
        return s.find("launch control 3") != std::string::npos
            || s.find("lc3") != std::string::npos;
    }

    // The device's DAW port: the one that says so, else its second interface
    // (Windows numbers them instead of naming them). -1 = not there.
    static int findDawPort(const std::vector<int>& ids,
                           std::function<std::string(int)> nameOf) {
        std::vector<int> found;
        for (int id : ids) {
            std::string name = nameOf(id);
            if (!isController(name)) continue;
            if (string::lowercase(name).find("daw") != std::string::npos) return id;
            found.push_back(id);
        }
        return found.size() >= 2 ? found[1] : -1;
    }

    // Connect both ports to the first Launch Control 3 found, anew if they
    // already are. Returns whether there is one.
    bool selectController() {
        for (int d : midi::getDriverIds()) {
            midi::Driver* driver = midi::getDriver(d);
            if (!driver) continue;
            int in = findDawPort(driver->getInputDeviceIds(),
                [=](int id) { return driver->getInputDeviceName(id); });
            int out = findDawPort(driver->getOutputDeviceIds(),
                [=](int id) { return driver->getOutputDeviceName(id); });
            if (in < 0 || out < 0) continue;
            midiInput.setDriverId(d);
            midiInput.setDeviceId(-1);
            midiInput.setDeviceId(in);
            midiOutput.setDriverId(d);
            midiOutput.setDeviceId(-1);
            midiOutput.setDeviceId(out);
            reconnected = true;
            return true;
        }
        return false;
    }

    // ── sending ──────────────────────────────────────────────────────────────

    void send(std::initializer_list<uint8_t> bytes) {
        midi::Message msg;
        msg.bytes.assign(bytes);
        // The protocol uses several channels; Port's default would force one
        midiOutput.channel = -1;
        midiOutput.sendMessage(msg);
    }

    void sendSysex(std::initializer_list<uint8_t> payload, const char* text = "") {
        midi::Message msg;
        msg.bytes.assign(std::begin(lc3::SYSEX_HEADER), std::end(lc3::SYSEX_HEADER));
        msg.bytes.insert(msg.bytes.end(), payload);
        msg.bytes.insert(msg.bytes.end(), text, text + std::strlen(text));
        msg.bytes.push_back(0xF7);
        midiOutput.sendMessage(msg);
    }

    void enterDawMode() {
        send({lc3::NOTE_CH16, lc3::DAW_MODE_NOTE, 127});
        configureSurface();
        inDawMode = true;
    }

    // Relative encoders, no pop-ups of the device's own, everything repainted.
    void configureSurface() {
        send({lc3::CC_CH7, lc3::FEATURE_RELATIVE_ROW1, 127});
        send({lc3::CC_CH7, lc3::FEATURE_RELATIVE_ROW2, 127});
        for (int i = 0; i < NUM_KNOBS; i++)
            sendSysex({lc3::CMD_DISPLAY_CONFIG, (uint8_t) (lc3::ENCODER_LED + i),
                       lc3::DISPLAY_TWO_LINES});
        sendSysex({lc3::CMD_DISPLAY_CONFIG, lc3::DISPLAY_STATIONARY, lc3::DISPLAY_TWO_LINES});
        forgetSent();
    }

    void leaveDawMode() {
        if (!inDawMode) return;
        send({lc3::NOTE_CH16, lc3::DAW_MODE_NOTE, 0});
        inDawMode = false;
    }

    void forgetSent() {
        for (int32_t& led : sentLeds) led = -1;
        sentTextValid = false;
    }

    static uint8_t ledControl(int led) {
        static const uint8_t NAV[5] = {lc3::PAGE_UP, lc3::PAGE_DOWN, lc3::TRACK_LEFT,
                                       lc3::TRACK_RIGHT, lc3::FUNCTION};
        if (led < NUM_KNOBS) return lc3::ENCODER_LED + led;
        led -= NUM_KNOBS;
        if (led < NUM_BUTTONS) return lc3::BUTTON_FIRST + led;
        return NAV[led - NUM_BUTTONS];
    }

    static int32_t ledColor(const PageView& v, int led, int pageCount,
                            bool temp, bool hold) {
        float b = 0.f;
        if (led < NUM_KNOBS)
            b = ledBrightness(v.levels[led]);
        else if (led < NUM_KNOBS + NUM_BUTTONS)
            b = ledBrightness((v.gates >> (led - NUM_KNOBS)) & 1);
        else if (led == NUM_KNOBS + NUM_BUTTONS)       // Page up: a page after
            b = v.page + 1 < pageCount ? 0.5f : 0.f;
        else if (led == NUM_KNOBS + NUM_BUTTONS + 1)   // Page down: a page before
            b = v.page > 0 ? 0.5f : 0.f;
        else if (led == NUM_LEDS - 1)                  // Function: Temp
            b = temp ? 1.f : 0.1f;
        else if (led == NUM_KNOBS + NUM_BUTTONS + 2)   // Track left: Hold
            b = hold ? 1.f : 0.1f;
        // Track right is reserved, and dark
        auto channel = [=](uint8_t c) { return (int32_t) std::round(c * b * 127.f / 255.f); };
        return channel(v.color.r) << 16 | channel(v.color.g) << 8 | channel(v.color.b);
    }

    // A few LEDs at a time, only the changed ones, round robin.
    void sendLeds(const PageView& v, int pageCount) {
        int budget = 4;
        for (int n = 0; n < NUM_LEDS && budget > 0; n++) {
            int led = nextLed;
            nextLed = (nextLed + 1) % NUM_LEDS;
            int32_t c = ledColor(v, led, pageCount, temp.on, hold.on);
            if (c == sentLeds[led]) continue;
            sentLeds[led] = c;
            sendSysex({lc3::CMD_LED, lc3::CMD_LED_RGB, ledControl(led),
                       (uint8_t) (c >> 16), (uint8_t) (c >> 8 & 0x7F), (uint8_t) (c & 0x7F)});
            budget--;
        }
    }

    void sendText(const PageView& v, int pageCount) {
        char title[sizeof sentTitle], line[sizeof sentLine];
        std::snprintf(title, sizeof title, "PAGE %d/%d%s", v.page + 1, pageCount,
                      temp.on && hold.on ? " T+H" : temp.on ? " TEMP" : hold.on ? " HOLD" : "");
        if (lastTouched < 0)
            line[0] = 0;
        else if (lastTouched < NUM_KNOBS)
            // Short, for the narrow screen: 10 V is the top, its third
            // decimal always 0
            std::snprintf(line, sizeof line, "KNB%d %.*fV", lastTouched + 1,
                          std::fabs(v.volts[lastTouched]) < 9.9995f ? 3 : 2,
                          v.volts[lastTouched]);
        else
            std::snprintf(line, sizeof line, "BUTTON %d  %s", lastTouched - NUM_KNOBS + 1,
                          (v.gates >> (lastTouched - NUM_KNOBS)) & 1 ? "ON" : "OFF");
        if (sentTextValid && !std::strcmp(title, sentTitle) && !std::strcmp(line, sentLine))
            return;
        std::strcpy(sentTitle, title);
        std::strcpy(sentLine, line);
        sentTextValid = true;
        sendSysex({lc3::CMD_DISPLAY_TEXT, lc3::DISPLAY_STATIONARY, 0}, title);
        sendSysex({lc3::CMD_DISPLAY_TEXT, lc3::DISPLAY_STATIONARY, 1}, line);
        sendSysex({lc3::CMD_DISPLAY_CONFIG, lc3::DISPLAY_STATIONARY, lc3::DISPLAY_TRIGGER});
    }

    // ── receiving ────────────────────────────────────────────────────────────

    void releaseControls() {
        releaseAll = true;
        temp.letGo();
        hold.letGo();
    }

    PageEvent receive(const midi::Message& msg, int page, int pageCount) {
        PageEvent none = PageEvent();
        if (msg.getSize() != 3) return none;
        const uint8_t status = msg.bytes[0];
        const int cc = msg.bytes[1], value = msg.bytes[2];

        if (status == lc3::CC_CH16) {
            int knob = -1;
            if (cc >= lc3::ENCODER_ROW1 && cc < lc3::ENCODER_ROW1 + 8)
                knob = cc - lc3::ENCODER_ROW1;
            else if (cc >= lc3::ENCODER_ROW2 && cc < lc3::ENCODER_ROW2 + 8)
                knob = 8 + cc - lc3::ENCODER_ROW2;
            if (knob < 0) return none;
            lastTouched = knob;
            temp.used = hold.used = true;
            return {PageEvent::KNOB, (int8_t) knob, (int8_t) (value - lc3::RELATIVE_CENTER)};
        }
        if (status == lc3::CC_CH1) {
            if (cc >= lc3::BUTTON_FIRST && cc < lc3::BUTTON_FIRST + NUM_BUTTONS) {
                int button = cc - lc3::BUTTON_FIRST;
                if (value > 0) {
                    lastTouched = NUM_KNOBS + button;
                    temp.used = hold.used = true;
                }
                return {value > 0 ? PageEvent::PRESS : PageEvent::RELEASE, (int8_t) button, 0};
            }
            if (cc == lc3::FUNCTION) temp.press(value > 0);
            if (cc == lc3::TRACK_LEFT) hold.press(value > 0);
            if (value > 0 && (cc == lc3::PAGE_UP || cc == lc3::PAGE_DOWN)) {
                int to = clamp(page + (cc == lc3::PAGE_UP ? 1 : -1), 0, pageCount - 1);
                if (to != page) lastTouched = -1;
                currentPage = to;
            }
            return none;
        }
        if (status == lc3::CC_CH7) {
            if (cc == lc3::FEATURE_MODE && (value == 1 || value == 2)) {
                // Back from one of the device's custom modes
                configureSurface();
            }
        }
        return none;
    }

    // ── process ──────────────────────────────────────────────────────────────

    // Ports chosen, changed or taken away since the last frame.
    void watchPorts() {
        bool again = reconnected.exchange(false);
        if (!again && midiOutput.driverId == connectedDriver
                && midiInput.deviceId == connectedIn && midiOutput.deviceId == connectedOut)
            return;
        connectedDriver = midiOutput.driverId;
        connectedIn     = midiInput.deviceId;
        connectedOut    = midiOutput.deviceId;
        midiInput.channel = -1;
        releaseControls();
        inDawMode = false;
        if (connectedOut >= 0) enterDawMode();
    }

    void process(const ProcessArgs& args) override {
        watchPorts();

        const ToHost* fromRight = (const ToHost*) rightExpander.consumerMessage;
        const int pageCount = 1 + (rightPage ? fromRight->count : 0);
        // The chain is counted again from 1 whenever it changes, so the
        // choice is kept and only its effect is limited.
        int page = std::min(currentPage, pageCount - 1);

        // One message per frame, so that a press and its release never fall
        // on the same one.
        ToPage msg = ToPage();
        midi::Message m;
        if (releaseAll) {
            releaseAll = false;
            msg.event.type = PageEvent::RELEASE_ALL;
        } else if (midiInput.tryPop(&m, args.frame)) {
            int before = currentPage;
            msg.event = receive(m, page, pageCount);
            if (currentPage != before) page = currentPage;
        }
        temp.update();
        hold.update();

        msg.valid  = true;
        msg.temp   = temp.on;
        msg.hold   = hold.on;
        msg.index  = 0;
        msg.active = page;
        applyMessage(msg);
        forwardRight(msg);
        updateOutputs(args.sampleTime);
        lights[TEMP_LIGHT].setBrightness(temp.on ? 1.f : 0.f);
        lights[HOLD_LIGHT].setBrightness(hold.on ? 1.f : 0.f);

        if (inDawMode) {
            bool ledsDue = ledTimer.process(args.sampleTime) >= 1e-3f;
            bool textDue = textTimer.process(args.sampleTime) >= 1.f / 30;
            if (ledsDue || textDue) {
                // After a page change the new page's view takes a few frames
                PageView v = report().view;
                if (v.page == page) {
                    if (ledsDue) sendLeds(v, pageCount);
                    if (textDue) sendText(v, pageCount);
                }
                if (ledsDue) ledTimer.reset();
                if (textDue) textTimer.reset();
            }
        }
    }

    void processBypass(const ProcessArgs& args) override {
        midi::Message m;
        while (midiInput.tryPop(&m, args.frame)) {}
    }

    // ── saved data ───────────────────────────────────────────────────────────

    json_t* dataToJson() override {
        json_t* root = PageModule::dataToJson();
        json_object_set_new(root, "midiInput",    midiInput.toJson());
        json_object_set_new(root, "midiOutput",   midiOutput.toJson());
        json_object_set_new(root, "currentPage",  json_integer(currentPage));
        temp.toJson(root, "temp", "tempMode");
        hold.toJson(root, "hold", "holdMode");
        return root;
    }

    void dataFromJson(json_t* root) override {
        PageModule::dataFromJson(root);
        json_t* j;
        if ((j = json_object_get(root, "midiInput")))  midiInput.fromJson(j);
        if ((j = json_object_get(root, "midiOutput"))) midiOutput.fromJson(j);
        if ((j = json_object_get(root, "currentPage")))
            currentPage = std::max(0, (int) json_integer_value(j));
        if (json_object_get(root, "tempMode")) {
            temp.fromJson(root, "temp", "tempMode");
            hold.fromJson(root, "hold", "holdMode");
        } else {
            // Patches from when Temp was called hold, and Shift before that
            if ((j = json_object_get(root, "shiftToggles")))
                temp.mode = json_boolean_value(j) ? Latch::TOGGLE : Latch::AUTO;
            temp.fromJson(root, "hold", "holdMode");
        }
    }
};

// ── Widget ───────────────────────────────────────────────────────────────────

// Driver and device only: the protocol leaves no choice of channel.
struct PortDisplay : app::MidiDisplay {
    void setPort(midi::Port* port) {
        setMidiPort(port);
        deviceSeparator->hide();
        channelChoice->hide();
    }
};

struct LC3Widget : PageWidget {
    LC3Widget(LC3* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/LC3.svg")));
        addScrews();

        addPort(module ? &module->midiInput : nullptr, 31.f);
        addPort(module ? &module->midiOutput : nullptr, 59.f);
        addChild(createLightCentered<MediumLight<WhiteLight>>(
            mm2px(Vec(8.f, 88.f)), module, LC3::TEMP_LIGHT));
        addChild(createLightCentered<MediumLight<WhiteLight>>(
            mm2px(Vec(8.f, 95.f)), module, LC3::HOLD_LIGHT));

        addPage(module, 40.64f, 1);
    }

    void addPort(midi::Port* port, float y) {
        PortDisplay* d = createWidget<PortDisplay>(mm2px(Vec(4.f, y)));
        d->box.size = mm2px(Vec(34.f, 18.8f));
        d->setPort(port);
        addChild(d);
    }

    void appendContextMenu(Menu* menu) override {
        PageWidget::appendContextMenu(menu);
        LC3* m = getModule<LC3>();
        menu->addChild(createIndexSubmenuItem("Temp (Function button)", {"Auto", "Momentary", "Toggle"},
            [=]() { return m->temp.mode; },
            [=](int v) { m->temp.mode = v; }));
        menu->addChild(createIndexSubmenuItem("Hold (Track left button)", {"Auto", "Momentary", "Toggle"},
            [=]() { return m->hold.mode; },
            [=](int v) { m->hold.mode = v; }));
        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuItem("Connect to Launch Control 3", "",
            [=]() { m->selectController(); }));
    }
};

Model* modelLC3 = createModel<LC3, LC3Widget>("LC3");
