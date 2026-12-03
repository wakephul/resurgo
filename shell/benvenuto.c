/*
 * resurgo-benvenuto: la finestra del primo avvio. prima la lingua, poi due domande (come vuoi il desktop, cosa
 * ti serve) e il pulsante Inizia, che scrive le scelte in ~/.config/resurgo/aspetto e le applica (resurgo-aspetto).
 * la lingua scelta (lingua.h) rifa' subito questa finestra; con Inizia, se e' diversa da quella con cui e' partito
 * il desktop, il desktop riparte (labwc esce, tty1 rientra da solo) e arriva tutto nella lingua nuova.
 * dalla chiavetta propone anche l'installazione. le regolazioni di mantice stanno nelle impostazioni.
 * esce subito se l'utente l'ha gia' chiusa una volta (~/.config/resurgo/benvenuto-visto);
 * con --sempre si apre comunque (per le prove).
 */
#include <gtk/gtk.h>
#include <string.h>
#include "dal-vivo.h"
#include "lingua.h"
#include "aspetto.h"

static char *visto(void) {
	return g_build_filename(g_get_user_config_dir(), "resurgo", "benvenuto-visto", NULL);
}

static void installa(GtkButton *b, gpointer d) {
	(void)b; (void)d;
	g_spawn_command_line_async("resurgo-installa", NULL);
}

/* la lingua del desktop di adesso: quella dell'accesso, anche dopo che la finestra e' ripartita in un'altra */
static const char *lingua_desktop(void) {
	const char *l = g_getenv("RESURGO_LINGUA_DESKTOP");
	return l ? l : "";
}

static char **argomenti;

static void lingua_cambiata(GtkComboBox *t, gpointer d) {
	(void)d;
	int k = gtk_combo_box_get_active(t);
	if (k < 0) return;
	lingua_scrivi(k);
	lingua_riparti(k, argomenti);
}

static void inizia(GtkButton *b, GtkWidget *finestra) {
	(void)b;
	gboolean riparti = strcmp(lingue[lingua_letta()].codice, lingua_desktop()) != 0;
	aspetto_applica(riparti);
	char *f = visto(), *d = g_path_get_dirname(f);
	g_mkdir_with_parents(d, 0700);
	g_file_set_contents(f, "", 0, NULL);
	g_free(f); g_free(d);
	/* la lingua nuova vale da un accesso nuovo (LANG e tastiera in /etc/profile.d/resurgo.sh) */
	if (riparti) g_spawn_command_line_async("labwc --exit", NULL);
	gtk_widget_destroy(finestra);
}

int main(int argc, char **argv) {
	/* ripartendo nella lingua scelta si torna qui con --sempre, e senza perdere la lingua del desktop */
	if (!g_getenv("RESURGO_LINGUA_DESKTOP")) g_setenv("RESURGO_LINGUA_DESKTOP", lingue[lingua_letta()].codice, TRUE);
	char *di_nuovo[] = {argv[0], "--sempre", NULL};
	argomenti = di_nuovo;
	lingua_inizia();
	gtk_init(&argc, &argv);
	char *f = visto();
	gboolean sempre = argc > 1 && !strcmp(argv[1], "--sempre");
	if (!sempre && g_file_test(f, G_FILE_TEST_EXISTS)) return 0;
	g_free(f);

	GtkWidget *finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(finestra), _("Benvenuto"));
	gtk_window_set_default_size(GTK_WINDOW(finestra), 560, -1);
	gtk_window_set_resizable(GTK_WINDOW(finestra), FALSE);
	g_signal_connect(finestra, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 24);
	GtkWidget *titolo = gtk_label_new(_("Benvenuto in Resurgo"));
	gtk_style_context_add_class(gtk_widget_get_style_context(titolo), "titolo");
	gtk_label_set_xalign(GTK_LABEL(titolo), 0);
	GtkWidget *sotto_titolo = gtk_label_new(_("Puoi cambiarlo quando vuoi dalle impostazioni."));
	gtk_style_context_add_class(gtk_widget_get_style_context(sotto_titolo), "nota");
	gtk_label_set_xalign(GTK_LABEL(sotto_titolo), 0);
	gtk_box_pack_start(GTK_BOX(scatola), titolo, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), sotto_titolo, FALSE, FALSE, 0);
	/* la lingua per prima: il resto della finestra si rifa' subito in quella */
	GtkWidget *lingua = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *nome_lingua = gtk_label_new(_("Lingua"));
	gtk_style_context_add_class(gtk_widget_get_style_context(nome_lingua), "sottotitolo");
	gtk_box_pack_start(GTK_BOX(lingua), nome_lingua, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(lingua), lingua_tendina(G_CALLBACK(lingua_cambiata), NULL), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), lingua, FALSE, FALSE, 14);
	/* scelta un'altra lingua: lo schermo diventa nero un momento, meglio dirlo prima */
	if (strcmp(lingue[lingua_letta()].codice, lingua_desktop())) {
		GtkWidget *nota = gtk_label_new(_("Con Inizia il desktop riparte nella lingua scelta."));
		gtk_style_context_add_class(gtk_widget_get_style_context(nota), "nota");
		gtk_label_set_xalign(GTK_LABEL(nota), 0);
		gtk_box_pack_start(GTK_BOX(scatola), nota, FALSE, FALSE, 0);
	}
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domande(FALSE), FALSE, FALSE, 0);

	GtkWidget *sotto = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	/* dalla chiavetta: si puo' installare da qui (e dal menu) */
	if (dal_vivo()) {
		GtkWidget *nota = gtk_label_new(_("Resurgo sta girando dalla chiavetta. Per tenerlo, installalo sul disco."));
		gtk_style_context_add_class(gtk_widget_get_style_context(nota), "nota");
		gtk_label_set_xalign(GTK_LABEL(nota), 0);
		gtk_label_set_line_wrap(GTK_LABEL(nota), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(nota), 36);
		GtkWidget *metti = gtk_button_new_with_label(_("Installa Resurgo"));
		gtk_widget_set_valign(metti, GTK_ALIGN_CENTER);
		g_signal_connect(metti, "clicked", G_CALLBACK(installa), NULL);
		gtk_box_pack_start(GTK_BOX(sotto), nota, TRUE, TRUE, 0);
		gtk_box_pack_start(GTK_BOX(sotto), metti, FALSE, FALSE, 0);
	}
	GtkWidget *via = gtk_button_new_with_label(_("Inizia"));
	gtk_style_context_add_class(gtk_widget_get_style_context(via), "suggested-action");
	gtk_widget_set_valign(via, GTK_ALIGN_CENTER);
	g_signal_connect(via, "clicked", G_CALLBACK(inizia), finestra);
	gtk_box_pack_end(GTK_BOX(sotto), via, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), sotto, FALSE, FALSE, 0);

	gtk_container_add(GTK_CONTAINER(finestra), scatola);
	gtk_widget_show_all(finestra);
	gtk_widget_grab_focus(via);
	gtk_main();
	return 0;
}
