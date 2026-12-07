#pragma once

#include "scene.hpp"

class SceneHistory {
    struct Entry {
        std::vector<Object> objects;
        size_t revision;
        std::optional<Navigation> view;
        int renamedNode = -1;
        std::optional<Materials> materials;
        std::optional<std::map<int, std::string>> cuts;
        std::optional<RenderRange> range;
        std::optional<ColorPalette> palette;
        std::optional<Sequence> sequence;
        std::optional<RecordSet> recordSet;
        std::optional<std::map<std::string, AnimationClip>> clips;
        std::optional<ImageCatalog> images;
    };
    static constexpr size_t limit = 32;
    std::vector<Entry> undoStack, redoStack;
    size_t nextRevision = 0;
    size_t revision = 0, savedRevision = 0;

    bool restore(Scene& scene, Navigation& nav, std::string& selection, std::vector<Entry>& from,
                 std::vector<Entry>& to) {
        if (from.empty()) return false;
        auto& entry = from.back();
        if (entry.view) {
            std::swap(nav, *entry.view);
        } else {
            if (entry.renamedNode >= 0) {
                const auto& oldName = scene.objects[entry.renamedNode].name;
                const auto& newName = entry.objects[entry.renamedNode].name;
                if (selection == oldName) selection = newName;
                if (nav.focus && nav.focus->node == oldName) nav.focus->node = newName;
            }
            if (entry.materials) scene.materials.swap(*entry.materials);
            if (entry.cuts) scene.cameraCuts.swap(*entry.cuts);
            if (entry.range) std::swap(scene.renderRange, *entry.range);
            if (entry.recordSet) scene.recordSet.swap(*entry.recordSet);
            if (entry.images) scene.images.swap(*entry.images);
            if (entry.palette) scene.palette.swap(*entry.palette);
            if (entry.sequence) std::swap(scene.sequence, *entry.sequence);
            if (entry.clips) scene.clips.swap(*entry.clips);
            scene.objects.swap(entry.objects);
            scene.syncSequenceMaterials();
            std::swap(revision, entry.revision);
        }
        to.push_back(std::move(entry));
        from.pop_back();
        return true;
    }

    void push(Entry entry) {
        undoStack.push_back(std::move(entry));
        if (undoStack.size() > limit) undoStack.erase(undoStack.begin());
        redoStack.clear();
    }

public:
    SceneHistory() {
        undoStack.reserve(limit + 1);
        redoStack.reserve(limit + 1);
    }

    void record(std::vector<Object> before, int renamedNode = -1,
                std::optional<Materials> materials = {}, std::optional<std::map<int, std::string>> cuts = {},
                std::optional<RenderRange> range = {}, std::optional<Sequence> sequence = {},
                std::optional<std::map<std::string, AnimationClip>> clips = {}, std::optional<RecordSet> recording = {},
                std::optional<ImageCatalog> images = {}) {
        push({std::move(before), revision, std::nullopt, renamedNode, std::move(materials), std::move(cuts), range, {}, std::move(sequence), std::move(recording), std::move(clips),std::move(images)});
        revision = ++nextRevision;
    }

    void recordImages(const Scene& scene) {
        Entry entry{scene.objects, revision, {}};
        entry.images = scene.images;
        push(std::move(entry));
        revision = ++nextRevision;
    }

    void recordPalette(const Scene& scene) {
        Entry entry{scene.objects, revision, {}};
        entry.palette = scene.palette;
        push(std::move(entry));
        revision = ++nextRevision;
    }

    void recordView(Navigation before, const Navigation& after) {
        if (!(before == after)) push({{}, 0, std::move(before)});
    }

    bool step(Scene& scene, Navigation& nav, std::string& selection, bool redo) {
        return redo ? restore(scene, nav, selection, redoStack, undoStack) :
                      restore(scene, nav, selection, undoStack, redoStack);
    }
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    bool dirty() const { return revision != savedRevision; }
    void markSaved() { savedRevision = revision; }
};
