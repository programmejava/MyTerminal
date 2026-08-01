#include "i18n.h"

#include <libintl.h>
#include <locale.h>

#include <glib.h>

#include "config.h"

static const char *my_terminal_i18n_normalize_language(const char *language);

static char *my_terminal_i18n_system_lang = NULL;
static char *my_terminal_i18n_system_language = NULL;
static char *my_terminal_i18n_system_lc_all = NULL;
static char *my_terminal_i18n_system_lc_messages = NULL;

static void
my_terminal_i18n_capture_system_env(void)
{
    if (my_terminal_i18n_system_lang == NULL) {
        my_terminal_i18n_system_lang = g_strdup(g_getenv("LANG"));
    }
    if (my_terminal_i18n_system_language == NULL) {
        my_terminal_i18n_system_language = g_strdup(g_getenv("LANGUAGE"));
    }
    if (my_terminal_i18n_system_lc_all == NULL) {
        my_terminal_i18n_system_lc_all = g_strdup(g_getenv("LC_ALL"));
    }
    if (my_terminal_i18n_system_lc_messages == NULL) {
        my_terminal_i18n_system_lc_messages = g_strdup(g_getenv("LC_MESSAGES"));
    }
}

static void
my_terminal_i18n_restore_env_var(const char *name, const char *value)
{
    if (value != NULL && value[0] != '\0') {
        g_setenv(name, value, TRUE);
    } else {
        g_unsetenv(name);
    }
}

static void
my_terminal_i18n_restore_system_env(void)
{
    my_terminal_i18n_restore_env_var("LANG", my_terminal_i18n_system_lang);
    my_terminal_i18n_restore_env_var("LANGUAGE", my_terminal_i18n_system_language);
    my_terminal_i18n_restore_env_var("LC_ALL", my_terminal_i18n_system_lc_all);
    my_terminal_i18n_restore_env_var("LC_MESSAGES", my_terminal_i18n_system_lc_messages);
}

static gboolean
my_terminal_i18n_is_c_locale(const char *locale_name)
{
    if (locale_name == NULL || locale_name[0] == '\0') {
        return TRUE;
    }

    return g_strcmp0(locale_name, "C") == 0 ||
           g_strcmp0(locale_name, "POSIX") == 0 ||
           g_strcmp0(locale_name, "C.UTF-8") == 0 ||
           g_strcmp0(locale_name, "C.utf8") == 0;
}

static const char *
my_terminal_i18n_get_fallback_locale(void)
{
    static char *cached_locale = NULL;

    if (cached_locale != NULL) {
        return cached_locale;
    }

    const char *env_candidates[] = {
        g_getenv("LC_ALL"),
        g_getenv("LC_MESSAGES"),
        g_getenv("LANG"),
        NULL,
    };

    for (gsize i = 0; env_candidates[i] != NULL; ++i) {
        if (!my_terminal_i18n_is_c_locale(env_candidates[i])) {
            cached_locale = g_strdup(env_candidates[i]);
            return cached_locale;
        }
    }

    const char *runtime_locale = setlocale(LC_ALL, NULL);
    if (!my_terminal_i18n_is_c_locale(runtime_locale)) {
        cached_locale = g_strdup(runtime_locale);
        return cached_locale;
    }

    return NULL;
}

static char *
my_terminal_i18n_resolve_locale_dir(void)
{
    const char *env_locale_dir = g_getenv("MYTERMINAL_LOCALEDIR");
    if (env_locale_dir != NULL && env_locale_dir[0] != '\0') {
        return g_strdup(env_locale_dir);
    }

    const char *appdir = g_getenv("APPDIR");
    if (appdir != NULL && appdir[0] != '\0') {
        g_autofree char *appdir_locale = g_build_filename(appdir, "usr", "share", "locale", NULL);
        if (g_file_test(appdir_locale, G_FILE_TEST_IS_DIR)) {
            return g_steal_pointer(&appdir_locale);
        }
    }

    const char *start_dirs[] = {
        g_get_current_dir(),
        g_getenv("PWD"),
        g_getenv("HOME"),
        NULL,
    };

    for (gsize i = 0; start_dirs[i] != NULL; ++i) {
        if (start_dirs[i] == NULL || start_dirs[i][0] == '\0') {
            continue;
        }

        g_autofree char *base_dir = g_strdup(start_dirs[i]);
        while (base_dir != NULL) {
            const char *candidate_roots[] = {
                "build/po",
                "po",
                "share/locale",
                NULL,
            };

            for (gsize j = 0; candidate_roots[j] != NULL; ++j) {
                g_autofree char *candidate_dir = g_build_filename(base_dir, candidate_roots[j], NULL);
                g_autofree char *test_mo = g_build_filename(candidate_dir, "ja", "LC_MESSAGES", "myterminal.mo", NULL);
                if (g_file_test(test_mo, G_FILE_TEST_EXISTS)) {
                    return g_steal_pointer(&candidate_dir);
                }

                g_autofree char *share_locale_test = g_build_filename(candidate_dir, "ja", "LC_MESSAGES", "myterminal.mo", NULL);
                if (g_file_test(share_locale_test, G_FILE_TEST_EXISTS)) {
                    return g_steal_pointer(&candidate_dir);
                }
            }

            char *parent_dir = g_path_get_dirname(base_dir);
            if (g_strcmp0(parent_dir, base_dir) == 0) {
                g_free(parent_dir);
                break;
            }

            g_free(base_dir);
            base_dir = parent_dir;
        }
    }

    return g_strdup(LOCALEDIR);
}

static void
my_terminal_i18n_bind_domain(const char *language G_GNUC_UNUSED)
{
    g_autofree char *locale_dir = my_terminal_i18n_resolve_locale_dir();

    bindtextdomain(GETTEXT_PACKAGE, locale_dir);
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    textdomain(GETTEXT_PACKAGE);

    g_setenv("TEXTDOMAINDIR", locale_dir, TRUE);
    g_setenv("MYTERMINAL_TEXTDOMAINDIR", locale_dir, TRUE);
}

gboolean
my_terminal_i18n_has_language_override(const char *language)
{
    return language != NULL && language[0] != '\0' && g_strcmp0(language, MY_TERMINAL_LANGUAGE_SYSTEM) != 0;
}

static const char *
my_terminal_i18n_normalize_language(const char *language)
{
    if (language == NULL || language[0] == '\0') {
        return NULL;
    }

    if (g_strcmp0(language, "zh_TW") == 0 || g_strcmp0(language, "zh-Hant") == 0 ||
        g_strcmp0(language, "zh-Hant-TW") == 0 || g_strcmp0(language, "zh_Hant_TW") == 0) {
        return "zh_TW";
    }

    if (g_strcmp0(language, "ja") == 0 || g_strcmp0(language, "ja_JP") == 0 ||
        g_strcmp0(language, "ja-JP") == 0 || g_strcmp0(language, "ja_JP.UTF-8") == 0) {
        return "ja";
    }

    if (g_strcmp0(language, "zh_CN") == 0 || g_strcmp0(language, "zh-Hans") == 0 ||
        g_strcmp0(language, "zh-Hans-CN") == 0 || g_strcmp0(language, "zh_Hans_CN") == 0) {
        return "zh_CN";
    }

    if (g_strcmp0(language, "en_US") == 0 || g_strcmp0(language, "en") == 0) {
        return "en";
    }

    return language;
}

static const char *
my_terminal_i18n_locale_name_for_language(const char *language)
{
    const char *normalized = my_terminal_i18n_normalize_language(language);
    if (normalized == NULL) {
        return NULL;
    }

    if (g_strcmp0(normalized, "zh_TW") == 0) {
        return "zh_TW.UTF-8";
    }
    if (g_strcmp0(normalized, "ja") == 0) {
        return "ja_JP.UTF-8";
    }
    if (g_strcmp0(normalized, "zh_CN") == 0) {
        return "zh_CN.UTF-8";
    }
    if (g_strcmp0(normalized, "en") == 0) {
        return "en_US.UTF-8";
    }

    return normalized;
}

static gboolean
my_terminal_i18n_try_set_locale(const char *language)
{
    if (!language || language[0] == '\0' || g_strcmp0(language, MY_TERMINAL_LANGUAGE_SYSTEM) == 0) {
        return FALSE;
    }

    const char *locale_name = my_terminal_i18n_locale_name_for_language(language);
    const char *fallback_candidates[] = {
        my_terminal_i18n_get_fallback_locale(),
        "zh_CN.UTF-8",
        "en_US.UTF-8",
        "C.UTF-8",
        NULL,
    };

    if (locale_name != NULL && setlocale(LC_ALL, locale_name) != NULL) {
        g_setenv("LC_ALL", locale_name, TRUE);
        g_setenv("LC_MESSAGES", locale_name, TRUE);
        g_setenv("LANG", locale_name, TRUE);
        return TRUE;
    }

    for (gsize i = 0; fallback_candidates[i] != NULL; ++i) {
        const char *fallback = fallback_candidates[i];
        if (fallback == NULL || fallback[0] == '\0') {
            continue;
        }

        if (setlocale(LC_ALL, fallback) != NULL) {
            g_setenv("LC_ALL", fallback, TRUE);
            g_setenv("LC_MESSAGES", fallback, TRUE);
            g_setenv("LANG", fallback, TRUE);
            return TRUE;
        }
    }

    return FALSE;
}

static void
my_terminal_i18n_set_runtime_locale(const char *language)
{
    const char *normalized = my_terminal_i18n_normalize_language(language);
    if (my_terminal_i18n_has_language_override(language)) {
        g_setenv("LANGUAGE", normalized != NULL ? normalized : language, TRUE);
        g_unsetenv("LC_ALL");
        g_unsetenv("LC_MESSAGES");
    } else {
        g_unsetenv("LANGUAGE");
        g_unsetenv("LANG");
        g_unsetenv("LC_ALL");
        g_unsetenv("LC_MESSAGES");
    }
}

void
my_terminal_i18n_apply_language(const char *language)
{
    my_terminal_i18n_capture_system_env();

    if (my_terminal_i18n_has_language_override(language)) {
        my_terminal_i18n_set_runtime_locale(language);
        if (!my_terminal_i18n_try_set_locale(language)) {
            my_terminal_i18n_restore_system_env();
            setlocale(LC_ALL, "");
        }
    } else {
        my_terminal_i18n_restore_system_env();
        setlocale(LC_ALL, "");
    }

    my_terminal_i18n_bind_domain(language);
}

void
my_terminal_i18n_init(void)
{
    my_terminal_i18n_apply_language(NULL);
}