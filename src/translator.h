#pragma once

#include <QHash>
#include <QJsonValue>
#include <QTranslator>

// Follows the system language (Settings > System > Region & Language).
// Catalogs are flat JSON objects from English source text to translation, one
// per language code (i18n/da.json, i18n/pt-BR.json), so QML keeps plain
// qsTr("Save") and C++ keeps tr("Save"). A counted string,
// qsTr("%n clips", "", count), maps to an object of plural forms keyed by
// CLDR category ({"one": "%n klip", "other": "%n klip"}).
class Translator : public QTranslator {
    Q_OBJECT
    Q_PROPERTY(QString language READ language CONSTANT)

public:
    // An empty language means the system's.
    explicit Translator(const QString &language = {}, const QString &catalogDirectory = ":/i18n",
                        QObject *parent = nullptr);

    QString language() const { return m_language; }
    bool isEmpty() const override { return m_strings.isEmpty(); }
    QString translate(const char *context, const char *sourceText, const char *disambiguation = nullptr,
                      int n = -1) const override;

    // A locale name ("pt_BR.UTF-8", "pt-BR") as a catalog code ("pt-BR");
    // anything unrecognizable, such as "C", is English.
    static QString normalizeLanguage(const QString &name);
    static QString pluralCategory(const QString &language, long long count);

private:
    QString m_language;
    QHash<QString, QJsonValue> m_strings;
};
