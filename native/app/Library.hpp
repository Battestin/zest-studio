// O que é da pessoa e não do projeto: a pasta de áudios dela, os favoritos e as etiquetas.
// Guardado num arquivo JSON na pasta de configurações.
#pragma once
#include <juce_core/juce_core.h>
#include <map>

class Library {
public:
    static constexpr int kMaxFiles = 500;
    static juce::StringArray allTags() {
        return {"Bateria", "Baixo", "Melodia", "Voz", "Loop", "Efeito"};
    }

    /** Lê (se existir) e passa a gravar as mudanças em `file`. */
    void open(const juce::File& file) {
        file_ = file;
        folder_ = juce::File();
        favorites_.clear();
        tags_.clear();
        const auto data = juce::JSON::parse(file.loadFileAsString());
        const auto folder = data.getProperty("folder", {}).toString();
        if (juce::File::isAbsolutePath(folder)) folder_ = juce::File(folder);
        if (const auto* list = data.getProperty("favorites", {}).getArray())
            for (const auto& v : *list) favorites_.addIfNotAlreadyThere(v.toString());
        if (const auto* object = data.getProperty("tags", {}).getDynamicObject())
            for (const auto& entry : object->getProperties())
                if (const auto* list = entry.value.getArray()) {
                    juce::StringArray names;
                    for (const auto& v : *list) names.add(v.toString());
                    tags_[entry.name.toString()] = names;
                }
        scan();
    }

    const juce::File& folder() const { return folder_; }
    void setFolder(const juce::File& folder) {
        folder_ = folder;
        scan();
        save();
    }
    /** Os áudios da pasta (e das subpastas), em ordem de nome. */
    const juce::Array<juce::File>& files() const { return files_; }
    void scan() {
        files_.clear();
        if (!folder_.isDirectory()) return;
        for (const auto& entry : juce::RangedDirectoryIterator(folder_, true, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3")) {
            files_.add(entry.getFile());
            if (files_.size() >= kMaxFiles) break;
        }
        files_.sort();
    }

    // Um item é identificado por texto: "inst:3", "fx:5" ou "file:/caminho/do/arquivo.wav".
    const juce::StringArray& favorites() const { return favorites_; }
    bool isFavorite(const juce::String& id) const { return favorites_.contains(id); }
    void toggleFavorite(const juce::String& id) {
        if (isFavorite(id)) favorites_.removeString(id);
        else favorites_.add(id);
        save();
    }
    juce::StringArray tagsOf(const juce::String& id) const {
        const auto found = tags_.find(id);
        return found == tags_.end() ? juce::StringArray() : found->second;
    }
    void toggleTag(const juce::String& id, const juce::String& tag) {
        auto& names = tags_[id];
        if (names.contains(tag)) names.removeString(tag);
        else names.add(tag);
        if (names.isEmpty()) tags_.erase(id);
        save();
    }

private:
    void save() const {
        if (file_ == juce::File()) return;
        auto* root = new juce::DynamicObject();
        root->setProperty("folder", folder_ == juce::File() ? juce::String() : folder_.getFullPathName());
        juce::Array<juce::var> favorites;
        for (const auto& id : favorites_) favorites.add(id);
        root->setProperty("favorites", favorites);
        auto* tags = new juce::DynamicObject();
        for (const auto& [id, names] : tags_) {
            juce::Array<juce::var> list;
            for (const auto& name : names) list.add(name);
            tags->setProperty(juce::Identifier(id), list);
        }
        root->setProperty("tags", juce::var(tags));
        file_.getParentDirectory().createDirectory();
        file_.replaceWithText(juce::JSON::toString(juce::var(root)));
    }

    juce::File file_, folder_;
    juce::Array<juce::File> files_;
    juce::StringArray favorites_;
    std::map<juce::String, juce::StringArray> tags_;
};
