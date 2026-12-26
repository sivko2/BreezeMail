#pragma once

#include <QObject>
#include <QStringList>
#include <QTranslator>

class Settings;

// Language of the user interface: the official languages of the European Union. The texts are
// built into BreezeMail (i18n/*.ts, resources/help/help*.html), nothing is loaded from outside.
class Translator : public QObject
{
    Q_OBJECT

public:
    /*
     * Installs the language of the settings and follows its changes.
     *
     * Parameters:
     * - settings_ptr: Chosen language.
     * - parent_ptr: Owning QObject.
     */
    explicit Translator(Settings *settings_ptr, QObject *parent_ptr = nullptr);

    /*
     * Returns: Codes of the languages (e.g. "sl"), in the order they are offered.
     */
    static QStringList codes();

    /*
     * Returns: Names of the languages in the languages themselves, in the order of codes().
     */
    static QStringList names();

    /*
     * Checks whether BreezeMail knows a language.
     *
     * Parameters:
     * - name: Language, with or without a country (e.g. "sl-SI").
     *
     * Returns: Its code, or English when it is not a language of the European Union.
     */
    static QString supported(const QString &name);

    /*
     * Returns: Code of the language Windows uses for this user, or English when it
     * is not a language of the European Union.
     */
    static QString systemLanguage();

private:
    /*
     * Installs a language.
     *
     * Parameters:
     * - code: Language.
     */
    void use(const QString &code);

    // Texts of BreezeMail
    QTranslator m_texts;
    // Texts of Qt, for example explanations of certificate errors (not available in every language)
    QTranslator m_qtBase;
};
