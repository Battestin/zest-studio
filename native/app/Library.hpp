// O que é da pessoa e não do projeto: as pastas que ela pôs no browser, os favoritos, as etiquetas e a aparência que ela
// deu às pastas. Guardado num arquivo JSON na pasta de configurações.
#pragma once
#include <juce_core/juce_core.h>
#include <map>

class Library {
public:
    /** Lê (se existir) e passa a gravar as mudanças em `file`. */
    void open(const juce::File& file) {
        file_ = file;
        folders_.clear();
        favorites_.clear();
        tags_.clear();
        looks_.clear();
        names_ = {"Bateria", "Baixo", "Melodia", "Voz", "Loop", "Efeito"};
        const auto data = juce::JSON::parse(file.loadFileAsString());
        const auto each = [&](const char* key, const std::function<void(const juce::String&)>& take) {
            if (const auto* list = data.getProperty(key, {}).getArray())
                for (const auto& v : *list) take(v.toString());
        };
        const auto folder = [&](const juce::String& path) { if (juce::File::isAbsolutePath(path)) folders_.addIfNotAlreadyThere(juce::File(path)); };
        folder(data.getProperty("folder", {}).toString()); // até a versão com uma pasta só
        each("folders", folder);
        each("favorites", [&](const juce::String& id) { favorites_.addIfNotAlreadyThere(id); });
        if (data.hasProperty("tagNames")) names_.clear();
        each("tagNames", [&](const juce::String& name) { names_.addIfNotAlreadyThere(name); });
        if (const auto* object = data.getProperty("tags", {}).getDynamicObject())
            for (const auto& entry : object->getProperties())
                if (const auto* list = entry.value.getArray()) {
                    juce::StringArray names;
                    for (const auto& v : *list) names.add(v.toString());
                    for (const auto& name : names) names_.addIfNotAlreadyThere(name);
                    if (!names.isEmpty()) tags_[entry.name.toString()] = names;
                }
        if (const auto* object = data.getProperty("looks", {}).getDynamicObject())
            for (const auto& entry : object->getProperties())
                looks_[entry.name.toString()] = {static_cast<juce::uint32>(static_cast<juce::int64>(entry.value.getProperty("colour", 0))), entry.value.getProperty("icon", {}).toString()};
    }

    // ---- as pastas da pessoa ----
    const juce::Array<juce::File>& folders() const { return folders_; }
    void addFolder(const juce::File& folder) {
        if (!folder.isDirectory()) return;
        folders_.addIfNotAlreadyThere(folder);
        save();
    }
    /** Só sai da lista: nada é apagado do disco. */
    void removeFolder(const juce::File& folder) {
        folders_.removeFirstMatchingValue(folder);
        save();
    }

    // Um item é identificado por texto: "inst:3", "fx:5" ou "file:/caminho/do/arquivo.wav".
    const juce::StringArray& favorites() const { return favorites_; }
    bool isFavorite(const juce::String& id) const { return favorites_.contains(id); }
    void toggleFavorite(const juce::String& id) {
        if (isFavorite(id)) favorites_.removeString(id);
        else favorites_.add(id);
        save();
    }

    // ---- etiquetas ----
    const juce::StringArray& tagNames() const { return names_; }
    juce::StringArray tagsOf(const juce::String& id) const {
        const auto found = tags_.find(id);
        return found == tags_.end() ? juce::StringArray() : found->second;
    }
    void toggleTag(const juce::String& id, const juce::String& tag) {
        auto& names = tags_[id];
        if (names.contains(tag)) names.removeString(tag);
        else names.add(tag);
        if (names.isEmpty()) tags_.erase(id);
        names_.addIfNotAlreadyThere(tag);
        save();
    }
    void renameTag(const juce::String& from, const juce::String& to) {
        const int at = names_.indexOf(from);
        if (at < 0 || to.isEmpty() || names_.contains(to)) return;
        names_.set(at, to);
        for (auto& [id, names] : tags_)
            if (const int own = names.indexOf(from); own >= 0) names.set(own, to);
        save();
    }
    /** Tira a etiqueta da lista e de todos os itens. */
    void deleteTag(const juce::String& tag) {
        names_.removeString(tag);
        for (auto it = tags_.begin(); it != tags_.end();) {
            it->second.removeString(tag);
            it = it->second.isEmpty() ? tags_.erase(it) : std::next(it);
        }
        save();
    }
    /** Os itens marcados com alguma destas etiquetas ou, com `all`, com todas elas. */
    juce::StringArray tagged(const juce::StringArray& wanted, bool all) const {
        juce::StringArray out;
        for (const auto& [id, names] : tags_) {
            int found = 0;
            for (const auto& tag : wanted) found += names.contains(tag) ? 1 : 0;
            if (all ? found == wanted.size() : found > 0) out.add(id);
        }
        return out;
    }

    // ---- a aparência das pastas ----
    struct Look {
        juce::uint32 colour = 0; // 0: a de sempre
        juce::String icon;       // vazio: o de sempre
    };
    Look look(const juce::String& id) const {
        const auto found = looks_.find(id);
        return found == looks_.end() ? Look() : found->second;
    }
    void setLook(const juce::String& id, const Look& look) {
        if (look.colour == 0 && look.icon.isEmpty()) looks_.erase(id);
        else looks_[id] = look;
        save();
    }

private:
    static juce::var listOf(const juce::StringArray& words) {
        juce::Array<juce::var> list;
        for (const auto& word : words) list.add(word);
        return list;
    }
    void save() const {
        if (file_ == juce::File()) return;
        auto* root = new juce::DynamicObject();
        juce::StringArray paths;
        for (const auto& folder : folders_) paths.add(folder.getFullPathName());
        root->setProperty("folders", listOf(paths));
        root->setProperty("favorites", listOf(favorites_));
        root->setProperty("tagNames", listOf(names_));
        auto* tags = new juce::DynamicObject();
        for (const auto& [id, names] : tags_) tags->setProperty(juce::Identifier(id), listOf(names));
        root->setProperty("tags", juce::var(tags));
        auto* looks = new juce::DynamicObject();
        for (const auto& [id, look] : looks_) {
            auto* one = new juce::DynamicObject();
            one->setProperty("colour", static_cast<juce::int64>(look.colour));
            one->setProperty("icon", look.icon);
            looks->setProperty(juce::Identifier(id), juce::var(one));
        }
        root->setProperty("looks", juce::var(looks));
        file_.getParentDirectory().createDirectory();
        file_.replaceWithText(juce::JSON::toString(juce::var(root)));
    }

    juce::File file_;
    juce::Array<juce::File> folders_;
    juce::StringArray favorites_, names_{"Bateria", "Baixo", "Melodia", "Voz", "Loop", "Efeito"};
    std::map<juce::String, juce::StringArray> tags_;
    std::map<juce::String, Look> looks_;
};
