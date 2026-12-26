// O modo performance da Playlist: o que está antes do marcador de começo não toca com a música, é disparado na hora. Cada
// pista toca um clipe por vez, e as escolhas dela (TrackInfo::Live) dizem quando ele entra e o que vem depois. Sem interface.
#pragma once
#include "Arrange.hpp"
#include "Project.hpp"
#include <map>

namespace live {
using arrange::Chosen;

/** Um clipe da área de performance? */
bool inZone(const Project& project, const Clip& clip);
/** As colunas da área: de um marcador ao outro ou, sem nenhum, uma por compasso. */
std::vector<juce::Range<float>> columns(const Project& project);
/** A coluna em que o passo está; -1 fora da área. */
int columnAt(const Project& project, float step);
/** Os clipes que começam na coluna, de cima para baixo e da esquerda para a direita. */
Chosen inColumn(const Project& project, int column);
/** O que entra junto com este clipe: o grupo dele, o grupo da pista dele na mesma coluna ou a coluna toda. */
Chosen sceneOf(const Project& project, size_t clip);

/** Prepara o projeto: `count` marcadores, um a cada `spacing` passos, com a música que já existe depois deles. */
bool prepare(Project& project, int count, float spacing, const juce::String& name);

struct How {
    bool queue = false; // entra depois do que está tocando
    bool now = false;   // sem esperar a divisão
    bool alone = false; // as pistas que não têm nada na cena param
};

class Player {
public:
    /** A música vai começar em `at`: os clipes da área que não estão mudos já entram. */
    void start(Project& project, float at);
    void stop() { running_ = false, tracks_.clear(); }
    bool running() const { return running_; }

    void press(Project& project, size_t clip, float now, How how);
    /** Um clipe por pista. Onde há mais de um, cada vez entra o seguinte. */
    void scene(Project& project, const Chosen& which, float now, How how);
    /** O botão, a tecla ou o pad que disparou estas pistas foi solto. */
    void release(Project& project, const std::vector<int>& tracks, float now);
    void halt(Project& project, int track, float now, bool atOnce);
    /** As escolhas da pista mudaram: refaz o que ainda não foi pedido. */
    void replan(Project& project, int track);
    /** As pistas disparadas pelo último press() ou scene(). */
    const std::vector<int>& touched() const { return touched_; }

    /** Marca o que vem pela frente. Verdadeiro se o que o motor tem já não serve. */
    bool advance(Project& project, float now);
    /** A música como se ouve: o que já existe depois do marcador, com os disparos por cima nas pistas deles. */
    std::vector<Clip> song(const Project& project) const { return laid(project, now_ - 32, kMaxSongSteps); }
    /** Os disparos do trecho viram clipes da música. */
    void keep(Project& project, float from, float to);
    /** O que tocou antes disso não vai ser guardado. */
    void forget(float before);

    /** O clipe que a pista toca agora, ou -1. */
    int heard(int track) const;
    /** Quanto dele já tocou, de 0 a 1. */
    float progress(int track) const;

    juce::Random dice;

private:
    struct Part {
        size_t source = 0; // o clipe da área
        Clip clip;         // e a cópia dele, no lugar em que toca
        float end = 0;
        bool asked = false; // disparado ou na fila; os outros são a continuação, e mudam se algo for disparado
    };
    struct Track {
        std::vector<Part> parts;
        bool holding = false, stopping = false; // stopping: mandaram parar; só espera a hora
        int pressed = -1; // disparado, ainda esperando a hora
        float pressedAt = 0;
    };
    struct Moment {
        float at = 0, skip = 0;
    };
    static constexpr float kAhead = 64, kLess = 32; // passos já marcados, e com quantos marca mais

    bool valid(const Project& project) const;
    float margin(const Project& project) const { return 0.03f * project.tempo / 15; } // o tempo de a troca chegar ao motor
    Moment moment(const Project& project, int track, size_t clip, float now, bool atOnce) const;
    float hop(const Project& project, int sync, size_t clip) const;
    float size(const Project& project, size_t clip) const;
    void place(const Project& project, int track, size_t clip, Moment when, bool asked);
    void cut(const Project& project, Track& track, float at);
    std::optional<size_t> next(const Project& project, int track, size_t after, bool moving);
    void plan(const Project& project, int track);
    void show(Project& project) const;
    std::vector<Clip> laid(const Project& project, float from, float to) const;
    const Part* sounding(int track) const;

    std::map<int, Track> tracks_; // o endereço de cada uma não muda
    std::vector<int> touched_;
    float now_ = 0;
    bool running_ = false;
};
} // namespace live
