// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>
#include <QString>

// Uma chave de um arquivo de configuração de outro programa, no formato do KDE e do Qt: "[Grupo]" e "chave=valor". Só
// lê, e nunca cria o arquivo. O valor do usuário vale sobre o do sistema; vazio = não definido.
QByteArray configValue(const QString &name, const QByteArray &group, const QByteArray &key);
