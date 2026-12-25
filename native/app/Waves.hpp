// O desenho das ondas: o pico de cada pedacinho de um áudio, calculado uma vez só e usado por todos os que mostram o
// mesmo som.
#pragma once
#include "Project.hpp"

class Wave {
public:
    explicit Wave(std::shared_ptr<const zest::SampleData> sample) : sample_(std::move(sample)) {
        if (sample_ != nullptr && !sample_->left.empty() && sample_->rate > 0) peaks_ = peaksOf(sample_);
    }
    bool empty() const { return peaks_ == nullptr; }
    double seconds() const { return empty() ? 0 : secondsOf(*sample_); }
    /** O maior pico entre dois momentos do arquivo, em segundos: de 0 a 1. */
    float peak(double from, double to) const {
        if (empty()) return 0;
        if (from > to) std::swap(from, to);
        const auto size = static_cast<double>(sample_->left.size());
        const double first = juce::jmax(0.0, from * sample_->rate), last = juce::jmin(size, to * sample_->rate);
        if (first >= size || last <= 0) return 0;
        float most = 0;
        if (last - first < kFrames) { // de perto, as próprias amostras
            for (auto i = static_cast<size_t>(first); i < juce::jmin(sample_->left.size(), static_cast<size_t>(last) + 1); ++i)
                most = juce::jmax(most, std::abs(sample_->left[i]), std::abs(sample_->right[i]));
            return juce::jmin(1.0f, most);
        }
        for (auto i = static_cast<size_t>(first) / kFrames; i <= juce::jmin(peaks_->size() - 1, static_cast<size_t>(last) / kFrames); ++i) most = juce::jmax(most, (*peaks_)[i]);
        return most;
    }

private:
    static constexpr size_t kFrames = 512;
    using Peaks = std::shared_ptr<const std::vector<float>>;
    static Peaks peaksOf(const std::shared_ptr<const zest::SampleData>& sample) {
        struct Known {
            std::weak_ptr<const zest::SampleData> sample;
            Peaks peaks;
        };
        static std::vector<Known> all;
        all.erase(std::remove_if(all.begin(), all.end(), [](const Known& k) { return k.sample.expired(); }), all.end());
        for (const auto& k : all)
            if (k.sample.lock() == sample) return k.peaks;
        auto peaks = std::make_shared<std::vector<float>>();
        const size_t length = sample->left.size();
        peaks->reserve(length / kFrames + 1);
        for (size_t from = 0; from < length; from += kFrames) {
            float most = 0;
            for (size_t i = from; i < juce::jmin(length, from + kFrames); ++i) most = juce::jmax(most, std::abs(sample->left[i]), std::abs(sample->right[i]));
            peaks->push_back(juce::jmin(1.0f, most));
        }
        all.push_back({sample, peaks});
        return peaks;
    }

    std::shared_ptr<const zest::SampleData> sample_;
    Peaks peaks_;
};
