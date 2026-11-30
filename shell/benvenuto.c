/*
 * resurgo-benvenuto: la finestra del primo avvio. due domande (come vuoi il desktop, cosa ti serve)
 * e il pulsante Inizia, che scrive le scelte in ~/.config/resurgo/aspetto e le applica (resurgo-aspetto).
 * dalla chiavetta propone anche l'installazione. le regolazioni di mantice stanno nelle impostazioni.
 * esce subito se l'utente l'ha gia' chiusa una volta (~/.config/resurgo/benvenuto-visto);
 * con --sempre si apre comunque (per le prove).
 */
#include <gtk/gtk.h>
#include <string.h>
#include "dal-vivo.h"
#include "aspetto.h"

static char *visto(void) {
	return g_build_filename(g_get_user_config_dir(), "resurgo", "benvenuto-visto", NULL);
}

static void installa(GtkButton *b, gpointer d) {
	(void)b; (void)d;
	g_spawn_command_line_async("resurgo-installa", NULL);
}

static void inizia(GtkButton *b, GtkWidget *finestra) {
	(void)b;
	aspetto_applica();
	char *f = visto(), *d = g_path_get_dirname(f);
	g_mkdir_with_parents(d, 0700);
	g_file_set_contents(f, "", 0, NULL);
	g_free(f); g_free(d);
	gtk_widget_destroy(finestra);
}

int main(int argc, char **argv) {
	gtk_init(&argc, &argv);
	char *f = visto();
	gboolean sempre = argc > 1 && !strcmp(argv[1], "--sempre");
	if (!sempre && g_file_test(f, G_FILE_TEST_EXISTS)) return 0;
	g_free(f);

	GtkWidget *finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(finestra), "Benvenuto");
	gtk_window_set_default_size(GTK_WINDOW(finestra), 560, -1);
	gtk_window_set_resizable(GTK_WINDOW(finestra), FALSE);
	g_signal_connect(finestra, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 24);
	GtkWidget *titolo = gtk_label_new("Benvenuto in Resurgo");
	gtk_style_context_add_class(gtk_widget_get_style_context(titolo), "titolo");
	gtk_label_set_xalign(GTK_LABEL(titolo), 0);
	GtkWidget *sotto_titolo = gtk_label_new("Puoi cambiarlo quando vuoi dalle impostazioni.");
	gtk_style_context_add_class(gtk_widget_get_style_context(sotto_titolo), "nota");
	gtk_label_set_xalign(GTK_LABEL(sotto_titolo), 0);
	gtk_box_pack_start(GTK_BOX(scatola), titolo, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), sotto_titolo, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domande(FALSE), FALSE, FALSE, 14);

	GtkWidget *sotto = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	/* dalla chiavetta: si puo' installare da qui (e dal menu) */
	if (dal_vivo()) {
		GtkWidget *nota = gtk_label_new("Resurgo sta girando dalla chiavetta. Per tenerlo, installalo sul disco.");
		gtk_style_context_add_class(gtk_widget_get_style_context(nota), "nota");
		gtk_label_set_xalign(GTK_LABEL(nota), 0);
		gtk_label_set_line_wrap(GTK_LABEL(nota), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(nota), 36);
		GtkWidget *metti = gtk_button_new_with_label("Installa Resurgo");
		gtk_widget_set_valign(metti, GTK_ALIGN_CENTER);
		g_signal_connect(metti, "clicked", G_CALLBACK(installa), NULL);
		gtk_box_pack_start(GTK_BOX(sotto), nota, TRUE, TRUE, 0);
		gtk_box_pack_start(GTK_BOX(sotto), metti, FALSE, FALSE, 0);
	}
	GtkWidget *via = gtk_button_new_with_label("Inizia");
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
