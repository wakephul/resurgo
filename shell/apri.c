/*
 * resurgo-apri FILE: apre un documento col programma di questo computer, e se non c'e' dice quale serve.
 * lo usano il menu del modo solo internet (i file trovati) e mimeapps.list, dove sta in fondo all'elenco di ogni
 * tipo: quando nessuno dei programmi prima e' installato, i file aperti da File o da Favilla arrivano qui.
 *   - c'e' un programma per quel tipo: parte quello
 *   - immagini png, jpeg, gif, webp, bmp: favilla le mostra (non gli svg, che hanno script)
 *   - documenti, pdf, video: una finestrella dice quale programma serve per la fascia di questo computer
 *     (/run/mantice/fascia, via resurgo-programmi elenco) e Installa apre Impostazioni > Programmi su quello
 *   - programmi e script: non si aprono, si apre la cartella
 * il file non va mai in rete.
 */
#include <gtk/gtk.h>
#include <gio/gdesktopappinfo.h>
#include <string.h>
#include "lingua.h"

/* il programma per questo tipo che non sia resurgo-apri: prima il predefinito (mimeapps.list), poi gli altri */
static GAppInfo *programma_per(const char *tipo) {
	GAppInfo *a = g_app_info_get_default_for_type(tipo, FALSE);
	if (a && g_strcmp0(g_app_info_get_id(a), "resurgo-apri.desktop")) return a;
	g_clear_object(&a);
	GList *tutti = g_app_info_get_all_for_type(tipo), *l;
	for (l = tutti; l && !a; l = l->next)
		if (g_strcmp0(g_app_info_get_id(l->data), "resurgo-apri.desktop")) a = g_object_ref(l->data);
	g_list_free_full(tutti, g_object_unref);
	return a;
}

static gboolean di_tipo(const char *tipo, const char *const *tipi) {
	for (; *tipi; tipi++) if (g_str_has_prefix(tipo, *tipi)) return TRUE;
	return FALSE;
}

static const char *testi[] = {"application/vnd.oasis.opendocument.text", "application/msword", "application/rtf",
	"application/vnd.openxmlformats-officedocument.wordprocessingml", "application/vnd.oasis.opendocument.spreadsheet",
	"application/vnd.ms-excel", "application/vnd.openxmlformats-officedocument.spreadsheetml", "text/csv", NULL};
static const char *presentazioni[] = {"application/vnd.oasis.opendocument.presentation", "application/vnd.ms-powerpoint",
	"application/vnd.openxmlformats-officedocument.presentationml", NULL};

/* il programma del catalogo che serve per questo tipo, secondo la fascia */
static const char *serve(const char *tipo) {
	if (di_tipo(tipo, presentazioni)) return "libreoffice";
	if (di_tipo(tipo, testi)) {
		char *f = NULL;
		g_file_get_contents("/run/mantice/fascia", &f, NULL, NULL);
		gboolean leggero = f && strstr(f, "fascia=leggero");
		g_free(f);
		return leggero ? "abiword-gnumeric" : "libreoffice";
	}
	if (!strcmp(tipo, "application/pdf")) return "evince";
	if (g_str_has_prefix(tipo, "video/") || g_str_has_prefix(tipo, "audio/")) return "celluloid";
	return NULL;
}

/* dal catalogo: nome e MB di un programma, se c'e' per questo computer (righe PROGRAMMA separate da tab) */
static gboolean dal_catalogo(const char *id, char **nome, char **mb) {
	char *uscita = NULL;
	char *argv[] = {"/usr/sbin/resurgo-programmi", "elenco", NULL};
	if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &uscita, NULL, NULL, NULL)) return FALSE;
	char **righe = g_strsplit(uscita, "\n", -1);
	gboolean trovato = FALSE;
	for (int k = 0; righe[k] && !trovato; k++) {
		char **c = g_strsplit(righe[k], "\t", -1);
		if (g_strv_length(c) == 8 && !strcmp(c[0], "PROGRAMMA") && !strcmp(c[1], id)) {
			*nome = g_strdup(_(c[2]));
			*mb = g_strdup(c[4]);
			trovato = TRUE;
		}
		g_strfreev(c);
	}
	g_strfreev(righe);
	g_free(uscita);
	return trovato;
}

static void apri_cartella(GFile *f) {
	GFile *su = g_file_get_parent(f);
	char *argv[] = {"pcmanfm", su ? g_file_get_path(su) : NULL, NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	g_free(argv[1]);
	if (su) g_object_unref(su);
}

int main(int argc, char **argv) {
	lingua_inizia();
	gtk_init(&argc, &argv);
	if (argc < 2) return 2;
	GFile *f = g_file_new_for_commandline_arg(argv[1]);
	char *percorso = g_file_get_path(f);
	if (!percorso) return 2;
	char *tipo = g_content_type_guess(percorso, NULL, 0, NULL);
	GFileInfo *fi = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE, 0, NULL, NULL);
	if (fi && g_file_info_get_content_type(fi)) { g_free(tipo); tipo = g_strdup(g_file_info_get_content_type(fi)); }
	if (fi) g_object_unref(fi);
	char *mime = g_content_type_get_mime_type(tipo);

	/* un programma o uno script non si lancia da qui: si mostra dov'e' */
	if (!g_file_test(percorso, G_FILE_TEST_IS_DIR) && (g_file_test(percorso, G_FILE_TEST_IS_EXECUTABLE)
			|| g_content_type_is_a(tipo, "application/x-desktop") || g_content_type_is_a(tipo, "application/x-executable")
			|| g_content_type_is_a(tipo, "application/x-shellscript"))) {
		apri_cartella(f);
		return 0;
	}
	GAppInfo *a = programma_per(tipo);
	if (a) {
		GList *uno = g_list_append(NULL, f);
		gboolean ok = g_app_info_launch(a, uno, NULL, NULL);
		g_list_free(uno);
		return ok ? 0 : 1;
	}
	/* solo le immagini semplici: un svg e' una pagina con i suoi script, da file:// non la si apre in favilla */
	static const char *semplici[] = {"image/png", "image/jpeg", "image/gif", "image/webp", "image/bmp", NULL};
	if (mime && g_strv_contains(semplici, mime)) {
		char *uri = g_file_get_uri(f);
		char *v[] = {"favilla", uri, NULL};
		g_spawn_async(NULL, v, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
		return 0;
	}

	const char *id = mime ? serve(mime) : NULL;
	char *nome = NULL, *mb = NULL, *file = g_file_get_basename(f);
	gboolean noto = id && dal_catalogo(id, &nome, &mb);
	GtkWidget *d = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_OTHER, GTK_BUTTONS_NONE,
		_("Per aprire %s ci vuole un programma che qui non c'è."), file);
	gtk_window_set_title(GTK_WINDOW(d), _("Apri"));
	if (noto) {
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d),
			_("Puoi installare %s da Programmi, circa %s MB. Il file resta su questo computer."), nome, mb);
		gtk_dialog_add_buttons(GTK_DIALOG(d), _("Annulla"), GTK_RESPONSE_CANCEL, _("Installa"), GTK_RESPONSE_OK, NULL);
		gtk_style_context_add_class(gtk_widget_get_style_context(
			gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_OK)), "suggested-action");
		gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
	} else {
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), _("Il file resta dov'è, nella cartella."));
		gtk_dialog_add_buttons(GTK_DIALOG(d), _("Mostra nella cartella"), GTK_RESPONSE_APPLY, _("Chiudi"), GTK_RESPONSE_CANCEL, NULL);
	}
	int r = gtk_dialog_run(GTK_DIALOG(d));
	gtk_widget_destroy(d);
	if (r == GTK_RESPONSE_OK) {
		char *v[] = {"resurgo-impostazioni", "programmi", (char *)id, NULL};
		g_spawn_async(NULL, v, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	} else if (r == GTK_RESPONSE_APPLY) {
		apri_cartella(f);
	}
	return 0;
}
