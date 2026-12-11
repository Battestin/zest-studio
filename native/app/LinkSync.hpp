// Ableton Link: tempo, play e stop combinados com outros programas na mesma rede.
// O Link (GPL-2.0 ou posterior) fica isolado no .cpp; sem ele baixado, o app compila sem a função.
#pragma once
#include <memory>

class LinkSync {
public:
    LinkSync();
    ~LinkSync();
    static bool available(); // o app foi compilado com o Link?

    void enable(bool on, double tempo);
    bool enabled() const;
    int peers() const; // quantos outros programas estão ligados
    double tempo() const;
    void setTempo(double bpm);
    bool playing() const;
    void setPlaying(bool playing);
    /** Quanto falta para o próximo compasso (de 4 tempos) da sessão, em segundos. */
    double secondsToNextBar() const;

private:
    struct Session;
    std::unique_ptr<Session> session_;
};
