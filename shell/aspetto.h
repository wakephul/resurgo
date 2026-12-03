/*
 * l'aspetto del desktop, scelto al primo avvio e dalle impostazioni: sta in ~/.config/resurgo/aspetto
 * con le righe stile=windows|mac e modo=completo|web (e testo= e contrasto=, dalle impostazioni).
 * lo applica resurgo-aspetto (labwc e pannello).
 * qui: leggerlo, e le due domande con le anteprime disegnate (benvenuto e impostazioni).
 */
#include <gtk/gtk.h>
#include <glib/gi18n-lib.h>
#include <string.h>

/* stile e modo scritti nel file; se manca o e' strano: windows e completo */
static G_GNUC_UNUSED void aspetto_leggi(gboolean *mac, gboolean *web) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "aspetto", NULL), *testo = NULL;
	*mac = *web = FALSE;
	if (g_file_get_contents(f, &testo, NULL, NULL)) {
		*mac = strstr(testo, "stile=mac") != NULL;
		*web = strstr(testo, "modo=web") != NULL;
	}
	g_free(f); g_free(testo);
}

static GtkWidget *scelta_mac, *scelta_web;
static gboolean aspetto_subito;

/* scrive e applica: resurgo-aspetto rifa' labwc e pannello. aspetta: finisce prima di tornare (il benvenuto
 * che poi fa ripartire il desktop nella lingua nuova) */
static G_GNUC_UNUSED void aspetto_applica(gboolean aspetta) {
	char *argv[] = {"resurgo-aspetto",
		gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(scelta_mac)) ? "mac" : "windows",
		gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(scelta_web)) ? "web" : "completo", NULL};
	if (aspetta) g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
	else g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void aspetto_cambiata(GtkToggleButton *b, gpointer d) {
	(void)d;
	/* arrivano due segnali, uno per il pulsante che si spegne: si applica una volta sola */
	if (aspetto_subito && gtk_toggle_button_get_active(b)) aspetto_applica(FALSE);
}

static void aspetto_rettangolo(cairo_t *cr, double x, double y, double l, double a, double r, const char *colore) {
	GdkRGBA c;
	gdk_rgba_parse(&c, colore);
	gdk_cairo_set_source_rgba(cr, &c);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + l - r, y + r, r, -G_PI / 2, 0);
	cairo_arc(cr, x + l - r, y + a - r, r, 0, G_PI / 2);
	cairo_arc(cr, x + r, y + a - r, r, G_PI / 2, G_PI);
	cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
	cairo_close_path(cr);
	cairo_fill(cr);
}

/* l'anteprima: uno schermo piccolo con una finestra e la barra (windows) o barra e dock (mac) */
static gboolean aspetto_disegna(GtkWidget *w, cairo_t *cr, gpointer mac) {
	double l = gtk_widget_get_allocated_width(w), a = gtk_widget_get_allocated_height(w);
	aspetto_rettangolo(cr, 0, 0, l, a, 4, "#5A6B70");
	if (mac) {
		aspetto_rettangolo(cr, 0, 0, l, 7, 0, "#F3F3F3");
		aspetto_rettangolo(cr, 4, 1.5, 4, 4, 1, "#C4311B");
		aspetto_rettangolo(cr, 22, 16, l - 44, a - 42, 2, "#FFFFFF");
		aspetto_rettangolo(cr, 22, 16, l - 44, 7, 2, "#F3F3F3");
		for (int k = 0; k < 3; k++) aspetto_rettangolo(cr, 26 + k * 6, 18, 4, 4, 2, k ? "#DCDCDC" : "#C4311B");
		aspetto_rettangolo(cr, l / 2 - 30, a - 15, 60, 12, 4, "#F3F3F3");
		const char *colori[] = {"#C4311B", "#5A6B70", "#141414", "#5E5E5E"};
		for (int k = 0; k < 4; k++) aspetto_rettangolo(cr, l / 2 - 26 + k * 14, a - 13, 10, 8, 2, colori[k]);
	} else {
		aspetto_rettangolo(cr, 22, 12, l - 44, a - 34, 2, "#FFFFFF");
		aspetto_rettangolo(cr, 22, 12, l - 44, 7, 2, "#F3F3F3");
		for (int k = 0; k < 3; k++) aspetto_rettangolo(cr, l - 40 + k * 6, 14, 4, 4, 1, k == 2 ? "#C4311B" : "#DCDCDC");
		aspetto_rettangolo(cr, 0, a - 13, l, 13, 0, "#F3F3F3");
		aspetto_rettangolo(cr, 4, a - 10, 7, 7, 1, "#C4311B");
		aspetto_rettangolo(cr, 14, a - 10, 26, 7, 1, "#FFFFFF");
		for (int k = 0; k < 3; k++) aspetto_rettangolo(cr, 44 + k * 10, a - 10, 7, 7, 1, "#5E5E5E");
		aspetto_rettangolo(cr, l - 18, a - 10, 14, 7, 1, "#DCDCDC");
	}
	return FALSE;
}

/* una scelta: un pulsante che resta premuto, con anteprima (se c'e'), nome e una riga di spiegazione */
static GtkWidget *aspetto_scelta(GtkWidget *gruppo, const char *nome, const char *nota, int anteprima) {
	GtkWidget *b = gruppo ? gtk_radio_button_new_from_widget(GTK_RADIO_BUTTON(gruppo)) : gtk_radio_button_new(NULL);
	gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(b), FALSE);
	gtk_style_context_add_class(gtk_widget_get_style_context(b), "scelta");
	GtkWidget *dentro = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	if (anteprima) {
		GtkWidget *d = gtk_drawing_area_new();
		gtk_widget_set_size_request(d, 150, 90);
		gtk_widget_set_halign(d, GTK_ALIGN_START);
		g_signal_connect(d, "draw", G_CALLBACK(aspetto_disegna), GINT_TO_POINTER(anteprima == 2));
		gtk_box_pack_start(GTK_BOX(dentro), d, FALSE, FALSE, 4);
	}
	GtkWidget *n = gtk_label_new(nome);
	gtk_style_context_add_class(gtk_widget_get_style_context(n), "sottotitolo");
	gtk_label_set_xalign(GTK_LABEL(n), 0);
	GtkWidget *s = gtk_label_new(nota);
	gtk_style_context_add_class(gtk_widget_get_style_context(s), "nota");
	gtk_label_set_xalign(GTK_LABEL(s), 0);
	gtk_label_set_line_wrap(GTK_LABEL(s), TRUE);
	gtk_box_pack_start(GTK_BOX(dentro), n, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(dentro), s, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(b), dentro);
	g_signal_connect(b, "toggled", G_CALLBACK(aspetto_cambiata), NULL);
	return b;
}

static GtkWidget *aspetto_domanda(const char *testo) {
	GtkWidget *d = gtk_label_new(testo);
	gtk_style_context_add_class(gtk_widget_get_style_context(d), "sottotitolo");
	gtk_label_set_xalign(GTK_LABEL(d), 0);
	return d;
}

/* le due domande, gia' sulle scelte di adesso; subito = ogni clic si applica (impostazioni) */
static G_GNUC_UNUSED GtkWidget *aspetto_domande(gboolean subito) {
	gboolean mac, web;
	aspetto_leggi(&mac, &web);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	GtkWidget *riga1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_set_homogeneous(GTK_BOX(riga1), TRUE);
	GtkWidget *win = aspetto_scelta(NULL, _("Come Windows"), _("Barra in basso, menu a sinistra"), 1);
	scelta_mac = aspetto_scelta(win, _("Come Mac"), _("Barra in alto, programmi in basso"), 2);
	gtk_box_pack_start(GTK_BOX(riga1), win, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(riga1), scelta_mac, TRUE, TRUE, 0);
	GtkWidget *riga2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_set_homogeneous(GTK_BOX(riga2), TRUE);
	GtkWidget *completo = aspetto_scelta(NULL, _("Il computer completo"), _("Programmi, file e browser"), 0);
	scelta_web = aspetto_scelta(completo, _("Solo internet"), _("I siti come app, i documenti sul computer"), 0);
	gtk_box_pack_start(GTK_BOX(riga2), completo, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(riga2), scelta_web, TRUE, TRUE, 0);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mac ? scelta_mac : win), TRUE);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(web ? scelta_web : completo), TRUE);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Come vuoi il desktop?")), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), riga1, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Cosa ti serve?")), FALSE, FALSE, 8);
	gtk_box_pack_start(GTK_BOX(scatola), riga2, FALSE, FALSE, 0);
	aspetto_subito = subito;
	return scatola;
}
