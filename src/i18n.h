#ifndef MY_TERMINAL_I18N_H
#define MY_TERMINAL_I18N_H

#include <glib/gi18n.h>

G_BEGIN_DECLS

#define MY_TERMINAL_LANGUAGE_SYSTEM "system"

void my_terminal_i18n_init(void);
void my_terminal_i18n_apply_language(const char *language);
gboolean my_terminal_i18n_has_language_override(const char *language);

G_END_DECLS

#endif