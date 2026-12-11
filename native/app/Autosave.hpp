// Salvamento automático: uma cópia do projeto na pasta de configuração do usuário.
#pragma once
#include <chrono>
#include <future>
#include "Project.hpp"

class Autosave {
public:
    explicit Autosave(juce::File folder) : folder_(std::move(folder)) {}

    juce::File file() const { return folder_.getChildFile("autosave.zestproj"); }

    /** Grava agora. `matchesSavedFile`: o usuário já salvou exatamente isto num arquivo dele. */
    juce::Result write(const Project& project, bool matchesSavedFile) {
        wait();
        return writeNow(project, matchesSavedFile);
    }

    /**
     * Grava em segundo plano, para a tela não travar com samples grandes.
     * false se a gravação anterior ainda não terminou: tente de novo depois.
     */
    bool start(const Project& project, bool matchesSavedFile) {
        if (busy()) return false;
        wait();
        pending_ = std::async(std::launch::async, [this, copy = project, matchesSavedFile] {
            return writeNow(copy, matchesSavedFile);
        });
        return true;
    }

    /** Espera a gravação em andamento. */
    void wait() {
        if (pending_.valid()) lastResult_ = pending_.get();
    }

    /** Erro da última gravação em segundo plano que terminou (vazio se deu certo). */
    juce::String takeError() {
        if (!busy()) wait();
        const auto error = lastResult_.getErrorMessage();
        lastResult_ = juce::Result::ok();
        return error;
    }

    /**
     * Traz o projeto da última vez. false se não havia nada para trazer.
     * Um arquivo estragado é guardado de lado, para não ser sobrescrito.
     */
    bool restore(Project& project, bool& matchesSavedFile, juce::String& problem) {
        wait();
        if (!file().existsAsFile()) return false;
        const auto result = project.load(file());
        if (result.failed()) {
            const auto kept = folder_.getNonexistentChildFile("autosave-com-problema", ".zestproj");
            file().moveFileTo(kept);
            problem = juce::String::fromUTF8("Não foi possível recuperar o último projeto. O arquivo foi guardado em ")
                      + kept.getFullPathName();
            return false;
        }
        matchesSavedFile = marker().existsAsFile();
        return true;
    }

private:
    bool busy() const {
        return pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    }
    juce::Result writeNow(const Project& project, bool matchesSavedFile) const {
        const auto made = folder_.createDirectory();
        if (made.failed()) return made;
        // enquanto grava, considera "não salvo": se algo falhar no meio, o aviso aparece
        marker().deleteFile();
        const auto result = project.save(file()); // grava num temporário e troca de uma vez
        if (result.wasOk() && matchesSavedFile) marker().create();
        return result;
    }
    juce::File marker() const { return folder_.getChildFile("autosave.salvo"); }

    juce::File folder_;
    juce::Result lastResult_ = juce::Result::ok();
    std::future<juce::Result> pending_; // por último: ao destruir, espera antes de soltar o resto
};
