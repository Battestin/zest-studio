// As janelas pequenas da Playlist: as propriedades dos clipes de áudio, o que copiar junto com uma pista e de onde juntar
// outro arranjo.
#pragma once
#include "Arrange.hpp"
#include "Dialog.hpp"

/** Fica aberta enquanto se mexe na Playlist e acompanha a escolha. */
class ClipProperties : public Dialog {
public:
    using Dialog::Dialog;
    struct Host {
        std::function<void()> before; // antes da primeira mudança de um gesto
        std::function<void()> after;  // depois de cada uma
        std::function<void(int channel)> openChannel;
    };
    /** Os clipes que ela mostra; os que não são de áudio não contam. */
    virtual void show(const arrange::Chosen& which) = 0;
};
std::unique_ptr<ClipProperties> makeClipProperties(Project& project, ClipProperties::Host host);

/** `place`: 0 no começo da música, 1 onde ela está, 2 no fim. */
/** Quantos marcadores pôr na área de performance e a distância entre eles, em compassos. */
std::unique_ptr<Dialog> makeMarkersWindow(std::function<void(int count, float bars)> done);
std::unique_ptr<Dialog> makeBringWindow(const juce::StringArray& names, std::function<void(int from, int place, arrange::Blend how)> done);
