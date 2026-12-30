// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

// Uma leitura avulsa de /proc, feita só quando se pesquisa "@processos". Os mesmos arquivos e contas do Pulse
// (stat e cgroup), para os números baterem.
//
// A linha de comando dos processos nunca é lida: ela pode ter senhas e dados pessoais.
class ProcessTable
{
public:
    struct Process {
        int pid = 0;
        quint64 start = 0;      // com o PID, identifica o processo: o PID sozinho pode ser reaproveitado
        QString name;
        QString app;            // identificador .desktop, pelo cgroup; vazio = desconhecido
        qint64 memory = 0;      // bytes residentes (RSS)
        quint64 ticks = 0;      // tempo de processador usado até agora
        double cpu = -1;        // % do total do computador; negativo = ainda não medido
        int score = 0;
    };
    static constexpr int MaxProcesses = 8192;    // lidos por pesquisa
    static constexpr int MaxMilliseconds = 500;

    // proc: outra pasta, para os testes
    explicit ProcessTable(const QByteArray &proc = "/proc");

    // Os que combinam, dos mais relevantes para os menos, sem as tarefas do kernel. Sem palavras, os que mais
    // usam memória. partial = um limite foi atingido.
    QList<Process> find(const QStringList &words, int limit, const std::atomic_bool &cancelled, bool *partial) const;
    // Segunda leitura, só destes: calcula a CPU no intervalo e tira os que terminaram
    void measure(QList<Process> *processes, qint64 elapsedMs) const;
    // Ainda é o mesmo processo?
    bool alive(int pid, quint64 start) const;

    static QString applicationFromCgroup(const QByteArray &text);

private:
    struct Stat { QByteArray name; unsigned flags; quint64 ticks; quint64 start; qint64 pages; };
    bool readStat(int pid, Stat *stat) const;
    QByteArray read(int pid, const char *file) const;

    QByteArray m_proc;
};
