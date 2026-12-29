#include "PageModule.hpp"

// A further page: everything but the connection to the controller, which it
// reaches through the modules on its left.
struct LC3Plus : PageModule {
    PageModule* leftPage = nullptr;

    LC3Plus() {
        config(0, 0, NUM_OUTPUTS, NUM_PAGE_LIGHTS);
        configPageOutputs();
        leftExpander.producerMessage = new ToPage();
        leftExpander.consumerMessage = new ToPage();
    }

    ~LC3Plus() {
        delete (ToPage*) leftExpander.producerMessage;
        delete (ToPage*) leftExpander.consumerMessage;
    }

    bool isExpander() override { return true; }

    void onExpanderChange(const ExpanderChangeEvent& e) override {
        PageModule::onExpanderChange(e);
        if (e.side != 0) return;
        leftPage = dynamic_cast<PageModule*>(leftExpander.module);
        *(ToPage*) leftExpander.producerMessage = ToPage();
        *(ToPage*) leftExpander.consumerMessage = ToPage();
    }

    void chain() {
        ToPage* in = (ToPage*) leftExpander.consumerMessage;
        if (leftPage && in->valid) {
            applyMessage(*in);
            forwardRight(*in);
            // Without a fresh message (left neighbor bypassed) this one is
            // read again: its event must not happen twice.
            in->event = PageEvent();
            *(ToHost*) leftPage->rightExpander.producerMessage = report();
            leftPage->rightExpander.requestMessageFlip();
        } else {
            unlink();
            forwardRight(ToPage());   // not valid: the pages after are unlinked too
        }
    }

    void process(const ProcessArgs& args) override {
        chain();
        updateOutputs(args.sampleTime);
    }

    // Bypassed, it keeps its place in the chain; only its outputs are silent.
    void processBypass(const ProcessArgs& args) override {
        chain();
    }
};

struct LC3PlusWidget : PageWidget {
    LC3PlusWidget(LC3Plus* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/LC3Plus.svg")));
        addScrews();
        addPage(module, 0.f, 2);
    }
};

Model* modelLC3Plus = createModel<LC3Plus, LC3PlusWidget>("LC3Plus");
