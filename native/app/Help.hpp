// Janela de atalhos (F1).
#pragma once
#include "Theme.hpp"
#include "I18n.hpp"

class Shortcuts final : public juce::Component {
public:
    Shortcuts() { setSize(660, 30 + kCount * kLine); }

    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        for (int i = 0; i < kCount; ++i) {
            const int y = 14 + i * kLine;
            g.setFont(theme::font(13, true));
            g.setColour(theme::accent);
            theme::drawText(g, i18n::tr(theme::utf8(kList[i][0])), 16, y, 190, kLine, juce::Justification::centredLeft);
            g.setFont(theme::font(13));
            g.setColour(theme::text);
            theme::drawText(g, i18n::tr(theme::utf8(kList[i][1])), 214, y, getWidth() - 226, kLine, juce::Justification::centredLeft);
        }
    }

private:
    static constexpr int kLine = 20, kCount = 27;
    static constexpr const char* kList[kCount][2] = {
        {"Espaço", "Tocar / parar"},
        {"Alt+F1", "Buscar qualquer comando pelo nome"},
        {"F10", "Configurações de MIDI (entradas e saída)"},
        {"Shift+clique na Playlist", "Cortar um clipe em dois"},
        {"Ctrl+clique na Playlist", "Silenciar um clipe"},
        {"Alt+Direita / Alt+Esquerda", "Ir para o próximo marcador ou para o anterior"},
        {"Botão direito na régua", "Mudar o tempo ou marcar uma parte da música"},
        {"L", "Alternar entre Pattern e Song"},
        {"F5 · F6 · F7 · F9", "Playlist · Channel Rack · Piano roll · Mixer"},
        {"Alt+F8", "Browser (ou o botão Browser)"},
        {"Esc", "Fechar a janela da frente"},
        {"F4 · F2", "Novo pattern · Renomear pattern"},
        {"+  /  -", "Próximo pattern / anterior"},
        {"Ctrl+Z / Ctrl+Y", "Desfazer / refazer"},
        {"Ctrl+S / Ctrl+O", "Salvar (Shift: salvar como) / abrir"},
        {"Ctrl+R", "Exportar"},
        {"Ctrl+M", "Metrônomo"},
        {"Ctrl+T", "Teclado do computador como piano"},
        {"Z a M  ·  Q a P", "Notas, com o teclado-piano ligado"},
        {"P B D T C E", "Piano roll: desenhar, pintar, apagar, silenciar, cortar, selecionar"},
        {"Ctrl+A C X V B Q", "Selecionar tudo, copiar, recortar, colar, duplicar, quantizar"},
        {"Ctrl+↑ / Ctrl+↓", "Subir ou descer as notas uma oitava"},
        {"Shift+arrastar nota", "Duplicar notas"},
        {"Ctrl+roda do mouse", "Zoom no piano roll"},
        {"Ctrl+clique na luz", "Solo do canal no Channel Rack"},
        {"Ctrl+arrastar knob", "Ajuste fino"},
        {"Duplo clique no knob", "Voltar ao valor padrão"},
    };
};
