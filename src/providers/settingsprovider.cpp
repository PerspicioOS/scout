// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/settingsprovider.h"

#include "providers/opener.h"
#include "search/filters.h"
#include "search/text.h"

#include <QIcon>

using namespace Qt::StringLiterals;

namespace {

struct Section { const char *id; const char *title; const char *icon; const char *terms; };
struct Option { const char *section; const char *title; const char *icon; const char *terms; };

// As 14 seções do PConfig, iguais desde a 0.1.0 (kPages, no main.cpp dele). O PConfig não tem página de
// impressoras; por isso elas não aparecem aqui.
const Section Sections[] = {
    {"system", "Sistema", "computer", "computador informações hardware"},
    {"appearance", "Aparência", "preferences-desktop-theme-global", "tema temas personalização personalizar visual cores"},
    {"network", "Rede e internet", "preferences-system-network", "rede redes internet conexão conexões"},
    {"bluetooth", "Bluetooth", "preferences-system-bluetooth", "fone sem fio parear dispositivos"},
    {"sound", "Som", "preferences-desktop-sound", "áudio som sons volume"},
    {"display", "Tela", "preferences-desktop-display", "monitor monitores vídeo telas"},
    {"input", "Mouse e teclado", "input-keyboard", "teclado mouse touchpad"},
    {"power", "Energia", "preferences-system-power-management", "bateria economia energia"},
    {"apps", "Aplicativos", "preferences-desktop-default-applications", "programas"},
    {"privacy", "Privacidade", "preferences-security", "segurança"},
    {"users", "Usuários", "system-users", "contas conta perfil"},
    {"region", "Idioma e região", "preferences-desktop-locale", "língua localização"},
    {"updates", "Atualizações", "system-software-update", "atualizar update"},
    {"about", "Sobre", "help-about", "sistema perspicio"},
};

// O que há dentro delas: os nomes são os da pesquisa do próprio PConfig (qml/SearchIndex.qml, 0.1.4)
const Option Options[] = {
    {"system", "Informações do computador", "computer", "processador cpu memória ram placa modelo disco"},
    {"system", "Ajustar data e hora", "preferences-system-time", "relógio calendário horário acertar"},
    {"system", "Data e hora automáticas", "preferences-system-time", "relógio ntp sincronizar"},
    {"system", "Fuso horário", "preferences-system-time", "relógio cidade verão"},
    {"appearance", "Tema claro ou escuro", "preferences-desktop-theme-global", "modo noturno dark light aparência"},
    {"appearance", "Esquema de cores", "preferences-desktop-color", "paleta"},
    {"appearance", "Cor de destaque", "preferences-desktop-color", "seleção"},
    {"appearance", "Transparência e desfoque", "preferences-desktop-theme-global", "vidro liquid glass blur efeito"},
    {"appearance", "Fonte e tamanho do texto", "preferences-desktop-font", "letra tipografia"},
    {"appearance", "Papel de parede", "preferences-desktop-wallpaper", "fundo imagem wallpaper"},
    {"network", "Wi-Fi", "network-wireless", "internet rede sem fio wireless"},
    {"network", "Rede por cabo", "network-wired", "ethernet ip mac"},
    {"network", "DNS", "preferences-system-network", "servidor nomes"},
    {"network", "VPN", "preferences-system-network", "wireguard openvpn túnel"},
    {"sound", "Volume e saída de som", "audio-volume-high", "áudio alto-falante fone mudo hdmi"},
    {"sound", "Microfone e entrada de som", "audio-input-microphone", "áudio gravação mudo"},
    {"display", "Resolução da tela", "preferences-desktop-display", "monitor pixels taxa hz"},
    {"display", "Escala da tela", "preferences-desktop-display", "monitor zoom tamanho"},
    {"display", "Girar a tela", "preferences-desktop-display", "orientação rotação retrato"},
    {"display", "Monitores", "preferences-desktop-display", "projetor monitor segunda principal"},
    {"input", "Velocidade do mouse e do touchpad", "input-mouse", "ponteiro sensibilidade aceleração"},
    {"input", "Rolagem natural", "input-mouse", "inverter scroll touchpad"},
    {"input", "Layout do teclado", "input-keyboard", "abnt2 acento"},
    {"input", "Repetição de teclas", "input-keyboard", "num lock atraso"},
    {"input", "Atalhos do teclado", "input-keyboard", "teclas combinação"},
    {"power", "Bateria", "preferences-system-power-management", "carga saúde porcentagem"},
    {"power", "Modo de energia", "preferences-system-power-management", "economia desempenho equilibrado"},
    {"power", "Limitar a carga da bateria", "preferences-system-power-management", "conservar carregar"},
    {"power", "Desligar a tela sem uso", "preferences-system-power-management", "inatividade escurecer apagar"},
    {"power", "Suspender sem uso", "preferences-system-power-management", "suspensão dormir hibernar inatividade"},
    {"power", "Ao fechar a tampa", "preferences-system-power-management", "notebook suspender"},
    {"power", "Botão de ligar", "preferences-system-power-management", "desligar"},
    {"power", "Aviso de bateria fraca", "preferences-system-power-management", "crítico nível"},
    // No PConfig o brilho é um atalho para o módulo do KDE, dentro desta opção
    {"power", "Opções raras de energia", "preferences-system-power-management", "brilho luminosidade"},
    {"apps", "Aplicativos padrão", "preferences-desktop-default-applications", "navegador e-mail abrir com terminal"},
    {"apps", "Iniciar com o sistema", "preferences-system-startup", "inicialização automática login autostart"},
    {"privacy", "Bloqueio automático da tela", "system-lock-screen", "senha inatividade"},
    {"privacy", "Histórico de arquivos e aplicativos", "preferences-security", "recentes limpar"},
    {"privacy", "Envio de dados ao KDE", "preferences-security", "telemetria estatísticas"},
    {"privacy", "Permissões dos aplicativos", "preferences-security", "câmera microfone localização"},
    {"users", "Contas de usuário", "system-users", "pessoa administrador foto"},
    {"users", "Trocar a senha", "system-users", "login"},
    {"region", "Idioma", "preferences-desktop-locale", "português inglês língua tradução"},
    {"region", "Formatos regionais", "preferences-desktop-locale", "moeda país"},
    {"updates", "Atualizações do sistema", "system-software-update", "drivers firmware kernel pacotes"},
    {"updates", "Verificação automática de atualizações", "system-software-update", "frequência"},
    {"updates", "Histórico de atualizações", "system-software-update", "instalados"},
    {"about", "Versão do sistema", "help-about", "debian plasma kernel wayland"},
};

constexpr int Title = 115;      // o nome exato, logo abaixo de um aplicativo com o nome exato
constexpr int InTitle = 92;     // uma palavra inteira do nome
constexpr int Related = 88;     // uma palavra relacionada, inteira
constexpr int Beginning = 60;   // o começo dela
constexpr int Firm = 88;        // daqui para cima, não cede o topo quando chegam os arquivos

// "Wi-Fi", "wi fi" e "wifi" são a mesma coisa
QString plain(const char *text) { return Text::folded(QString::fromUtf8(text)).remove(u'-'); }

}

SettingsProvider::SettingsProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
    connect(opener, &Opener::failed, this, &SearchProvider::failed);
}

void SettingsProvider::load()
{
    if (!m_entries.isEmpty())
        return;
    m_entries.reserve(std::size(Sections) + std::size(Options));
    const auto append = [this](const auto &item) {
        const QString name = plain(item.title);
        m_entries.append({QString::fromLatin1(item.section), tr(item.title), QString::fromLatin1(item.icon), name,
                          name.split(u' '), plain(item.terms).split(u' ')});
    };
    // As seções primeiro: ganham os empates
    for (const Section &section : Sections)
        append(Option{section.id, section.title, section.icon, section.terms});
    for (const Option &option : Options)
        append(option);
}

int SettingsProvider::score(const QStringList &words, const Entry &entry)
{
    if (entry.name == words.join(u' '))
        return Title;
    int total = 0;
    for (const QString &word : words) {
        // No meio de uma palavra não conta: "cor" não é "gravador"
        const int inName = Text::wordScore(word, entry.name);
        int best = entry.nameWords.contains(word) ? InTitle : inName >= 75 ? inName * 9 / 10 : 0;
        for (const QString &term : entry.terms) {
            if (term == word)
                best = qMax(best, Related);
            else if (word.size() >= 3 && term.startsWith(word))
                best = qMax(best, Beginning);
        }
        if (best == 0)
            return 0;
        total += best;
    }
    return total / int(words.size());
}

bool SettingsProvider::serves(const QString &filter) const
{
    return filter.isEmpty() || (filter == Filters::Settings && m_opener->hasSettings());
}

void SettingsProvider::search(const SearchQuery &query, quint64 ticket)
{
    // "configurações de som" e "ajustar o brilho": o que importa é o assunto
    static const QStringList filler{u"configuracao"_s, u"configuracoes"_s, u"configurar"_s, u"ajuste"_s, u"ajustes"_s, u"ajustar"_s,
                                    u"mudar"_s, u"alterar"_s, u"trocar"_s, u"de"_s, u"do"_s, u"da"_s, u"e"_s, u"o"_s, u"a"_s};
    const QString text = query.words.join(u' ').replace("wi fi"_L1, "wifi"_L1).remove(u'-');
    const QStringList words = text.split(u' ', Qt::SkipEmptyParts);
    QStringList subject = words;
    subject.removeIf([](const QString &word) { return filler.contains(word); });

    QList<SearchResult> results;
    const bool browsing = query.words.isEmpty();    // "@config" sozinho mostra as seções
    if ((browsing || !subject.isEmpty()) && m_opener->hasSettings()) {
        load();
        for (const Entry &entry : std::as_const(m_entries)) {
            if (browsing && results.size() == qsizetype(std::size(Sections)))
                break;
            const int points = browsing ? Beginning : qMax(score(words, entry), score(subject, entry));
            if (points == 0)
                continue;
            const auto same = [&entry](const SearchResult &o) { return o.title == entry.title; };
            if (std::any_of(results.cbegin(), results.cend(), same))
                continue;
            SearchResult result;
            result.key = "settings:"_L1 + entry.section + u'/' + entry.name;
            result.title = entry.title;
            result.subtitle = tr("Configuração do PConfig");
            result.icon = entry.icon;
            result.target = entry.section;
            result.score = points;
            result.firm = points >= Firm;
            results.append(result);
        }
        std::stable_sort(results.begin(), results.end(),
                         [](const SearchResult &a, const SearchResult &b) { return a.score > b.score; });
        if (results.size() > limitFor(query.filter))
            results.resize(limitFor(query.filter));
        for (SearchResult &result : results) {
            if (!QIcon::hasThemeIcon(result.icon))
                result.icon = u"pconfig"_s;
        }
    }
    emit found(ticket, results, true);
}

void SettingsProvider::activate(const SearchResult &result) { m_opener->openSettings(result.target); }
