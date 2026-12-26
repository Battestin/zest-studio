// A árvore do browser: o que há em cada pasta, seja ela do disco, do projeto aberto ou dos plugins. Aqui não há nada de tela;
// cada nó é achado pelo texto que o identifica, então a lista pode ser refeita a qualquer momento sem perder o que está aberto.
#pragma once
#include "Library.hpp"
#include "Presets.hpp"
#include "Project.hpp"

namespace shelf {

enum class Kind {
    Folder,    // uma pasta que só existe aqui (o projeto, os plugins...)
    Directory, // uma pasta do disco
    Step,      // um momento do histórico; `value` conta do mais antigo (0) ao mais novo
    Pattern,   // `value`: qual
    Part,      // as notas de um canal num pattern; `value`: o pattern, `other`: o canal
    Slot,      // um efeito em uso; `value`: o mixer, `other`: o id do efeito
    Channel,   // um gerador em uso; `value`: o canal
    Remote,    // um controle ligado a um botão de fora ou a uma macro; `value`: qual ligação
    Sound,     // o áudio de um canal ou de um clipe; `value`: o canal
    Instrument, Effect,         // os embutidos; `value`: o tipo
    PluginSynth, PluginEffect,  // os instalados; `value`: o número na lista deles
    Preset,                     // um modelo de fábrica; `value`: qual
    File,
};
enum class Type { Other, Sample, Midi, Preset, Project, Score, Image, Envelope };
constexpr const char* kTypeNames[] = {"", "sample", "midi", "modelo", "projeto", "notas", "imagem", "envelope"};
Type typeOf(const juce::File& file);
/** Os tipos de arquivo que o Zest abre. */
inline bool known(const juce::File& file) { return typeOf(file) != Type::Other; }

struct Node {
    Kind kind = Kind::Folder;
    juce::String id, text, aside; // `aside` vem apagado depois do nome
    juce::File file;
    int value = -1, other = -1;
    juce::String icon;
    juce::uint32 colour = 0; // a cor do nome; 0 nos itens
    bool tall = false;       // as pastas de plugins e modelos têm a linha mais alta
    bool folder() const { return kind == Kind::Folder || kind == Kind::Directory; }
    /** Item que existe fora do projeto: pode ser favorito e ter etiquetas. */
    bool lasting() const { return kind == Kind::File || kind == Kind::Instrument || kind == Kind::Effect || kind == Kind::Directory; }
    Type type() const { return kind == Kind::File ? typeOf(file) : kind == Kind::Preset ? Type::Preset : kind == Kind::Sound ? Type::Sample : Type::Other; }
};
using Nodes = std::vector<Node>;

struct Rules {
    enum Sort { Name, ByType, Date };
    int sort = Name;
    bool group = true;       // separa por tipo antes de ordenar
    bool extensions = false; // o nome do arquivo com o final dele
    bool unknown = false;    // também o que o Zest não abre
};

enum class Tab { All, Project, Plugins, Presets, Sounds, Starred, Folder, Search };

class Shelf {
public:
    Shelf(const Project& project, Library& library) : project_(project), library_(library) {}

    struct Moment {
        juce::String text;
        bool undone = false;
        bool now = false;
    };
    // o que vem de outras partes do app
    std::function<juce::StringArray()> synths, effects, recent;
    std::function<std::vector<Moment>()> moments;
    std::function<juce::String(const MidiLink&)> controlName;
    juce::File home;      // a pasta de dados do app; vazia: as pastas do disco não aparecem
    juce::File documents; // a que o app tem nos documentos da pessoa

    /** O que uma aba mostra no primeiro nível. */
    Nodes roots(Tab tab) const;
    /** O nó com este texto; sem nome quando ele não existe mais. */
    Node find(const juce::String& id, const Rules& rules = {}) const;
    Nodes children(const Node& node, const Rules& rules) const;
    /** O que se procura no disco: todas as pastas, menos as do projeto. */
    juce::Array<juce::File> places() const;
    /** Esquece o que já leu do disco. */
    void forget() { listings_.clear(); }

    Node ofFile(const juce::File& file, const Rules& rules = {}) const;
    Node ofFolder(const juce::File& file) const;

private:
    struct Listing {
        juce::Time changed;
        juce::Array<juce::File> folders, files;
    };
    const Listing& read(const juce::File& folder) const;
    void ofProject(const juce::String& id, Nodes& out) const;
    void ofPlugins(const juce::String& id, Nodes& out) const;
    void ofPresets(const juce::String& id, Nodes& out) const;
    void starred(Nodes& out, const Rules& rules) const;
    Node dressed(Node node) const;
    const Project& project_;
    Library& library_;
    mutable std::map<juce::String, Listing> listings_;
};

/** Os caminhos de todos os arquivos e pastas, lidos aos poucos fora da tela. */
class Index final : private juce::Thread {
public:
    static constexpr int kMost = 60000;
    Index() : juce::Thread("Zest busca") {}
    ~Index() override { stopThread(4000); }
    std::function<void()> onReady; // na thread da interface
    void start(const juce::Array<juce::File>& places);
    bool busy() const { return isThreadRunning(); }
    struct Entry {
        juce::File file;
        bool folder = false;
    };
    std::vector<Entry> entries() const {
        const juce::ScopedLock hold(lock_);
        return entries_;
    }

private:
    void run() override;
    juce::Array<juce::File> places_;
    juce::CriticalSection lock_;
    std::vector<Entry> entries_;
    JUCE_DECLARE_WEAK_REFERENCEABLE(Index)
};

/** O nome diz tudo o que se procura? Cada palavra pode estar em qualquer lugar. */
bool matches(const juce::String& name, const juce::StringArray& words);
/** O que mudou de um momento para o outro do projeto, em poucas palavras. */
juce::String changeName(const Project& before, const Project& after);

} // namespace shelf
