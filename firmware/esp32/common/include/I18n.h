#pragma once

#include <stdint.h>

// Supported UI languages (0 = English, 1 = Simplified Chinese / 简体中文)
enum class UiLang : uint8_t {
    EN    = 0,
    ZH_CN = 1
};

inline UiLang uiLangFromCode(uint8_t v) {
    return (v == 1) ? UiLang::ZH_CN : UiLang::EN;
}

inline const char *tr(UiLang lang, const char *en, const char *zhCn) {
    return (lang == UiLang::ZH_CN) ? zhCn : en;
}

inline const char *uiLangLabel(UiLang lang) {
    return (lang == UiLang::ZH_CN) ? "中文" : "EN";
}
