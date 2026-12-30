// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/unitconversion.h"

#include "providers/numbers.h"
#include "search/text.h"

#include <QCoreApplication>
#include <QHash>
#include <QStringList>

#include <algorithm>
#include <charconv>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

using Numbers::Number;

enum class Kind { Length, Mass, Temperature, Volume, Area, Time, Speed, Data };

struct Unit {
    Kind kind;
    Number factor;            // quantas unidades de base cabem nesta: metro, grama, kelvin, litro, m², segundo, m/s, byte
    QString symbol;
    QString one, many;        // "quilômetro", "quilômetros"
    QString names;            // outras formas, sem acento e em minúsculas, separadas por "|"
    bool common = false;      // aparece quando não se diz o destino
    Number offset = 0;        // somado antes do fator: só nas temperaturas
};

const QList<Unit> &units()
{
    static const QList<Unit> list{
        {Kind::Length, 1e3L, u"km"_s, u"quilômetro"_s, u"quilômetros"_s, u"kilometro|kilometros|kms"_s, true},
        {Kind::Length, 1, u"m"_s, u"metro"_s, u"metros"_s, u"mt|mts"_s, true},
        {Kind::Length, 1e-1L, u"dm"_s, u"decímetro"_s, u"decímetros"_s, {}},
        {Kind::Length, 1e-2L, u"cm"_s, u"centímetro"_s, u"centímetros"_s, u"cms"_s, true},
        {Kind::Length, 1e-3L, u"mm"_s, u"milímetro"_s, u"milímetros"_s, {}, true},
        {Kind::Length, 1e-6L, u"µm"_s, u"micrômetro"_s, u"micrômetros"_s, u"um|micron|microns"_s},
        {Kind::Length, 1e-9L, u"nm"_s, u"nanômetro"_s, u"nanômetros"_s, {}},
        {Kind::Length, 1609.344L, u"mi"_s, u"milha"_s, u"milhas"_s, u"mile|miles"_s, true},
        {Kind::Length, 1852, u"nmi"_s, u"milha náutica"_s, u"milhas náuticas"_s, {}},
        {Kind::Length, 0.9144L, u"yd"_s, u"jarda"_s, u"jardas"_s, u"yard|yards"_s},
        {Kind::Length, 0.3048L, u"ft"_s, u"pé"_s, u"pés"_s, u"foot|feet"_s, true},
        {Kind::Length, 0.0254L, u"pol"_s, u"polegada"_s, u"polegadas"_s, u"in|inch|inches|\"|''|″"_s, true},
        {Kind::Length, 9460730472580800.0L, u"al"_s, u"ano-luz"_s, u"anos-luz"_s, u"ano luz|anos luz"_s},

        {Kind::Mass, 1e6L, u"t"_s, u"tonelada"_s, u"toneladas"_s, u"ton"_s, true},
        {Kind::Mass, 1e3L, u"kg"_s, u"quilograma"_s, u"quilogramas"_s, u"quilo|quilos|kilo|kilos|kilograma|kilogramas|kgs"_s, true},
        {Kind::Mass, 1, u"g"_s, u"grama"_s, u"gramas"_s, u"gr"_s, true},
        {Kind::Mass, 1e-3L, u"mg"_s, u"miligrama"_s, u"miligramas"_s, {}, true},
        {Kind::Mass, 1e-6L, u"µg"_s, u"micrograma"_s, u"microgramas"_s, u"ug|mcg"_s},
        {Kind::Mass, 453.59237L, u"lb"_s, u"libra"_s, u"libras"_s, u"lbs|pound|pounds"_s, true},
        {Kind::Mass, 28.349523125L, u"oz"_s, u"onça"_s, u"onças"_s, u"ounce|ounces"_s, true},
        {Kind::Mass, 15e3L, u"@"_s, u"arroba"_s, u"arrobas"_s, {}},
        {Kind::Mass, 0.2L, u"ct"_s, u"quilate"_s, u"quilates"_s, {}},

        {Kind::Temperature, 1, u"°C"_s, u"grau Celsius"_s, u"graus Celsius"_s, u"c|ºc|celsius|grau c|graus c|centigrados|graus centigrados"_s, true, 273.15L},
        {Kind::Temperature, 5.0L / 9, u"°F"_s, u"grau Fahrenheit"_s, u"graus Fahrenheit"_s, u"f|ºf|fahrenheit|grau f|graus f"_s, true, 459.67L},
        {Kind::Temperature, 1, u"K"_s, u"kelvin"_s, u"kelvins"_s, {}, true},

        {Kind::Volume, 1e3L, u"m³"_s, u"metro cúbico"_s, u"metros cúbicos"_s, {}, true},
        {Kind::Volume, 1, u"L"_s, u"litro"_s, u"litros"_s, u"lt|lts|dm³"_s, true},
        {Kind::Volume, 1e-1L, u"dL"_s, u"decilitro"_s, u"decilitros"_s, {}},
        {Kind::Volume, 1e-2L, u"cL"_s, u"centilitro"_s, u"centilitros"_s, {}},
        {Kind::Volume, 1e-3L, u"mL"_s, u"mililitro"_s, u"mililitros"_s, {}, true},
        {Kind::Volume, 1e-3L, u"cm³"_s, u"centímetro cúbico"_s, u"centímetros cúbicos"_s, u"cc"_s},
        {Kind::Volume, 3.785411784L, u"gal"_s, u"galão americano"_s, u"galões americanos"_s, u"galao|galoes|gallon|gallons"_s, true},
        {Kind::Volume, 4.54609L, u"gal imp."_s, u"galão imperial"_s, u"galões imperiais"_s, {}},
        {Kind::Volume, 0.0295735295625L, u"fl oz"_s, u"onça fluida"_s, u"onças fluidas"_s, u"floz"_s, true},
        {Kind::Volume, 28.316846592L, u"ft³"_s, u"pé cúbico"_s, u"pés cúbicos"_s, {}},
        {Kind::Volume, 0.016387064L, u"pol³"_s, u"polegada cúbica"_s, u"polegadas cúbicas"_s, u"in³"_s},

        {Kind::Area, 1e6L, u"km²"_s, u"quilômetro quadrado"_s, u"quilômetros quadrados"_s, {}, true},
        {Kind::Area, 1e4L, u"ha"_s, u"hectare"_s, u"hectares"_s, {}, true},
        {Kind::Area, 1, u"m²"_s, u"metro quadrado"_s, u"metros quadrados"_s, {}, true},
        {Kind::Area, 1e-4L, u"cm²"_s, u"centímetro quadrado"_s, u"centímetros quadrados"_s, {}, true},
        {Kind::Area, 1e-6L, u"mm²"_s, u"milímetro quadrado"_s, u"milímetros quadrados"_s, {}},
        {Kind::Area, 4046.8564224L, u"ac"_s, u"acre"_s, u"acres"_s, {}, true},
        {Kind::Area, 2589988.110336L, u"mi²"_s, u"milha quadrada"_s, u"milhas quadradas"_s, {}},
        {Kind::Area, 0.83612736L, u"yd²"_s, u"jarda quadrada"_s, u"jardas quadradas"_s, {}},
        {Kind::Area, 0.09290304L, u"ft²"_s, u"pé quadrado"_s, u"pés quadrados"_s, u"sqft"_s, true},
        {Kind::Area, 0.00064516L, u"pol²"_s, u"polegada quadrada"_s, u"polegadas quadradas"_s, u"in²"_s},

        {Kind::Time, 604800, u"sem."_s, u"semana"_s, u"semanas"_s, {}, true},
        {Kind::Time, 86400, u"d"_s, u"dia"_s, u"dias"_s, {}, true},
        {Kind::Time, 3600, u"h"_s, u"hora"_s, u"horas"_s, u"hr|hrs|hs"_s, true},
        {Kind::Time, 60, u"min"_s, u"minuto"_s, u"minutos"_s, u"mins"_s, true},
        {Kind::Time, 1, u"s"_s, u"segundo"_s, u"segundos"_s, u"seg|segs|sec"_s, true},
        {Kind::Time, 1e-3L, u"ms"_s, u"milissegundo"_s, u"milissegundos"_s, u"milisegundo|milisegundos"_s},
        {Kind::Time, 1e-6L, u"µs"_s, u"microssegundo"_s, u"microssegundos"_s, u"us|microsegundo|microsegundos"_s},
        {Kind::Time, 1e-9L, u"ns"_s, u"nanossegundo"_s, u"nanossegundos"_s, u"nanosegundo|nanosegundos"_s},

        {Kind::Speed, 1 / 3.6L, u"km/h"_s, u"quilômetro por hora"_s, u"quilômetros por hora"_s, u"kmh|kph"_s, true},
        {Kind::Speed, 1, u"m/s"_s, u"metro por segundo"_s, u"metros por segundo"_s, u"mps"_s, true},
        {Kind::Speed, 0.44704L, u"mph"_s, u"milha por hora"_s, u"milhas por hora"_s, u"mi/h"_s, true},
        {Kind::Speed, 1852 / 3600.0L, u"nós"_s, u"nó"_s, u"nós"_s, u"kn|kt|kts|knot|knots"_s, true},
        {Kind::Speed, 0.3048L, u"ft/s"_s, u"pé por segundo"_s, u"pés por segundo"_s, {}},

        {Kind::Data, 0.125L, u"bit"_s, u"bit"_s, u"bits"_s, {}},
        {Kind::Data, 125, u"kbit"_s, u"quilobit"_s, u"quilobits"_s, u"kilobit|kilobits"_s},
        {Kind::Data, 125e3L, u"Mbit"_s, u"megabit"_s, u"megabits"_s, {}},
        {Kind::Data, 125e6L, u"Gbit"_s, u"gigabit"_s, u"gigabits"_s, {}},
        {Kind::Data, 125e9L, u"Tbit"_s, u"terabit"_s, u"terabits"_s, {}},
        {Kind::Data, 1, u"B"_s, u"byte"_s, u"bytes"_s, {}, true},
        {Kind::Data, 1e3L, u"kB"_s, u"quilobyte"_s, u"quilobytes"_s, u"kilobyte|kilobytes"_s, true},
        {Kind::Data, 1e6L, u"MB"_s, u"megabyte"_s, u"megabytes"_s, u"mega|megas"_s, true},
        {Kind::Data, 1e9L, u"GB"_s, u"gigabyte"_s, u"gigabytes"_s, u"giga|gigas"_s, true},
        {Kind::Data, 1e12L, u"TB"_s, u"terabyte"_s, u"terabytes"_s, u"tera|teras"_s, true},
        {Kind::Data, 1e15L, u"PB"_s, u"petabyte"_s, u"petabytes"_s, {}},
        {Kind::Data, 1024, u"KiB"_s, u"kibibyte"_s, u"kibibytes"_s, {}},
        {Kind::Data, 1048576, u"MiB"_s, u"mebibyte"_s, u"mebibytes"_s, {}, true},
        {Kind::Data, 1073741824, u"GiB"_s, u"gibibyte"_s, u"gibibytes"_s, {}, true},
        {Kind::Data, 1099511627776, u"TiB"_s, u"tebibyte"_s, u"tebibytes"_s, {}, true},
        {Kind::Data, 1125899906842624, u"PiB"_s, u"pebibyte"_s, u"pebibytes"_s, {}},
    };
    return list;
}

// "Km²", "km2", "km^2" e "quilômetros  quadrados" -> uma forma só
QString plainName(const QString &text)
{
    QString name = text.simplified();
    name.replace(u'²', u'2').replace(u'³', u'3').remove(u'^').replace(u'µ', u'u').replace(u'μ', u'u').replace(u'º', u'°');
    name = Text::folded(name).replace(u"° "_s, u"°"_s).replace(u" / "_s, u"/"_s);
    if (name.endsWith(u'.'))
        name.chop(1);
    return name;
}

const Unit *unitNamed(const QString &text)
{
    if (text.isEmpty() || text.size() > 32)
        return nullptr;
    // "Mb" é megabit e "MB", megabyte: o único par em que a maiúscula decide. Tudo em minúsculas vale como byte.
    static const QHash<QString, QString> bits{{u"Kb"_s, u"kbit"_s}, {u"Mb"_s, u"mbit"_s}, {u"Gb"_s, u"gbit"_s}, {u"Tb"_s, u"tbit"_s}};
    static const QHash<QString, const Unit *> names = [] {
        QHash<QString, const Unit *> all;
        for (const Unit &unit : units()) {
            QStringList forms = unit.names.split(u'|', Qt::SkipEmptyParts);
            forms << unit.symbol << unit.one << unit.many;
            for (const QString &form : std::as_const(forms)) {
                Q_ASSERT(!all.contains(plainName(form)) || all.value(plainName(form)) == &unit);
                all.insert(plainName(form), &unit);
            }
        }
        return all;
    }();
    const QString trimmed = text.trimmed();
    return names.value(bits.value(trimmed, plainName(trimmed)));
}

QString nameFor(const Unit &unit, Number value) { return std::fabs(value) < 2 && value != 0 ? unit.one : unit.many; }

UnitConversion::Answer convert(Number value, const Unit &from, const Unit &to)
{
    Number result = value;
    if (&from != &to)
        result = (value + from.offset) * from.factor / to.factor - to.offset;
    // O que sobra só do arredondamento binário: 32 °F são 0 °C
    if (from.kind == Kind::Temperature && std::fabs(result) < 1e-12L)
        result = 0;
    // Dez algarismos bastam para uma medida; um número grande aparece inteiro
    const int whole = std::fabs(result) >= 1 ? int(std::floor(std::log10(std::fabs(result)))) + 1 : 0;
    const QByteArray number = Numbers::written(result, qBound(10, whole + 4, Numbers::Digits));
    UnitConversion::Answer answer;
    answer.result = Numbers::localized(number) + u' ' + to.symbol;
    answer.plain = QString::fromLatin1(number).replace(u'.', u',');
    answer.unit = nameFor(to, result);
    return answer;
}

} // namespace

UnitConversion UnitConversion::of(const QString &text)
{
    UnitConversion conversion;
    // A maioria das pesquisas não começa com um número: sai aqui
    qsizetype at = 0;
    bool negative = false;
    if (text.size() > 96)
        return conversion;
    if (text.startsWith(u'-') || text.startsWith(u'−')) {
        negative = true;
        ++at;
    }
    const qsizetype start = at;
    const auto digit = [&text](qsizetype i) { return i < text.size() && text.at(i) >= u'0' && text.at(i) <= u'9'; };
    while (digit(at) || (at < text.size() && (text.at(at) == u'.' || text.at(at) == u',')))
        ++at;
    if (at == start)
        return conversion;
    const QByteArray number = Numbers::read(text.sliced(start, at - start));
    const QString rest = text.sliced(at).trimmed();
    if (number.isEmpty() || rest.isEmpty())
        return conversion;
    Number value = 0;
    if (std::from_chars(number.constBegin(), number.constEnd(), value).ec != std::errc())
        return conversion;
    if (negative)
        value = -value;

    const Unit *from = unitNamed(rest);
    const Unit *to = nullptr;
    if (!from) {
        // "10 cm in in": a palavra de ligação é a que deixa uma unidade de cada lado
        QString spaced = rest;
        spaced.replace(u"->"_s, u" -> "_s).replace(u'→', u" -> "_s).replace(u'=', u" = "_s);
        const QStringList words = spaced.split(u' ', Qt::SkipEmptyParts);
        static const QStringList links{u"em"_s, u"para"_s, u"pra"_s, u"in"_s, u"to"_s, u"->"_s, u"="_s};
        for (qsizetype i = 1; i + 1 < words.size() && !to; ++i) {
            if (!links.contains(words.at(i).toLower()))
                continue;
            from = unitNamed(words.first(i).join(u' '));
            to = from ? unitNamed(words.sliced(i + 1).join(u' ')) : nullptr;
        }
        if (!from || !to)
            return conversion;
    }
    conversion.source = Numbers::localized(negative && value != 0 ? '-' + number : number) + u' ' + nameFor(*from, value);
    if (to && to->kind != from->kind) {
        conversion.state = State::Mismatch;
        conversion.message = QCoreApplication::translate("UnitConversion", "Não dá para converter %1 em %2").arg(from->many, to->many);
        return conversion;
    }
    if (from->kind == Kind::Temperature && value + from->offset < 0) {
        conversion.state = State::Failed;
        conversion.message = QCoreApplication::translate("UnitConversion", "Abaixo do zero absoluto");
        return conversion;
    }
    if (to) {
        conversion.state = State::Done;
        conversion.answer = convert(value, *from, *to);
        return conversion;
    }
    conversion.state = State::Measure;
    for (const Unit &unit : units()) {
        if (unit.kind == from->kind && unit.common && &unit != from)
            conversion.others.append(convert(value, *from, unit));
    }
    return conversion;
}
