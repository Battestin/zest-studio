// Dois plugins CLAP mínimos para o teste: um ganho (um controle, que é salvo) e um instrumento
// que toca uma senoide de 440 Hz enquanto houver uma nota apertada.
#include <clap/clap.h>
#include <cmath>
#include <cstring>

namespace {

struct Plugin {
    clap_plugin_t clap{};
    bool synth = false;
    double gain = 0.5, rate = 48000, phase = 0;
    int held = 0;
};
Plugin* self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

const char* const kEffect[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, nullptr};
const char* const kInstrument[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT, nullptr};
const clap_plugin_descriptor_t kDescriptors[] = {
    {CLAP_VERSION_INIT, "zest.teste.ganho", "Zest Clap Ganho", "Zest Studio", "", "", "", "1", "", kEffect},
    {CLAP_VERSION_INIT, "zest.teste.tom", "Zest Clap Tom", "Zest Studio", "", "", "", "1", "", kInstrument}};

uint32_t paramCount(const clap_plugin_t* p) { return self(p)->synth ? 0 : 1; }
bool paramInfo(const clap_plugin_t*, uint32_t, clap_param_info_t* info) {
    *info = {};
    info->id = 1;
    std::strcpy(info->name, "Ganho");
    info->max_value = 1;
    info->default_value = 0.5;
    return true;
}
bool paramValue(const clap_plugin_t* p, clap_id, double* value) {
    *value = self(p)->gain;
    return true;
}
bool paramText(const clap_plugin_t*, clap_id, double, char*, uint32_t) { return false; }
bool paramParse(const clap_plugin_t*, clap_id, const char*, double*) { return false; }
void paramFlush(const clap_plugin_t*, const clap_input_events_t*, const clap_output_events_t*) {}
const clap_plugin_params_t kParams{paramCount, paramInfo, paramValue, paramText, paramParse, paramFlush};

bool save(const clap_plugin_t* p, const clap_ostream_t* s) { return s->write(s, &self(p)->gain, sizeof(double)) == sizeof(double); }
bool load(const clap_plugin_t* p, const clap_istream_t* s) { return s->read(s, &self(p)->gain, sizeof(double)) == sizeof(double); }
const clap_plugin_state_t kState{save, load};

uint32_t portCount(const clap_plugin_t* p, bool input) { return input && self(p)->synth ? 0 : 1; }
bool portGet(const clap_plugin_t*, uint32_t, bool, clap_audio_port_info_t* info) {
    *info = {};
    info->channel_count = 2;
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    return true;
}
const clap_plugin_audio_ports_t kPorts{portCount, portGet};

clap_process_status process(const clap_plugin_t* plugin, const clap_process_t* p) {
    auto* me = self(plugin);
    for (uint32_t i = 0; i < p->in_events->size(p->in_events); ++i) {
        const auto* e = p->in_events->get(p->in_events, i);
        if (e->type == CLAP_EVENT_PARAM_VALUE) me->gain = reinterpret_cast<const clap_event_param_value_t*>(e)->value;
        if (e->type == CLAP_EVENT_NOTE_ON) ++me->held;
        if (e->type == CLAP_EVENT_NOTE_OFF && me->held > 0) --me->held;
    }
    for (uint32_t n = 0; n < p->frames_count; ++n) {
        const float tone = me->held > 0 ? static_cast<float>(0.25 * std::sin(me->phase)) : 0.0f;
        me->phase += 6.283185307 * 440 / me->rate;
        for (uint32_t c = 0; c < p->audio_outputs[0].channel_count; ++c)
            p->audio_outputs[0].data32[c][n] =
                me->synth ? tone : static_cast<float>(p->audio_inputs[0].data32[c][n] * me->gain);
    }
    return CLAP_PROCESS_CONTINUE;
}

int gGui = 0; // 1 criada, 2 encaixada, 3 mostrada, 0 destruída
bool guiSupported(const clap_plugin_t*, const char* api, bool floating) { return !floating && (!std::strcmp(api, "x11") || !std::strcmp(api, "win32")); }
bool guiCreate(const clap_plugin_t*, const char*, bool) { gGui = 1; return true; }
void guiDestroy(const clap_plugin_t*) { gGui = 0; }
bool guiSize(const clap_plugin_t*, uint32_t* w, uint32_t* h) { *w = 320; *h = 180; return true; }
bool guiParent(const clap_plugin_t*, const clap_window_t* w) { gGui = w != nullptr && w->ptr != nullptr ? 2 : gGui; return true; }
bool guiShow(const clap_plugin_t*) { gGui = 3; return true; }
const clap_plugin_gui_t kGui{guiSupported, [](const clap_plugin_t*, const char** a, bool* f) { *a = "x11"; *f = false; return true; },
    guiCreate, guiDestroy, [](const clap_plugin_t*, double) { return true; }, guiSize, [](const clap_plugin_t*) { return false; },
    [](const clap_plugin_t*, clap_gui_resize_hints_t*) { return false; }, [](const clap_plugin_t*, uint32_t*, uint32_t*) { return true; },
    [](const clap_plugin_t*, uint32_t, uint32_t) { return true; }, guiParent, [](const clap_plugin_t*, const clap_window_t*) { return true; },
    [](const clap_plugin_t*, const char*) {}, guiShow, [](const clap_plugin_t*) { return true; }};

uint32_t count(const clap_plugin_factory_t*) { return 2; }
const clap_plugin_descriptor_t* descriptor(const clap_plugin_factory_t*, uint32_t i) { return i < 2 ? &kDescriptors[i] : nullptr; }
const clap_plugin_t* create(const clap_plugin_factory_t*, const clap_host_t*, const char* id) {
    for (int i = 0; i < 2; ++i) {
        if (std::strcmp(id, kDescriptors[i].id) != 0) continue;
        auto* me = new Plugin();
        me->synth = i == 1;
        me->clap.desc = &kDescriptors[i];
        me->clap.plugin_data = me;
        me->clap.init = [](const clap_plugin_t*) { return true; };
        me->clap.destroy = [](const clap_plugin_t* p) { delete self(p); };
        me->clap.activate = [](const clap_plugin_t* p, double rate, uint32_t, uint32_t) {
            self(p)->rate = rate;
            return true;
        };
        me->clap.deactivate = [](const clap_plugin_t*) {};
        me->clap.start_processing = [](const clap_plugin_t*) { return true; };
        me->clap.stop_processing = [](const clap_plugin_t*) {};
        me->clap.reset = [](const clap_plugin_t*) {};
        me->clap.process = process;
        me->clap.get_extension = [](const clap_plugin_t*, const char* name) -> const void* {
            if (std::strcmp(name, CLAP_EXT_PARAMS) == 0) return &kParams;
            if (std::strcmp(name, CLAP_EXT_STATE) == 0) return &kState;
            if (std::strcmp(name, CLAP_EXT_AUDIO_PORTS) == 0) return &kPorts;
            if (std::strcmp(name, CLAP_EXT_GUI) == 0) return &kGui;
            return nullptr;
        };
        me->clap.on_main_thread = [](const clap_plugin_t*) {};
        return &me->clap;
    }
    return nullptr;
}
const clap_plugin_factory_t kFactory{count, descriptor, create};

} // namespace

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry{
    CLAP_VERSION_INIT, [](const char*) { return true; }, [] {},
    [](const char* id) -> const void* { return std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &kFactory : nullptr; }};
extern "C" CLAP_EXPORT int zestGuiState() { return gGui; }
