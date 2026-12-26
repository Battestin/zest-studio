// Os comandos do mixer sobre o projeto: pôr, tirar, mover, agrupar e ligar canais. Nada aqui conhece a tela.
#pragma once
#include "Project.hpp"

namespace mixer {
using Chosen = std::vector<int>; // inserts, em ordem

// ---------------- a mesa ----------------

/** Todos os canais à mostra naquele painel, na ordem em que aparecem (o Master e o Atual não contam). */
Chosen docked(const Project& project, MixerInsert::Dock dock);
/**
 * Muda os canais de lugar, com tudo o que aponta para eles. `to` tem um número por insert (zest::kInserts): o
 * lugar novo ou -1, se ele sai. Os lugares que sobram viram canais novos.
 */
void renumber(Project& project, const std::vector<int>& to);
/** Põe canais novos a partir do lugar `at`, naquele painel. Devolve quantos couberam. */
int insert(Project& project, int at, int count = 1, MixerInsert::Dock dock = MixerInsert::Dock::Middle);
/** Tira os canais. O que ia só para eles volta para o Master, e os canais do rack ficam sem insert. */
void remove(Project& project, const Chosen& which);
/** Troca cada escolhido com o vizinho (`by` -1 ou 1), sem sair do painel. `which` recebe os números novos. Falso se nada mudou. */
bool move(Project& project, Chosen& which, int by);
/** Os canais que ninguém usa. `named`: também os que têm nome, cor ou efeito, mas nenhum som. */
Chosen unused(const Project& project, bool named);
/** Volta ao padrão tudo o que é do canal, menos o painel e as ligações. */
void reset(Project& project, const Chosen& which);

// ---------------- grupos e aparência ----------------

/** O canal e os vizinhos de painel até o divisor de cada lado. */
Chosen groupOf(const Project& project, int insert);
/** Um grupo novo: divisores em volta e o mesmo nome (e a cor, se há uma) em todos. */
void group(Project& project, const Chosen& which, const juce::String& name, juce::uint32 colour);
/** Um grupo em que `bus` recebe os outros e segue sozinho para o Master. */
void submix(Project& project, int bus, const Chosen& which, const juce::String& name, juce::uint32 colour);
/** A cor do canal nos outros do grupo dele. */
void paintGroup(Project& project, int insert);
/** Uma cor que vai mudando do primeiro ao último escolhido. */
void gradient(Project& project, const Chosen& which, juce::uint32 first, juce::uint32 last);

// ---------------- ligações ----------------

enum class Link { Send, Key }; // o som, ou só o controle de um efeito de lá (envio em zero)

/** `from` pode mandar para `to`? Não, se o som voltaria para ele mesmo. */
bool canReach(const Project& project, int from, int to);
/** Liga um canal a outro. `only`: as outras saídas dele somem. Falso se não pode. */
bool connect(Project& project, int from, int to, Link how, bool only);
void disconnect(Project& project, int from, int to);
/** Só o Master, em 100%. */
void resetRoutes(Project& project, const Chosen& which);
/** Ninguém mais manda para eles; quem não tinha outra saída fica sem nenhuma. */
void unrouteInto(Project& project, const Chosen& which);
/** Os canais que mandam para este e aqueles para onde ele manda. */
Chosen sources(const Project& project, int insert);
Chosen targets(const Project& project, int insert);

// ---------------- efeitos ----------------

/** Tira o efeito, com as automações e os controladores dele. O lugar fica vazio. */
void removeEffect(Project& project, int insert, int place);
/** Abre um lugar vazio, e os de baixo descem. Falso se não cabe mais nenhum. */
bool openPlace(Project& project, int insert, int place);
/** Tira o lugar inteiro, com o que houver nele, e os de baixo sobem. */
void closePlace(Project& project, int insert, int place);
/** Troca o que há em dois lugares. */
void swapPlaces(Project& project, int insert, int a, int b);

// ---------------- som ----------------

/**
 * Deixa soar só os escolhidos e o caminho deles até a saída (e, com `feeding`, também quem manda som para eles).
 * Se já está assim, liga todos. Os travados não mudam.
 */
void solo(Project& project, const Chosen& which, bool feeding);
/** O solo desses canais é o que se ouve agora? */
bool isSolo(const Project& project, const Chosen& which, bool feeding);

// ---------------- canais do rack ----------------

/** Os canais do rack que vão para o insert. */
std::vector<int> channelsOf(const Project& project, int insert);
/**
 * Manda os canais do rack para o insert ou, com `spread`, um para cada insert a partir dele. O insert sem nome
 * ganha o nome e a cor do canal. Falso se não há lugar para todos.
 */
bool route(Project& project, const std::vector<int>& channels, int insert, bool spread);
} // namespace mixer
