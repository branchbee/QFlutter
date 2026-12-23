#pragma once

#include <embedder.h>

#include <QString>

namespace locale_resolver {

/// BCP47 parts of a locale: lower-case language, title-case script, upper-case
/// country. Empty parts mean "not specified".
struct Locale {
    QString language;
    QString script;
    QString country;
    bool operator==(const Locale& other) const {
        return language == other.language && script == other.script &&
               country == other.country;
    }
    bool operator!=(const Locale& other) const { return !(*this == other); }
};

/// Split a BCP47 / Windows locale name ("zh-CN", "zh-Hans-CN", "en_US") into
/// canonical parts; variant subtags are ignored.
Locale parseName(const QString& raw);

/// The current OS UI locale (Windows UI language, else the Qt system locale).
Locale currentLocale();

/// Returns the |supported| entry that best matches |preferred| using the tier
/// order language+script+country > language+country > language+script >
/// language; nullptr when no supported locale shares the language. The returned
/// pointer aliases an element of |supported| and is only valid during the call.
const FlutterLocale* resolveAmong(const FlutterLocale** supported, size_t count,
                                  const Locale& preferred);

/// `FlutterComputePlatformResolvedLocaleCallback` for FlutterProjectArgs; resolves
/// against the current OS UI locale.
const FlutterLocale* computePlatformResolvedLocale(const FlutterLocale** supported,
                                                   size_t count);

}  // namespace locale_resolver
