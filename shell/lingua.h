/*
 * la lingua: il codice (it, en, fr, es, de, pt) sta in ~/.config/resurgo/lingua, scelto nel benvenuto, nelle
 * impostazioni o nell'installatore (dal vivo la casa e' in memoria, e l'installatore la copia sul disco). senza
 * scelta vale quella del sistema, /etc/resurgo/lingua (LINGUA= in costruisci.sh), se no l'italiano.
 * /etc/profile.d/resurgo.sh la legge all'accesso e ne fa LANG e la tastiera (XKB_DEFAULT_LAYOUT): vale dal
 * prossimo avvio. i testi nel codice sono in italiano; le traduzioni nel dominio "resurgo" (shell/po).
 */
#include <gtk/gtk.h>
/* gi18n-lib: _() e' g_dgettext col dominio GETTEXT_PACKAGE. niente textdomain(): senza un .mo italiano glib
 * smetterebbe di tradurre anche le parole di gtk (_g_dgettext_should_translate) */
#include <glib/gi18n-lib.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* il nome di ogni lingua scritto in quella lingua, e la frase che dice quando vale, sempre in quella lingua:
 * chi ha scelto il francese per sbaglio la deve capire */
static const struct { const char *codice, *nome, *locale, *quando; } lingue[] = {
	{"it", "Italiano", "it_IT.UTF-8", "Vale dal prossimo avvio."},
	{"en", "English", "en_US.UTF-8", "Takes effect the next time you start the computer."},
	{"fr", "Français", "fr_FR.UTF-8", "Prend effet au prochain démarrage."},
	{"es", "Español", "es_ES.UTF-8", "Se aplica la próxima vez que enciendas el equipo."},
	{"de", "Deutsch", "de_DE.UTF-8", "Gilt ab dem nächsten Start."},
	{"pt", "Português", "pt_PT.UTF-8", "Aplica-se no próximo arranque."},
};

/* prima di tutto il resto: le frasi tradotte arrivano da /usr/share/locale */
static G_GNUC_UNUSED void lingua_inizia(void) {
	setlocale(LC_ALL, "");
	bindtextdomain(GETTEXT_PACKAGE, "/usr/share/locale");
	bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
}

static int lingua_posto(const char *codice) {
	for (guint k = 0; codice && k < G_N_ELEMENTS(lingue); k++) if (!strncmp(codice, lingue[k].codice, 2)) return k;
	return -1;
}

static char *lingua_file(void) { return g_build_filename(g_get_user_config_dir(), "resurgo", "lingua", NULL); }

/* la lingua scelta: della persona, se no del sistema, se no italiano */
static G_GNUC_UNUSED int lingua_letta(void) {
	char *f = lingua_file(), *t = NULL;
	int k = g_file_get_contents(f, &t, NULL, NULL) ? lingua_posto(t) : -1;
	g_free(t); g_free(f);
	if (k < 0 && g_file_get_contents("/etc/resurgo/lingua", &t, NULL, NULL)) { k = lingua_posto(t); g_free(t); }
	return k < 0 ? 0 : k;
}

static G_GNUC_UNUSED void lingua_scrivi(int k) {
	char *f = lingua_file(), *d = g_path_get_dirname(f), *riga = g_strconcat(lingue[k].codice, "\n", NULL);
	g_mkdir_with_parents(d, 0700);
	g_file_set_contents(f, riga, -1, NULL);
	g_free(f); g_free(d); g_free(riga);
}

/* la finestra ripare subito nella lingua scelta (benvenuto e installatore): solo questo programma, il resto
 * del desktop dal prossimo accesso */
static G_GNUC_UNUSED void lingua_riparti(int k, char **argv) {
	g_unsetenv("LC_ALL");
	g_unsetenv("LC_MESSAGES");
	g_unsetenv("LANGUAGE");
	g_setenv("LANG", lingue[k].locale, TRUE);
	execv("/proc/self/exe", argv);
}

/* la tendina con le lingue, sulla scelta di adesso; cambiata chiama cambiata(tendina, dati) */
static G_GNUC_UNUSED GtkWidget *lingua_tendina(GCallback cambiata, gpointer dati) {
	GtkWidget *t = gtk_combo_box_text_new();
	for (guint k = 0; k < G_N_ELEMENTS(lingue); k++) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(t), lingue[k].codice, lingue[k].nome);
	gtk_combo_box_set_active(GTK_COMBO_BOX(t), lingua_letta());
	g_signal_connect(t, "changed", cambiata, dati);
	return t;
}
