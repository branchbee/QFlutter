#include "plugins/LocaleResolver.h"

#include <QLocale>
#include <QStringList>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace locale_resolver {
namespace {

QString titleCase(const QString& s) {
    if (s.isEmpty()) return s;
    return s.left(1).toUpper() + s.mid(1).toLower();
}

QString languageOf(const FlutterLocale* l) {
    return l && l->language_code ? QString::fromUtf8(l->language_code) : QString();
}
QString scriptOf(const FlutterLocale* l) {
    return l && l->script_code ? QString::fromUtf8(l->script_code) : QString();
}
QString countryOf(const FlutterLocale* l) {
    return l && l->country_code ? QString::fromUtf8(l->country_code) : QString();
}

}  // namespace

Locale parseName(const QString& raw) {
    Locale out;
    QString normalized = raw;
    normalized.replace(QLatin1Char('_'), QLatin1Char('-'));
    const QStringList parts = normalized.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return out;
    out.language = parts.first().toLower();
    for (int i = 1; i < parts.size(); ++i) {
        const QString& tok = parts.at(i);
        const bool script = tok.size() == 4 && tok.front().isLetter();
        const bool region = (tok.size() == 2 && tok.front().isLetter()) ||
                            (tok.size() == 3 && tok.front().isDigit());
        if (script && out.script.isEmpty()) {
            out.script = titleCase(tok);
        } else if (region && out.country.isEmpty()) {
            out.country = tok.toUpper();
        }
    }
    return out;
}

Locale currentLocale() {
#ifdef Q_OS_WIN
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {0};
    // Prefer the UI display language (drives app localization); fall back to the
    // user's regional locale.
    const LANGID ui = GetUserDefaultUILanguage();
    const LCID lcid = MAKELCID(ui, SORT_DEFAULT);
    if (LCIDToLocaleName(lcid, name, LOCALE_NAME_MAX_LENGTH, 0) > 0) {
        Locale parsed = parseName(QString::fromWCharArray(name));
        if (!parsed.language.isEmpty()) return parsed;
    }
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 0) {
        Locale parsed = parseName(QString::fromWCharArray(name));
        if (!parsed.language.isEmpty()) return parsed;
    }
#endif
    Locale parsed = parseName(QLocale::system().name());
    if (parsed.language.isEmpty()) parsed.language = QStringLiteral("en");
    return parsed;
}

const FlutterLocale* resolveAmong(const FlutterLocale** supported, size_t count,
                                  const Locale& preferred) {
    if (!supported || count == 0) return nullptr;

    const FlutterLocale* byLanguage = nullptr;
    const FlutterLocale* byLanguageScript = nullptr;
    const FlutterLocale* byLanguageCountry = nullptr;
    const FlutterLocale* exact = nullptr;

    for (size_t i = 0; i < count; ++i) {
        const FlutterLocale* s = supported[i];
        if (!s) continue;
        if (languageOf(s).compare(preferred.language, Qt::CaseInsensitive) != 0) continue;

        const bool scriptOk = !preferred.script.isEmpty() &&
                              scriptOf(s).compare(preferred.script, Qt::CaseInsensitive) == 0;
        const bool countryOk = !preferred.country.isEmpty() &&
                               countryOf(s).compare(preferred.country, Qt::CaseInsensitive) == 0;

        if (!byLanguage) byLanguage = s;
        if (scriptOk && !byLanguageScript) byLanguageScript = s;
        if (countryOk && !byLanguageCountry) byLanguageCountry = s;
        if (scriptOk && countryOk && !exact) exact = s;
    }

    if (exact) return exact;
    if (byLanguageCountry) return byLanguageCountry;
    if (byLanguageScript) return byLanguageScript;
    return byLanguage;
}

const FlutterLocale* computePlatformResolvedLocale(const FlutterLocale** supported,
                                                   size_t count) {
    return resolveAmong(supported, count, currentLocale());
}

}  // namespace locale_resolver
