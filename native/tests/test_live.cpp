// O modo performance da Playlist: quando cada clipe disparado entra, o que vem depois dele e o que fica gravado.
#include "../app/Live.hpp"
#include <cstdio>

void check(bool ok, const char* what);

namespace {
bool near(double a, double b, double by = 0.004) { return std::abs(a - b) < by; }

/** 120 BPM (8 passos por segundo). Quatro colunas de um compasso e a música a partir do passo 80; o pattern k toca a tecla 40 + k. */
Project stage() {
    Project p = Project::blank();
    p.tempo = 120;
    p.patterns.resize(4);
    p.clips.clear();
    for (int k = 0; k < 4; ++k) {
        p.patterns[static_cast<size_t>(k)].notes = {{0, 16, 0, 40 + k, 0.8f}};
        p.patterns[static_cast<size_t>(k)].name = juce::String(k);
    }
    p.clips = {arrange::fresh(p, {ClipSource::Pattern, 3}, 1, 0)};
    check(live::prepare(p, 4, 16, "Pad"), "preparar para performance");
    for (const auto& [pattern, track, bar] : {std::tuple<int, int, int>{0, 0, 0}, {1, 0, 1}, {2, 0, 2}, {1, 1, 0}, {2, 1, 2}}) {
        auto c = arrange::fresh(p, {ClipSource::Pattern, pattern}, track, static_cast<float>(bar * 16));
        c.muted = true;
        p.clips.push_back(c);
    }
    return p;
}
constexpr size_t kA = 1, kB = 2, kC = 3, kLow = 4, kLowC = 5; // na ordem de cima; o 0 é a música

/** A tecla que a música toca nesta pista em cada um destes passos ('.': nada). */
juce::String tune(const Project& p, const live::Player& player, int track, std::initializer_list<float> steps) {
    juce::String out;
    const auto song = player.song(p);
    for (const float at : steps) {
        const auto c = std::find_if(song.begin(), song.end(), [&](const Clip& one) { return one.track == track && one.start <= at + 0.01f && p.clipEnd(one) > at + 0.01f; });
        out << (c == song.end() ? juce::String(".") : juce::String(c->pattern));
    }
    return out;
}
TrackInfo::Live& of(Project& p, int track) { return p.tracks[static_cast<size_t>(track)].live; }

void testZone() {
    auto p = stage();
    check(near(p.songStart(), 80) && near(p.clips[0].start, 80) && p.performing && p.markers.size() == 5, "a música anda para depois dos marcadores, com um compasso de folga");
    check(p.markers[1].name == "Pad #2" && near(p.markers[1].step, 16), "cada marcador com o número dele");
    const auto columns = live::columns(p);
    check(columns.size() == 4 && near(columns[3].getEnd(), 80) && live::columnAt(p, 20) == 1 && live::columnAt(p, 80) == -1, "uma coluna por marcador");
    check(live::inColumn(p, 2) == live::Chosen({kC, kLowC}) && live::sceneOf(p, kA) == live::Chosen({kA, kLow}), "a cena é a coluna");
    p.clips[kB].group = p.clips[kLow].group = 5;
    check(live::sceneOf(p, kB) == live::Chosen({kLow, kB}), "ou o grupo do clipe");
    check(p.shownBar(80) == 1 && p.shownBar(0) == -4 && p.placeText(80, Mode::Song) == "1:01:00", "o compasso 1 é o do marcador de começo");
    check(live::prepare(p, 8, 16, "Pad") && near(p.songStart(), 144) && near(p.clips[0].start, 144) && near(p.clips[kB].start, 16), "preparar de novo só alarga a área");
    p.markers.clear();
    p.markers.push_back({32, {}, Marker::Start});
    check(live::columns(p).size() == 2, "sem marcadores, uma coluna por compasso");
}

void testLaunch() {
    auto p = stage();
    live::Player player;
    player.start(p, 80);
    check(tune(p, player, 0, {80, 96}) == ".." && tune(p, player, 1, {80, 96}) == "3.", "nada disparado: só a música");
    player.press(p, kA, 86, {});
    check(!p.clips[kA].muted && p.clips[kB].muted, "o clipe disparado acende");
    check(tune(p, player, 0, {90, 96, 112, 128}) == ".000" && player.heard(0) == -1, "entra no próximo compasso e repete");
    player.advance(p, 100);
    check(player.heard(0) == static_cast<int>(kA) && near(player.progress(0), 0.25), "e o andamento dele aparece");
    player.press(p, kB, 105, {});
    check(tune(p, player, 0, {100, 111, 112, 128}) == "0011" && p.clips[kA].muted && !p.clips[kB].muted, "outro na mesma pista toma o lugar dele no compasso seguinte");
    player.press(p, kLow, 105, {});
    check(tune(p, player, 0, {112}) == "1" && tune(p, player, 1, {112}) == "1", "as pistas são independentes");
    player.advance(p, 114);
    player.halt(p, 0, 118, false);
    for (float at = 118; at < 126; at += 1) player.advance(p, at);
    check(tune(p, player, 0, {120, 128, 200}) == "1.." && p.clips[kB].muted, "parar espera o compasso acabar");
    player.halt(p, 1, 118, true);
    check(tune(p, player, 1, {119, 128}) == "..", "com Alt, para na hora");
    // a hora da troca: o primeiro clipe da pista 1 depois de disparar o B em `now`
    const auto launch = [&](TrackInfo::Live how, float now) {
        of(p, 0) = how;
        for (auto& c : p.clips) c.muted = c.start < 80;
        player.start(p, 80);
        player.press(p, kB, now, {});
        std::vector<Clip> out;
        for (const auto& c : player.song(p))
            if (c.track == 0) out.push_back(c);
        out.resize(3);
        return out;
    };
    TrackInfo::Live how;
    auto now = launch(how, 97);
    check(near(now[0].start, 97.24) && near(now[0].skip, 1.24) && near(now[1].start, 112), "um pouco atrasado entra já, sem o começo");
    how.tolerant = false;
    check(near(launch(how, 97)[0].start, 112), "sem a tolerância, espera o próximo");
    how.trigger = TrackInfo::OneBeat;
    check(near(launch(how, 98)[0].start, 100), "o próximo tempo");
    how.trigger = TrackInfo::NoSync;
    now = launch(how, 98.5f);
    check(near(now[0].start, 98.74) && near(now[0].skip, 0), "sem espera, entra na hora");
    how.trigger = TrackInfo::OneBeat, how.position = TrackInfo::AutoSync;
    now = launch(how, 101);
    check(near(now[0].start, 104) && near(now[0].skip, 8) && near(now[0].length, 8) && near(now[1].start, 112) && near(now[1].skip, 0), "acompanhando a posição, entra pelo meio");
    how.position = TrackInfo::TwoBeats;
    now = launch(how, 105);
    check(near(now[0].start, 108) && near(now[0].skip, 8), "ou na divisão da posição");
}

void testMotion() {
    auto p = stage();
    live::Player player;
    const auto after = [&](int motion, size_t clip) {
        of(p, 0).motion = motion;
        player.start(p, 80);
        for (auto& c : p.clips) c.muted = c.start < 80;
        player.start(p, 80);
        player.press(p, clip, 90, {});
        return tune(p, player, 0, {96, 112, 128, 144});
    };
    check(after(TrackInfo::OneShot, kA) == "0...", "tocar uma vez");
    check(after(TrackInfo::MarchWrap, kB) == "1201", "marchar em volta");
    check(after(TrackInfo::MarchStay, kB) == "1222", "marchar e ficar no último");
    check(after(TrackInfo::MarchStop, kB) == "12..", "marchar e parar");
    const auto dice = after(TrackInfo::ExclusiveRandom, kA);
    check(dice[0] != dice[1] && dice[1] != dice[2] && dice[2] != dice[3], "sorteio sem repetir");
    // o que vem depois é marcado aos poucos, sem parar
    of(p, 0).motion = TrackInfo::MarchWrap;
    player.start(p, 80);
    player.press(p, kA, 90, {});
    int news = 0;
    for (float at = 90; at < 1000; at += 3) news += player.advance(p, at) ? 1 : 0;
    check(player.heard(0) >= 0 && news > 5 && news < 80, "a pista continua tocando");
    check(!p.clips[static_cast<size_t>(player.heard(0))].muted, "e a luz acompanha a marcha");

    of(p, 0) = {};
    player.start(p, 80);
    for (auto& c : p.clips) c.muted = c.start < 80;
    player.start(p, 80);
    player.press(p, kA, 90, {});
    player.advance(p, 97);
    player.press(p, kB, 98, {true, false, false});
    player.press(p, kC, 99, {true, false, false});
    check(tune(p, player, 0, {100, 112, 128, 144}) == "0122", "a fila toca em ordem e o último fica");
    player.press(p, kA, 100, {});
    check(tune(p, player, 0, {112, 128}) == "00", "um disparo normal esquece a fila");

    of(p, 0).press = TrackInfo::Latch;
    player.advance(p, 113);
    player.press(p, kA, 118, {});
    check(tune(p, player, 0, {120, 128}) == "0.", "alternar: o segundo toque para");
    of(p, 0).press = TrackInfo::HoldStop;
    player.advance(p, 130);
    player.press(p, kB, 131, {});
    check(tune(p, player, 0, {144, 160}) == "11", "segurado, repete");
    player.advance(p, 150);
    player.release(p, player.touched(), 150);
    check(tune(p, player, 0, {150, 160}) == "1.", "solto, para");
    of(p, 0).press = TrackInfo::HoldMotion;
    of(p, 0).motion = TrackInfo::MarchWrap;
    player.advance(p, 162);
    player.press(p, kA, 163, {});
    check(tune(p, player, 0, {176, 192}) == "00", "segurado, não marcha");
    player.advance(p, 178);
    player.release(p, player.touched(), 178);
    check(tune(p, player, 0, {178, 192, 208}) == "012", "solto, vai para o seguinte");
}

void testScenes() {
    auto p = stage();
    live::Player player;
    player.start(p, 80);
    player.scene(p, live::inColumn(p, 0), 90, {});
    check(tune(p, player, 0, {96}) + tune(p, player, 1, {96}) == "01" && player.touched().size() == 2, "a coluna inteira entra junto");
    player.advance(p, 97);
    player.scene(p, live::inColumn(p, 1), 98, {false, false, true});
    check(tune(p, player, 0, {112}) + tune(p, player, 1, {112}) == "1.", "a cena troca tudo");
    player.scene(p, live::inColumn(p, 0), 98, {});
    player.scene(p, live::inColumn(p, 1), 98, {});
    check(tune(p, player, 0, {112}) + tune(p, player, 1, {112}) == "11", "somada, deixa as outras pistas em paz");
    // dois clipes na mesma coluna se revezam
    auto extra = arrange::fresh(p, {ClipSource::Pattern, 3}, 0, 8);
    extra.muted = true;
    extra.length = 8;
    p.clips.push_back(extra);
    player.start(p, 80);
    player.scene(p, live::inColumn(p, 0), 90, {});
    check(tune(p, player, 0, {96}) == "3" || tune(p, player, 0, {96}) == "0", "um da coluna");
    const auto first = tune(p, player, 0, {96});
    player.scene(p, live::inColumn(p, 0), 91, {});
    check(tune(p, player, 0, {96}) != first, "e, disparada de novo, o outro");
}

void testKeeping() {
    auto p = stage();
    live::Player player;
    player.start(p, 80);
    player.press(p, kLow, 82, {});
    player.press(p, kA, 82, {});
    const auto sequence = [&] {
        auto copy = p;
        copy.clips = player.song(p);
        return copy.sequence(Mode::Song);
    }();
    check(sequence.notes.size() > 6 && std::none_of(sequence.notes.begin(), sequence.notes.end(), [](const zest::Note& n) { return n.start < 80; }), "o motor recebe só o que se ouve");
    player.keep(p, 80, 120);
    int zone = 0;
    float end = 0;
    for (const auto& c : p.clips) {
        zone += live::inZone(p, c) ? 1 : 0;
        if (!live::inZone(p, c) && c.track == 0) end = juce::jmax(end, p.clipEnd(c));
    }
    check(zone == 5 && near(end, 120) && p.clips.size() == 5 + 3 + 4, "gravado: os disparos viram clipes até o ponto em que parou");
    player.stop();
    const auto file = juce::File::createTempFile(".zest");
    of(p, 2) = {TrackInfo::Latch, TrackInfo::MarchStop, TrackInfo::HalfBeat, TrackInfo::AutoSync, true, false};
    Project back;
    check(p.save(file).wasOk() && back.load(file).wasOk(), "salvar e abrir");
    const auto& l = back.tracks[2].live;
    check(back.performing && l.press == TrackInfo::Latch && l.motion == TrackInfo::MarchStop && l.trigger == TrackInfo::HalfBeat && l.position == TrackInfo::AutoSync && l.queue && !l.tolerant, "as escolhas das pistas ficam no projeto");
    file.deleteFile();
}
} // namespace

void testLive() {
    std::printf("-- modo performance da playlist\n");
    testZone();
    testLaunch();
    testMotion();
    testScenes();
    testKeeping();
}
