#include "Playlist.hpp"
#include "I18n.hpp"

namespace {
constexpr int kRuler = 22, kGutter = 90;
juce::Colour patternColour(int index) {
    const juce::uint32 colours[] = {0xff5fae8b, 0xffc98a4b, 0xff6d93c9, 0xffb56f94, 0xff9a82c4, 0xffb9a94f};
    return juce::Colour(colours[index % 6]);
}
} // namespace

float Playlist::xFor(float step) const { return kGutter + step * stepWidth_ - scrollX_; }
int Playlist::yFor(int track) const { return kRuler + track * rowHeight_ - juce::roundToInt(scrollY_); }
float Playlist::stepAt(int x) const { return (static_cast<float>(x - kGutter) + scrollX_) / stepWidth_; }
int Playlist::trackAt(int y) const {
    return static_cast<int>(std::floor((static_cast<float>(y - kRuler) + scrollY_) / rowHeight_));
}
juce::Point<int> Playlist::pointFor(float step, int track) const {
    return {juce::roundToInt(std::ceil(xFor(step))) + 1, yFor(track) + rowHeight_ / 2};
}

void Playlist::clampScroll() {
    const float maxX = juce::jmax(0.0f, (project_.songLength() + 256) * stepWidth_ - static_cast<float>(getWidth() - kGutter));
    const float maxY = juce::jmax(0.0f, static_cast<float>(kTracks * rowHeight_ - (getHeight() - kRuler)));
    scrollX_ = juce::jlimit(0.0f, maxX, scrollX_);
    scrollY_ = juce::jlimit(0.0f, maxY, scrollY_);
}

void Playlist::refresh() {
    drag_ = Drag::None;
    clampScroll();
    repaint();
}

void Playlist::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff2a3036));
    const int firstTrack = juce::jmax(0, trackAt(kRuler)), lastTrack = juce::jmin(kTracks - 1, trackAt(getHeight()));
    const int firstStep = juce::jmax(0, static_cast<int>(stepAt(kGutter)));
    const int lastStep = static_cast<int>(stepAt(getWidth())) + 1;

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(kGutter, kRuler, juce::jmax(0, getWidth() - kGutter), juce::jmax(0, getHeight() - kRuler));
        for (int t = firstTrack; t <= lastTrack; ++t) {
            g.setColour(juce::Colour(t % 2 ? 0xff2c3339 : 0xff30383f));
            g.fillRect(kGutter, yFor(t), getWidth(), rowHeight_ - 1);
        }
        // trecho a trecho: cada um pode ter um compasso diferente
        for (double at = 0; at <= lastStep;) {
            const auto section = project_.meterAt(at);
            const int beat = section.meter.beatSteps(), length = section.meter.barSteps();
            const double end = juce::jmin(section.end, static_cast<double>(lastStep) + 1);
            const int skip = juce::jmax(0, static_cast<int>((firstStep - section.start) / beat));
            for (int n = skip; section.start + n * beat < end; ++n) {
                const bool bar = (n * beat) % length == 0;
                if (!bar && stepWidth_ * static_cast<float>(beat) < 16) continue;
                g.setColour(juce::Colour(bar ? 0xff5b6670 : 0xff3d454d));
                g.fillRect(juce::roundToInt(xFor(static_cast<float>(section.start + n * beat))), kRuler, 1, getHeight());
            }
            at = section.end;
        }
        for (const auto& clip : project_.clips) {
            const juce::Rectangle<float> r(xFor(clip.start), static_cast<float>(yFor(clip.track) + 1),
                                           project_.clipLength(clip) * stepWidth_ - 1, rowHeight_ - 3);
            if (!r.intersects(g.getClipBounds().toFloat())) continue;
            if (clip.isAudio()) {
                paintAudio(g, clip, r);
                continue;
            }
            if (clip.isAutomation()) {
                paintAutomation(g, clip, r);
                continue;
            }
            const auto& pattern = project_.patterns[static_cast<size_t>(clip.pattern)];
            const float alpha = clip.muted || project_.trackMuted(clip.track) ? 0.35f : 1.0f;
            g.setColour(patternColour(clip.pattern).withAlpha(alpha));
            g.fillRect(r);
            g.setColour(juce::Colours::black.withAlpha(0.55f * alpha));
            const float loop = project_.lengthOf(pattern);
            for (float offset = 0; offset < clip.length; offset += loop)
                for (const auto& n : pattern.notes) {
                    if (offset + n.start >= clip.length) continue;
                    const float width = juce::jmin(n.length, clip.length - offset - n.start) * stepWidth_ - 1;
                    g.fillRect(juce::Rectangle<float>(r.getX() + (offset + n.start) * stepWidth_,
                                                      r.getY() + 14 + (1 - n.key / 120.0f) * 14, juce::jmax(1.0f, width), 2));
                }
            g.setColour(juce::Colour(0xff101416).withAlpha(alpha));
            g.setFont(theme::font(10, true));
            g.drawText(i18n::tr(pattern.name), r.withHeight(13).withTrimmedLeft(4), juce::Justification::centredLeft, true);
        }
    }

    g.setColour(juce::Colour(0xff20252a));
    g.fillRect(0, 0, getWidth(), kRuler);
    if (project_.loopOn) { // o trecho que se repete
        const float from = juce::jmax(static_cast<float>(kGutter), xFor(project_.loopStart)), to = xFor(project_.loopEnd);
        if (to > from) {
            g.setColour(theme::accent.withAlpha(0.35f));
            g.fillRect(juce::Rectangle<float>(from, 0, to - from, kRuler));
            g.setColour(theme::accent);
            g.fillRect(juce::Rectangle<float>(from, kRuler - 3, to - from, 3));
        }
    }
    g.setColour(theme::muted);
    g.setFont(theme::font(11));
    for (double at = 0; at <= lastStep;) {
        const auto section = project_.meterAt(at);
        const int length = section.meter.barSteps();
        const int every = stepWidth_ * static_cast<float>(length) < 30 ? 4 : 1;
        const double end = juce::jmin(section.end, static_cast<double>(lastStep) + 1);
        for (int n = juce::jmax(0, static_cast<int>((firstStep - section.start) / length)); section.start + n * length < end; ++n) {
            const int bar = section.firstBar + n;
            const int x = juce::roundToInt(xFor(static_cast<float>(section.start + n * length)));
            if (bar % every != 0 || x < kGutter) continue;
            g.fillRect(x, 10, 1, 10);
            g.drawText(i18n::tr(juce::String(bar + 1)), x + 4, 0, 40, kRuler, juce::Justification::centredLeft);
        }
        at = section.end;
    }
    for (const auto& change : project_.meterChanges) { // mudanças de compasso
        const float x = xFor(change.step);
        if (x < kGutter || x > static_cast<float>(getWidth())) continue;
        g.setColour(theme::text);
        g.setFont(theme::font(9, true));
        g.drawText(i18n::tr(juce::String(change.meter.numerator) + "/" + juce::String(change.meter.denominator)),
                   juce::Rectangle<float>(x + 16, 0, 28, 12), juce::Justification::centredLeft, false);
    }

    g.setFont(theme::font(9, true));
    for (const auto& change : project_.tempoChanges) { // mudanças de BPM
        const float x = xFor(change.step);
        if (x < kGutter || x > static_cast<float>(getWidth())) continue;
        const juce::Rectangle<float> flag(x, 2, 30, 12);
        g.setColour(theme::green);
        g.fillRect(juce::Rectangle<float>(x, 2, 1.5f, kRuler - 2));
        g.fillRoundedRectangle(flag, 2.0f);
        g.setColour(theme::line);
        g.drawText(i18n::tr(juce::String(juce::roundToInt(change.bpm)) + (change.ramp ? juce::String(">") : juce::String())), flag,
                   juce::Justification::centred, false);
    }
    for (const auto& marker : project_.markers) { // nomes das partes da música
        const float x = xFor(marker.step);
        if (x < kGutter || x > static_cast<float>(getWidth())) continue;
        const float width = juce::jlimit(24.0f, 90.0f, static_cast<float>(marker.name.length()) * 6.0f + 10);
        const juce::Rectangle<float> flag(x, kRuler - 12, width, 11);
        g.setColour(theme::accent);
        g.fillRect(juce::Rectangle<float>(x, 2, 1.5f, kRuler - 2));
        g.fillRoundedRectangle(flag, 2.0f);
        g.setColour(theme::line);
        g.drawText(i18n::tr(marker.name), flag.withTrimmedLeft(4), juce::Justification::centredLeft, true);
    }

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(0, kRuler, kGutter, juce::jmax(0, getHeight() - kRuler));
        for (int t = firstTrack; t <= lastTrack; ++t) {
            g.setColour(theme::panel2);
            g.fillRect(0, yFor(t), kGutter - 2, rowHeight_ - 1);
            const auto& info = project_.tracks[static_cast<size_t>(t)];
            const int indent = info.grouped ? 10 : 0;
            if (const auto colour = project_.tracks[static_cast<size_t>(project_.groupOf(t))].colour; info.colour != 0 || (info.grouped && colour != 0)) {
                g.setColour(juce::Colour(info.colour != 0 ? info.colour : colour));
                g.fillRect(indent, yFor(t), 4, rowHeight_ - 1);
            }
            if (info.grouped) { // o risco que liga ao grupo
                g.setColour(theme::muted);
                g.fillRect(6, yFor(t), 1, rowHeight_ / 2);
                g.fillRect(6, yFor(t) + rowHeight_ / 2, 5, 1);
            }
            g.setColour(project_.trackMuted(t) ? juce::Colour(0xff555d64) : theme::green);
            g.fillEllipse(static_cast<float>(kGutter - 18), static_cast<float>(yFor(t) + rowHeight_ / 2 - 4), 8, 8);
            g.setColour(project_.soloTrack == t ? theme::accent : theme::text);
            g.setFont(theme::font(11));
            g.drawText(i18n::tr(project_.trackName(t)), 8 + indent, yFor(t), kGutter - 28 - indent, rowHeight_, juce::Justification::centredLeft, true);
        }
    }

    if (playhead_ >= 0 && xFor(playhead_) >= kGutter) {
        g.setColour(theme::green);
        g.fillRect(juce::Rectangle<float>(xFor(playhead_) - 1, 0, 2, static_cast<float>(getHeight())));
    }
}

/** O desenho da onda: o pico de cada pedacinho do arquivo, calculado uma vez só. */
const std::vector<float>& Playlist::peaksOf(const std::shared_ptr<const zest::SampleData>& sample) {
    waves_.erase(std::remove_if(waves_.begin(), waves_.end(), [](const Wave& w) { return w.sample.expired(); }), waves_.end());
    for (const auto& w : waves_)
        if (w.sample.lock() == sample) return w.peaks;
    Wave wave{sample, {}};
    const size_t length = sample->left.size();
    wave.peaks.reserve(length / kPeakFrames + 1);
    for (size_t from = 0; from < length; from += kPeakFrames) {
        float peak = 0;
        for (size_t i = from; i < juce::jmin(length, from + kPeakFrames); ++i)
            peak = juce::jmax(peak, std::abs(sample->left[i]), std::abs(sample->right[i]));
        wave.peaks.push_back(juce::jmin(1.0f, peak));
    }
    waves_.push_back(std::move(wave));
    return waves_.back().peaks;
}

void Playlist::paintAudio(juce::Graphics& g, const Clip& clip, juce::Rectangle<float> r) {
    const auto& channel = project_.channels[static_cast<size_t>(clip.channel)];
    const float alpha = clip.muted || project_.trackMuted(clip.track) ? 0.35f : 1.0f;
    g.setColour(juce::Colour(colourOf(channel)).withAlpha(alpha));
    g.fillRect(r);
    if (channel.sample != nullptr) {
        const auto& peaks = peaksOf(channel.sample);
        const double perPeak = static_cast<double>(kPeakFrames) / channel.sample->rate; // segundos
        const double begin = project_.secondsAt(clip.start, Mode::Song);
        const double speed = project_.clipSpeed(clip);
        auto timeAt = [&](int x) {
            const double passed = project_.secondsAt(juce::jmax(0.0f, stepAt(x)), Mode::Song) - begin;
            return zest::warped(clip.warp, clip.offset + passed * speed); // o desenho mostra o que se ouve
        };
        const auto seen = r.getSmallestIntegerContainer().getIntersection(g.getClipBounds());
        const float middle = r.getY() + 13 + (r.getHeight() - 14) / 2, half = (r.getHeight() - 15) / 2;
        g.setColour(juce::Colours::black.withAlpha(0.6f * alpha));
        for (int x = seen.getX(); x < seen.getRight(); ++x) {
            const auto from = static_cast<size_t>(juce::jmax(0.0, timeAt(x) / perPeak));
            const auto to = static_cast<size_t>(juce::jmax(0.0, timeAt(x + 1) / perPeak));
            if (from >= peaks.size()) break;
            float peak = 0;
            for (size_t i = from; i <= juce::jmin(to, peaks.size() - 1); ++i) peak = juce::jmax(peak, peaks[i]);
            g.fillRect(juce::Rectangle<float>(static_cast<float>(x), middle - peak * half, 1, juce::jmax(1.0f, 2 * peak * half)));
        }
    }
    // fades: a parte "apagada" do bloco fica sombreada, com uma bolinha para arrastar
    for (const bool out : {false, true}) {
        const auto handle = fadeHandle(clip, out).toFloat();
        if ((out ? clip.fadeOut : clip.fadeIn) > 0) {
            const float edge = out ? r.getRight() : r.getX();
            juce::Path shade;
            shade.addTriangle(edge, r.getY(), handle.x, r.getY(), edge, r.getBottom());
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.fillPath(shade);
            g.setColour(juce::Colours::white.withAlpha(0.8f * alpha));
            g.drawLine(edge, r.getBottom(), handle.x, r.getY() + 1, 1.2f);
        }
        if (r.getWidth() > 40) {
            g.setColour(juce::Colours::white.withAlpha(0.85f * alpha));
            g.fillEllipse(handle.x - 3.5f, handle.y - 3.5f, 7, 7);
        }
    }
    g.setColour(juce::Colour(0xff101416).withAlpha(alpha));
    g.setFont(theme::font(10, true));
    g.drawText(i18n::tr(channel.name), r.withHeight(13).withTrimmedLeft(18), juce::Justification::centredLeft, true);
    // alças das batidas movidas: arraste para os lados
    for (size_t i = 1; i < clip.warp.size(); ++i) {
        if (clip.warp[i].to <= clip.offset || clip.warp[i].to >= clip.offset + clip.duration) continue;
        const auto handle = warpHandle(clip, i);
        juce::Path triangle;
        triangle.addTriangle(static_cast<float>(handle.x - 4), static_cast<float>(handle.y + 4), static_cast<float>(handle.x + 4),
                             static_cast<float>(handle.y + 4), static_cast<float>(handle.x), static_cast<float>(handle.y - 4));
        g.setColour(theme::accent);
        g.fillPath(triangle);
    }
}

bool Playlist::locate(juce::Point<int> p, float& step, int& track) const {
    if (p.x < kGutter || p.y < kRuler) return false;
    step = project_.barStart(juce::jmax(0.0f, stepAt(p.x)));
    track = juce::jlimit(0, kTracks - 1, trackAt(p.y));
    return true;
}

void Playlist::setPlayhead(float step) {
    if (std::abs(step - playhead_) * stepWidth_ < 0.5f && (step < 0) == (playhead_ < 0)) return;
    auto strip = [this](float s) {
        if (s >= 0) repaint(juce::roundToInt(xFor(s)) - 3, 0, 7, getHeight());
    };
    strip(playhead_);
    playhead_ = step;
    strip(playhead_);
}

/** O desenho da linha dentro do bloco. */
void Playlist::paintAutomation(juce::Graphics& g, const Clip& clip, juce::Rectangle<float> r) {
    const bool silent = clip.muted || project_.trackMuted(clip.track);
    const float alpha = silent ? 0.35f : 1.0f;
    g.setColour(juce::Colour(0xff7b68b5).withAlpha(alpha));
    g.fillRect(r);
    const auto* lane = project_.laneWithId(clip.automation);
    if (lane == nullptr || lane->points.empty()) return;
    float low = lane->points.front().value, high = low;
    for (const auto& p : lane->points) {
        low = juce::jmin(low, p.value);
        high = juce::jmax(high, p.value);
    }
    const auto yOf = [&](float v) {
        const float part = high > low ? (v - low) / (high - low) : 0.5f;
        return r.getBottom() - 3 - part * (r.getHeight() - 18);
    };
    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(r.toNearestInt());
    juce::Path line;
    line.startNewSubPath(r.getX(), yOf(lane->points.front().value));
    for (size_t i = 0; i < lane->points.size(); ++i) {
        const auto& p = lane->points[i];
        line.lineTo(r.getX() + p.step * stepWidth_, yOf(p.value));
        if (i + 1 < lane->points.size() && !juce::exactlyEqual(p.curve, 0.0f)) {
            const auto& next = lane->points[i + 1];
            for (int k = 1; k < 12; ++k) {
                const float part = static_cast<float>(k) / 12.0f;
                line.lineTo(r.getX() + (p.step + (next.step - p.step) * part) * stepWidth_,
                            yOf(p.value + (next.value - p.value) * zest::bendCurve(part, p.curve)));
            }
        }
    }
    line.lineTo(r.getRight(), yOf(lane->points.back().value));
    g.setColour(juce::Colours::white.withAlpha(0.9f * alpha));
    g.strokePath(line, juce::PathStrokeType(1.5f));
    g.setFont(theme::font(10, true));
    g.drawText(i18n::tr(theme::utf8("Automação ") + juce::String(clip.automation)), r.withHeight(13).withTrimmedLeft(4),
               juce::Justification::centredLeft, true);
}

void Playlist::eraseAt(juce::Point<int> p) {
    if (p.x < kGutter || p.y < kRuler) return;
    const int hit = arrange::clipAt(project_, stepAt(p.x), trackAt(p.y));
    if (hit < 0) return;
    arrange::erase(project_.clips, static_cast<size_t>(hit));
    changed();
}

juce::Point<int> Playlist::fadeHandle(const Clip& clip, bool out) const {
    const double begin = project_.secondsAt(clip.start, Mode::Song);
    const double at = begin + (out ? project_.clipSeconds(clip) - clip.fadeOut : clip.fadeIn);
    const float x = xFor(static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, at)));
    const float left = xFor(clip.start), right = xFor(clip.start + project_.clipLength(clip));
    return {juce::roundToInt(out ? juce::jmin(x, right - 10) : juce::jmax(x, left + 10)), yFor(clip.track) + 6};
}

/** O que arrastar a partir de `p` faz com este bloco. */
Playlist::Drag Playlist::edgeAt(const Clip& clip, juce::Point<int> p) const {
    const int x = p.x;
    if (clip.isAudio() && xFor(clip.start + project_.clipLength(clip)) - xFor(clip.start) > 40) {
        if (p.getDistanceFrom(fadeHandle(clip, false)) <= 6) return Drag::FadeIn;
        if (p.getDistanceFrom(fadeHandle(clip, true)) <= 6) return Drag::FadeOut;
    }
    const float left = xFor(clip.start), right = xFor(clip.start + project_.clipLength(clip));
    const float grab = juce::jmin(7.0f, (right - left) / 3);
    if (static_cast<float>(x) > right - grab) return Drag::Resize;
    if (clip.isAudio() && static_cast<float>(x) < left + grab) return Drag::TrimStart;
    return Drag::Move;
}

/** Passos da grade para arrastar. Alt inverte para o ajuste fino. */
float Playlist::unit(const juce::ModifierKeys& mods) const {
    if (grid_ < 0) return 0.05f; // livre
    if (mods.isAltDown()) return 1.0f;
    return grid_ > 0 ? grid_ : static_cast<float>(project_.meter.beatSteps());
}

int Playlist::markerAt(juce::Point<int> p) const {
    if (p.y < kRuler - 12 || p.y >= kRuler) return -1;
    for (int i = static_cast<int>(project_.markers.size()) - 1; i >= 0; --i) {
        const auto& marker = project_.markers[static_cast<size_t>(i)];
        const float x = xFor(marker.step), width = juce::jlimit(24.0f, 90.0f, static_cast<float>(marker.name.length()) * 6.0f + 10);
        if (static_cast<float>(p.x) >= x - 3 && static_cast<float>(p.x) <= x + width) return i;
    }
    return -1;
}

juce::Point<int> Playlist::warpHandle(const Clip& clip, size_t point) const {
    const double passed = (clip.warp[point].to - clip.offset) / project_.clipSpeed(clip);
    const double at = project_.secondsAt(clip.start, Mode::Song) + passed;
    const float x = xFor(static_cast<float>(zest::stepAt(project_.tempo, project_.tempoChanges, juce::jmax(0.0, at))));
    return {juce::roundToInt(x), yFor(clip.track) + rowHeight_ - 6};
}

/** O marcador de batida sob o mouse, ou -1. O primeiro é o começo do bloco e não se move. */
int Playlist::warpAt(const Clip& clip, juce::Point<int> p) const {
    if (!clip.isAudio()) return -1;
    for (size_t i = 1; i < clip.warp.size(); ++i) {
        if (clip.warp[i].to <= clip.offset || clip.warp[i].to >= clip.offset + clip.duration) continue;
        const auto handle = warpHandle(clip, i);
        if (std::abs(p.x - handle.x) <= 4 && std::abs(p.y - handle.y) <= 6) return static_cast<int>(i);
    }
    return -1;
}

void Playlist::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    drag_ = Drag::None;
    const auto p = e.getPosition();
    anchor_ = p;
    if (p.y < kRuler) {
        if (p.x < kGutter) return;
        if (e.mods.isPopupMenu()) {
            if (onRulerMenu) onRulerMenu(juce::jmax(0.0f, stepAt(p.x)));
            return;
        }
        if (const int marker = markerAt(p); marker >= 0) { // arrastar a bandeira move a parte da música
            dragMarker_ = static_cast<size_t>(marker);
            drag_ = Drag::Marker;
            pendingCheckpoint_ = true;
            return;
        }
        drag_ = Drag::Ruler; // soltar sem arrastar muda a posição; arrastando, marca um trecho
        pendingCheckpoint_ = true;
        return;
    }
    const int track = trackAt(p.y);
    if (track < 0 || track >= kTracks) return;
    if (p.x < kGutter) {
        if (e.mods.isPopupMenu()) {
            if (onTrackMenu) onTrackMenu(track);
            return;
        }
        checkpoint();
        auto& muted = project_.mutedTracks[static_cast<size_t>(track)];
        muted = !muted;
        changed();
        return;
    }
    if (e.mods.isRightButtonDown()) {
        checkpoint();
        drag_ = Drag::Erase;
        eraseAt(p);
        return;
    }
    const int hit = arrange::clipAt(project_, stepAt(p.x), track);
    if (hit >= 0 && e.mods.isShiftDown()) { // Shift+clique corta no tempo mais próximo
        const float beat = static_cast<float>(project_.meter.beatSteps());
        const Project before = project_;
        if (arrange::split(project_, static_cast<size_t>(hit), std::round(stepAt(p.x) / beat) * beat)) {
            const Project after = project_;
            project_.clips = before.clips; // o desfazer guarda como estava antes
            checkpoint();
            project_.clips = after.clips;
            changed();
        }
        return;
    }
    if (hit >= 0 && (e.mods.isCtrlDown() || e.mods.isCommandDown())) { // Ctrl+clique silencia só este bloco
        checkpoint();
        auto& clip = project_.clips[static_cast<size_t>(hit)];
        clip.muted = !clip.muted;
        changed();
        return;
    }
    if (hit >= 0) {
        if (const int point = warpAt(project_.clips[static_cast<size_t>(hit)], p); point >= 0) {
            dragClip_ = static_cast<size_t>(hit);
            dragWarp_ = static_cast<size_t>(point);
            drag_ = Drag::Warp;
            pendingCheckpoint_ = true;
            return;
        }
    }
    pendingCheckpoint_ = hit >= 0; // só clicar num clipe não gasta um passo do desfazer
    if (hit < 0) {
        checkpoint();
        dragClip_ = arrange::insert(project_, stepAt(p.x), track);
        if (grid_ != 0) { // com grade própria, o bloco novo entra onde foi clicado
            auto& added = project_.clips[dragClip_];
            const float step = unit({});
            added.start = juce::jlimit(0.0f, kMaxSongSteps - added.length, std::floor(juce::jmax(0.0f, stepAt(p.x)) / step) * step);
        }
        drag_ = Drag::Move;
        changed();
    } else {
        dragClip_ = static_cast<size_t>(hit);
        const auto clip = project_.clips[dragClip_];
        // isto chama refresh(), por isso vem antes
        if (clip.isPattern() && onPatternSelected) onPatternSelected(clip.pattern);
        drag_ = edgeAt(clip, p);
    }
    origin_ = project_.clips[dragClip_];
}

void Playlist::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    if (p.y < kRuler || p.x < kGutter || e.mods.isPopupMenu()) return;
    const int hit = arrange::clipAt(project_, stepAt(p.x), trackAt(p.y));
    if (hit >= 0 && project_.clips[static_cast<size_t>(hit)].isAudio() && onClipMenu) onClipMenu(static_cast<size_t>(hit));
}

void Playlist::mouseDrag(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    if (drag_ == Drag::Erase) {
        eraseAt(p);
        return;
    }
    if (drag_ == Drag::Ruler) {
        if (std::abs(p.x - anchor_.x) < 5 && pendingCheckpoint_) return;
        // o trecho vai de compasso em compasso; com Alt, de tempo em tempo
        const auto section = project_.meterAt(juce::jmax(0.0f, stepAt(juce::jmin(anchor_.x, p.x))));
        const float unit = static_cast<float>(e.mods.isAltDown() ? section.meter.beatSteps() : section.meter.barSteps());
        const float a = juce::jmax(0.0f, stepAt(juce::jmin(anchor_.x, p.x))), b = juce::jmax(0.0f, stepAt(juce::jmax(anchor_.x, p.x)));
        // não passa do fim da música, onde a repetição não teria efeito
        const float last = project_.songLength();
        const float from = juce::jmin(std::floor(a / unit) * unit, last - unit);
        const float to = juce::jlimit(from + unit, last, std::ceil(b / unit) * unit);
        if (!pendingCheckpoint_ && project_.loopOn && juce::exactlyEqual(from, project_.loopStart)
            && juce::exactlyEqual(to, project_.loopEnd))
            return;
        if (pendingCheckpoint_) {
            checkpoint();
            pendingCheckpoint_ = false;
            if (onLoopMarked) onLoopMarked();
        }
        project_.loopOn = true;
        project_.loopStart = from;
        project_.loopEnd = to;
        changed();
        return;
    }
    if (drag_ == Drag::Marker) {
        if (dragMarker_ >= project_.markers.size() || (pendingCheckpoint_ && std::abs(p.x - anchor_.x) < 5)) return;
        const float to = juce::jlimit(0.0f, kMaxSongSteps - 1, std::round(juce::jmax(0.0f, stepAt(p.x)) / unit(e.mods)) * unit(e.mods));
        if (pendingCheckpoint_) {
            checkpoint();
            pendingCheckpoint_ = false;
        }
        project_.markers[dragMarker_].step = to;
        changed();
        return;
    }
    if (drag_ == Drag::Warp) {
        if (dragClip_ >= project_.clips.size() || dragWarp_ >= project_.clips[dragClip_].warp.size()) return;
        auto& clip = project_.clips[dragClip_];
        const double passed = project_.secondsAt(juce::jmax(0.0f, stepAt(p.x)), Mode::Song) - project_.secondsAt(clip.start, Mode::Song);
        // não passa por cima dos vizinhos
        const double low = clip.warp[dragWarp_ - 1].to + 0.02;
        const double high = dragWarp_ + 1 < clip.warp.size() ? clip.warp[dragWarp_ + 1].to - 0.02 : kMaxClipSeconds;
        if (high <= low) return;
        if (pendingCheckpoint_) {
            checkpoint();
            pendingCheckpoint_ = false;
        }
        project_.clips[dragClip_].warp[dragWarp_].to = juce::jlimit(low, high, clip.offset + passed * project_.clipSpeed(clip));
        changed();
        return;
    }
    if (drag_ == Drag::None || dragClip_ >= project_.clips.size()) return;
    const float each = unit(e.mods);
    const float steps = std::round(static_cast<float>(p.x - anchor_.x) / stepWidth_ / each) * each;
    Clip next = project_.clips[dragClip_];
    if (drag_ == Drag::Resize) arrange::resize(project_, next, origin_, steps, juce::jmax(0.25f, each));
    else if (drag_ == Drag::TrimStart) arrange::trimStart(project_, next, origin_, steps);
    else if (drag_ == Drag::FadeIn || drag_ == Drag::FadeOut)
        arrange::fade(project_, next, origin_, stepAt(p.x), drag_ == Drag::FadeOut);
    else arrange::move(next, origin_, steps, juce::roundToInt(static_cast<float>(p.y - anchor_.y) / rowHeight_));
    auto& clip = project_.clips[dragClip_];
    if (next.track == clip.track && juce::exactlyEqual(next.start, clip.start) && juce::exactlyEqual(next.length, clip.length)
        && juce::exactlyEqual(next.offset, clip.offset) && juce::exactlyEqual(next.duration, clip.duration)
        && juce::exactlyEqual(next.fadeIn, clip.fadeIn) && juce::exactlyEqual(next.fadeOut, clip.fadeOut))
        return;
    if (pendingCheckpoint_) {
        checkpoint();
        pendingCheckpoint_ = false;
    }
    clip = next;
    changed();
}

juce::String Playlist::getTooltip() {
    const auto mouse = getMouseXYRelative();
    if (mouse.y >= kRuler || mouse.x < kGutter) return {};
    return theme::utf8("Clique muda a posição · arraste repete um trecho · botão direito: tempo e marcadores");
}

void Playlist::mouseUp(const juce::MouseEvent&) {
    if (drag_ == Drag::Marker) {
        if (pendingCheckpoint_ && onSeek && dragMarker_ < project_.markers.size()) onSeek(project_.markers[dragMarker_].step); // só clicou
        else if (!pendingCheckpoint_) {
            std::stable_sort(project_.markers.begin(), project_.markers.end(),
                             [](const Marker& a, const Marker& b) { return a.step < b.step; });
            changed();
        }
        drag_ = Drag::None;
        return;
    }
    if (drag_ == Drag::Ruler && pendingCheckpoint_ && onSeek) {
        const float beat = static_cast<float>(project_.meter.beatSteps());
        onSeek(std::floor(juce::jmax(0.0f, stepAt(anchor_.x)) / beat) * beat);
    }
    if (drag_ == Drag::Ruler) drag_ = Drag::None;
}

void Playlist::mouseMove(const juce::MouseEvent& e) {
    auto shape = juce::MouseCursor::NormalCursor;
    const int hit = e.x >= kGutter && e.y >= kRuler ? arrange::clipAt(project_, stepAt(e.x), trackAt(e.y)) : -1;
    if (hit >= 0) {
        const auto what = edgeAt(project_.clips[static_cast<size_t>(hit)], e.getPosition());
        shape = what == Drag::Move                                  ? juce::MouseCursor::DraggingHandCursor
                : what == Drag::FadeIn || what == Drag::FadeOut ? juce::MouseCursor::PointingHandCursor
                                                                : juce::MouseCursor::LeftRightResizeCursor;
    }
    setMouseCursor(shape);
}

void Playlist::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (e.mods.isAltDown()) {
        setTrackHeight(rowHeight_ + (wheel.deltaY > 0 ? 4 : -4));
        return;
    }
    if (e.mods.isCtrlDown() || e.mods.isCommandDown()) {
        const float at = stepAt(e.x);
        stepWidth_ = juce::jlimit(1.5f, 40.0f, stepWidth_ * (wheel.deltaY > 0 ? 1.15f : 1 / 1.15f));
        scrollX_ = at * stepWidth_ - static_cast<float>(e.x - kGutter);
    } else if (e.mods.isShiftDown()) {
        scrollX_ -= (std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * 300;
    } else {
        scrollX_ -= wheel.deltaX * 300;
        scrollY_ -= wheel.deltaY * 300;
    }
    clampScroll();
    repaint();
}
