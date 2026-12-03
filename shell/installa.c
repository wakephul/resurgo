/*
 * resurgo-installa: la finestra dell'installatore. non tocca i dischi: chiede tutto al motore
 * (/usr/sbin/resurgo-installa-disco, come root via doas), col contratto di docs/installazione-progetto.md:
 * elenca -> json, piano -> json, installa -> righe PASSO/PERCENTO/FATTO/ERRORE.
 * RESURGO_MOTORE=percorso usa un altro motore, senza doas (per le prove: build/prova/motore-finto).
 * pagine: dove, come, spazio (solo accanto a windows), documenti (se windows ha utenti), riepilogo,
 * avanzamento, fine. avanti e' alt+a, indietro alt+d, installa alt+i.
 * in basso a sinistra la lingua (lingua.h): la finestra riparte subito in quella, e il sistema installato la
 * prende dalla casa, che il motore copia sul disco.
 */
#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <string.h>
#include "lingua.h"

#define MOTORE "/usr/sbin/resurgo-installa-disco"
#define GIB 1073741824.0
#define GB 1e9
/* resurgo vuole almeno 5 GiB; il cursore va a GB interi (da 10^9, come --resurgo-gb), quindi parte da 6 */
#define MINIMO (5 * GIB)
#define MINIMO_GB 6
#define REGISTRO "/tmp/resurgo-installa.log"

/* colori del disco disegnato */
#define C_WIN_USATO 0x5A6B70
#define C_WIN_LIBERO 0xA7B3B6
#define C_RESURGO 0xC4311B
#define C_ALTRO 0xDCDCDC

typedef struct { char *testo; double byte; guint colore; } Pezzo;
typedef struct { Pezzo p[4]; int n; } Barra;

static struct {
	GtkWidget *finestra, *pile, *indietro, *avanti, *segno, *lingua;
	char **argv;
	/* dove */
	GtkWidget *dischi, *dove_nota;
	/* come */
	GtkWidget *r_accanto, *r_libero, *r_tutto, *d_accanto, *d_libero, *d_tutto, *perche_accanto;
	/* spazio */
	GtkWidget *cursore, *n_windows, *n_resurgo, *n_limiti, *barra_dopo;
	Barra adesso, dopo;
	/* documenti */
	GtkWidget *copia, *d_utenti, *d_dove;
	/* riepilogo */
	GtkWidget *r_attesa, *r_cancella, *r_capito, *r_passi, *r_motivo, *r_barra;
	Barra finale;
	gboolean piano_ok;
	/* avanzamento e fine */
	GtkWidget *a_passo, *a_barra, *f_titolo, *f_testo, *attesa_testo, *attesa_giro;
	JsonNode *elenco;
	JsonObject *disco, *windows;
	const char *modo;
	int gb_max;
	gboolean scrivendo, riuscito, finito;
	char *ultimo_errore;
	GString *passi_fatti;
} s;

/* ---------- piccoli attrezzi ---------- */

/* byte -> "120 GB", "4,2 GB" o "5 MB": GB da 10^9 come sulle etichette dei dischi, una cifra sotto i 10 */
static char *gb(double byte) {
	double g = byte / 1e9;
	if (g < 1) return g_strdup_printf("%.0f MB", byte / 1e6);
	char *t = g < 10 ? g_strdup_printf("%.1f GB", g) : g_strdup_printf("%.0f GB", g);
	/* traduttori: il separatore dei decimali, "," o "." */
	const char *virgola = _(",");
	for (char *c = t; *c; c++) if (*c == '.') *c = *virgola;
	return t;
}

static const char *testo_di(JsonObject *o, const char *k) {
	return o && json_object_has_member(o, k) ? json_object_get_string_member_with_default(o, k, "") : "";
}
static double numero(JsonObject *o, const char *k) {
	return o && json_object_has_member(o, k) ? json_object_get_double_member_with_default(o, k, 0) : 0;
}
static gboolean vero(JsonObject *o, const char *k) {
	return o && json_object_has_member(o, k) && json_object_get_boolean_member_with_default(o, k, FALSE);
}

static GtkWidget *etichetta(const char *testo, const char *classe) {
	GtkWidget *l = gtk_label_new(testo);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 60);
	if (classe) gtk_style_context_add_class(gtk_widget_get_style_context(l), classe);
	return l;
}

/* una pagina: titolo, una riga di spiegazione, poi il contenuto (che scorre se lo schermo e' basso) */
static GtkWidget *pagina(const char *nome, const char *titolo, const char *spiega) {
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 20);
	gtk_box_pack_start(GTK_BOX(scatola), etichetta(titolo, "titolo"), FALSE, FALSE, 0);
	if (spiega) gtk_box_pack_start(GTK_BOX(scatola), etichetta(spiega, NULL), FALSE, FALSE, 0);
	GtkWidget *scorri = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scorri), scatola);
	gtk_stack_add_named(GTK_STACK(s.pile), scorri, nome);
	return scatola;
}

/* ---------- il disco disegnato ---------- */

static void barra_metti(Barra *b, int k, const char *testo, double byte, guint colore) {
	g_free(b->p[k].testo);
	b->p[k].testo = g_strdup(testo);
	b->p[k].byte = byte > 0 ? byte : 0;
	b->p[k].colore = colore;
	if (k >= b->n) b->n = k + 1;
}

static gboolean disegna(GtkWidget *w, cairo_t *cr, Barra *b) {
	int larga = gtk_widget_get_allocated_width(w), alta = gtk_widget_get_allocated_height(w);
	double totale = 0;
	for (int k = 0; k < b->n; k++) totale += b->p[k].byte;
	if (totale <= 0) return FALSE;
	double x = 0;
	for (int k = 0; k < b->n; k++) {
		double l = b->p[k].byte / totale * larga;
		if (l <= 0) continue;
		guint c = b->p[k].colore;
		cairo_set_source_rgb(cr, (c >> 16) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0);
		cairo_rectangle(cr, x, 0, l, alta);
		cairo_fill(cr);
		/* il testo solo se ci sta */
		PangoLayout *pl = gtk_widget_create_pango_layout(w, b->p[k].testo);
		int tl, ta;
		pango_layout_get_pixel_size(pl, &tl, &ta);
		if (tl + 12 <= l) {
			gboolean chiaro = c == C_ALTRO || c == C_WIN_LIBERO;
			cairo_set_source_rgb(cr, chiaro ? 0.08 : 1, chiaro ? 0.08 : 1, chiaro ? 0.08 : 1);
			cairo_move_to(cr, x + 6, (alta - ta) / 2.0);
			pango_cairo_show_layout(cr, pl);
		}
		g_object_unref(pl);
		x += l;
		/* una riga bianca tra un pezzo e l'altro */
		cairo_set_source_rgb(cr, 1, 1, 1);
		cairo_rectangle(cr, x - 1, 0, 2, alta);
		cairo_fill(cr);
	}
	return FALSE;
}

static GtkWidget *nuova_barra(Barra *b) {
	GtkWidget *a = gtk_drawing_area_new();
	gtk_widget_set_size_request(a, -1, 34);
	g_signal_connect(a, "draw", G_CALLBACK(disegna), b);
	return a;
}

/* ---------- il motore ---------- */

static GPtrArray *comando(const char *cosa) {
	GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
	const char *finto = g_getenv("RESURGO_MOTORE");
	if (finto && *finto) g_ptr_array_add(a, g_strdup(finto));
	else { g_ptr_array_add(a, g_strdup("doas")); g_ptr_array_add(a, g_strdup("-n")); g_ptr_array_add(a, g_strdup(MOTORE)); }
	g_ptr_array_add(a, g_strdup(cosa));
	if (strcmp(cosa, "elenca")) {
		g_ptr_array_add(a, g_strdup("--disco"));
		g_ptr_array_add(a, g_strdup(testo_di(s.disco, "dev")));
		g_ptr_array_add(a, g_strdup("--modo"));
		g_ptr_array_add(a, g_strdup(s.modo));
		if (!strcmp(s.modo, "accanto")) {
			g_ptr_array_add(a, g_strdup("--resurgo-gb"));
			g_ptr_array_add(a, g_strdup_printf("%d", (int)gtk_range_get_value(GTK_RANGE(s.cursore))));
		}
		if (s.windows && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(s.copia))) g_ptr_array_add(a, g_strdup("--documenti"));
	}
	g_ptr_array_add(a, NULL);
	return a;
}

/* lancia il motore e passa a fatto() l'oggetto json che scrive (o NULL e il perche') */
typedef void (*Risposta)(JsonNode *json, const char *errore);

static void risposta(GObject *o, GAsyncResult *r, gpointer dati) {
	char *uscita = NULL, *err = NULL;
	GError *e = NULL;
	JsonNode *json = NULL;
	if (g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &uscita, &err, &e)) {
		json = uscita ? json_from_string(uscita, NULL) : NULL;
		if (json && !JSON_NODE_HOLDS_OBJECT(json)) { json_node_unref(json); json = NULL; }
	}
	((Risposta)dati)(json, e ? e->message : err && *err ? err : _("il motore non ha risposto"));
	g_clear_error(&e);
	g_free(uscita); g_free(err);
}

static void chiedi(const char *cosa, Risposta fatto) {
	GPtrArray *a = comando(cosa);
	GError *e = NULL;
	GSubprocess *p = g_subprocess_newv((const char *const *)a->pdata,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &e);
	g_ptr_array_free(a, TRUE);
	if (!p) { fatto(NULL, e->message); g_error_free(e); return; }
	g_subprocess_communicate_utf8_async(p, NULL, NULL, risposta, fatto);
	g_object_unref(p);
}

/* ---------- l'ordine delle pagine ---------- */

static double documenti_byte(void) {
	double t = 0;
	JsonArray *u = s.windows && json_object_has_member(s.windows, "utenti") ? json_object_get_array_member(s.windows, "utenti") : NULL;
	for (guint k = 0; u && k < json_array_get_length(u); k++) t += numero(json_array_get_object_element(u, k), "documenti_byte");
	return t;
}

static gboolean serve(const char *nome) {
	if (!strcmp(nome, "spazio")) return s.modo && !strcmp(s.modo, "accanto");
	if (!strcmp(nome, "documenti")) return s.windows && s.modo && documenti_byte() > 0;
	return TRUE;
}

static const char *ordine[] = {"dove", "come", "spazio", "documenti", "riepilogo", NULL};

static void entra(const char *nome);
static void prepara_come(void);

static void sposta(int verso) {
	const char *ora = gtk_stack_get_visible_child_name(GTK_STACK(s.pile));
	int k = 0;
	while (ordine[k] && strcmp(ordine[k], ora)) k++;
	if (!ordine[k]) return;
	for (k += verso; k >= 0 && ordine[k]; k += verso) if (serve(ordine[k])) { entra(ordine[k]); return; }
}

/* avanti, indietro e "passo 2 di 5" in basso */
static void aggiorna_pulsanti(void) {
	const char *ora = gtk_stack_get_visible_child_name(GTK_STACK(s.pile));
	int n = 0, qui = 0;
	for (int k = 0; ordine[k]; k++) if (serve(ordine[k])) { n++; if (!strcmp(ordine[k], ora)) qui = n; }
	char *t = qui ? g_strdup_printf(_("Passo %d di %d"), qui, n) : g_strdup("");
	gtk_label_set_text(GTK_LABEL(s.segno), t);
	g_free(t);
	gboolean scelta = qui > 0;
	gtk_widget_set_visible(s.indietro, scelta && qui > 1);
	gboolean puo = scelta;
	if (!strcmp(ora, "dove")) puo = s.disco != NULL;
	if (!strcmp(ora, "come")) puo = s.modo != NULL;
	if (!strcmp(ora, "riepilogo"))
		puo = s.piano_ok && (strcmp(s.modo, "tutto") || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(s.r_capito)));
	gtk_button_set_label(GTK_BUTTON(s.avanti), !strcmp(ora, "riepilogo") ? _("_Installa") :
		!strcmp(ora, "fine") ? (s.riuscito ? _("_Riavvia") : _("_Chiudi")) : _("_Avanti"));
	gtk_widget_set_visible(s.avanti, scelta || (!strcmp(ora, "fine")));
	/* la lingua solo prima di cominciare: ripartire butta via le scelte, non un'installazione */
	gtk_widget_set_visible(s.lingua, !s.scrivendo && !s.finito);
	gtk_widget_set_sensitive(s.avanti, puo || !strcmp(ora, "fine"));
}

/* ---------- dove ---------- */

static void disco_scelto(GtkListBox *l, GtkListBoxRow *riga, gpointer d) {
	(void)l; (void)d;
	s.disco = riga ? g_object_get_data(G_OBJECT(riga), "disco") : NULL;
	s.windows = NULL;
	s.modo = NULL;
	JsonArray *sis = s.disco && json_object_has_member(s.disco, "sistemi") ? json_object_get_array_member(s.disco, "sistemi") : NULL;
	for (guint k = 0; sis && k < json_array_get_length(sis); k++) {
		JsonObject *o = json_array_get_object_element(sis, k);
		if (!strcmp(testo_di(o, "tipo"), "windows")) { s.windows = o; break; }
	}
	/* la pagina "come" si prepara subito: la scelta proposta decide quante pagine ci sono */
	if (s.disco) prepara_come();
	aggiorna_pulsanti();
}

static char *cosa_ce(JsonObject *d) {
	GString *t = g_string_new("");
	if (vero(d, "rimovibile")) g_string_append(t, _("Disco esterno. "));
	JsonArray *sis = json_object_has_member(d, "sistemi") ? json_object_get_array_member(d, "sistemi") : NULL;
	guint n = sis ? json_array_get_length(sis) : 0;
	for (guint k = 0; k < n; k++) {
		JsonObject *o = json_array_get_object_element(sis, k);
		char *usati = gb(numero(o, "usati_byte")), *tot = gb(numero(o, "byte"));
		const char *nome = *testo_di(o, "nome") ? testo_di(o, "nome") : _("un altro sistema");
		if (numero(o, "usati_byte") > 0) g_string_append_printf(t, _("C'è %s: usa %s su %s. "), nome, usati, tot);
		else g_string_append_printf(t, "C'è %s. ", nome);
		g_free(usati); g_free(tot);
	}
	if (numero(d, "libero_byte") > 0) { char *l = gb(numero(d, "libero_byte")); g_string_append_printf(t, _("Spazio libero: %s. "), l); g_free(l); }
	if (!n && !numero(d, "libero_byte"))
		g_string_append(t, !*testo_di(d, "tabella") ? _("Il disco è vuoto.") : _("Non c'è un sistema che conosco."));
	if (numero(d, "byte") < MINIMO) {
		char *m = gb(MINIMO);
		g_string_printf(t, _("Troppo piccolo: Resurgo ha bisogno di almeno %s."), m);
		g_free(m);
	}
	return g_string_free(t, FALSE);
}

static void riempi_dischi(JsonObject *el) {
	JsonArray *dd = json_object_has_member(el, "dischi") ? json_object_get_array_member(el, "dischi") : NULL;
	const char *avvio = testo_di(el, "disco_di_avvio");
	/* partito dai file che il programma per windows ha messo in C:\Resurgo: si installa proprio su quel disco,
	 * nello spazio liberato (il modo libero, proposto da prepara_come) */
	gboolean da_windows = !strcmp(testo_di(el, "dal_vivo"), "windows");
	GtkListBoxRow *primo = NULL;
	int buoni = 0;
	for (guint k = 0; dd && k < json_array_get_length(dd); k++) {
		JsonObject *d = json_array_get_object_element(dd, k);
		gboolean e_avvio = !strcmp(testo_di(d, "dev"), avvio);
		if (e_avvio && !da_windows) continue;
		char *grande = gb(numero(d, "byte"));
		char *nome = *testo_di(d, "modello") ? g_strdup_printf("%s  (%s)", testo_di(d, "modello"), grande)
			: g_strdup_printf(_("Disco da %s"), grande);
		char *dice = cosa_ce(d);
		GtkWidget *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
		GtkWidget *icona = gtk_image_new_from_icon_name("drive-harddisk", GTK_ICON_SIZE_DND);
		GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		/* l'aria attorno a tutta la riga, icona compresa, non solo al testo */
		gtk_container_set_border_width(GTK_CONTAINER(riga), 6);
		gtk_box_pack_start(GTK_BOX(testi), etichetta(nome, "sottotitolo"), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(testi), etichetta(dice, "nota"), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(riga), icona, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(riga), testi, TRUE, TRUE, 0);
		GtkWidget *r = gtk_list_box_row_new();
		gtk_container_add(GTK_CONTAINER(r), riga);
		g_object_set_data(G_OBJECT(r), "disco", d);
		gboolean basta = numero(d, "byte") >= MINIMO;
		gtk_widget_set_sensitive(r, basta);
		gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(r), basta);
		gtk_list_box_insert(GTK_LIST_BOX(s.dischi), r, -1);
		if (basta) { buoni++; if (!primo || (e_avvio && da_windows)) primo = GTK_LIST_BOX_ROW(r); }
		g_free(grande); g_free(nome); g_free(dice);
	}
	GString *nota = g_string_new("");
	if (!buoni) g_string_append(nota, _("Non trovo un disco dove installare Resurgo. "));
	if (!strcmp(testo_di(el, "dal_vivo"), "chiavetta")) g_string_append(nota, _("La chiavetta da cui sta partendo Resurgo non è in elenco."));
	if (da_windows) {
		/* le scelte fatte in windows (C:\Resurgo\scelte.json): per ora solo se copiare i documenti */
		JsonParser *p = json_parser_new();
		if (json_parser_load_from_file(p, "/media/vivo/Resurgo/scelte.json", NULL) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p)))
			gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s.copia), vero(json_node_get_object(json_parser_get_root(p)), "documenti"));
		g_object_unref(p);
		g_string_append(nota, _("Resurgo sta partendo dai file messi da Windows: installalo sullo stesso disco, nello spazio che hai liberato."));
	}
	gtk_label_set_text(GTK_LABEL(s.dove_nota), nota->str);
	g_string_free(nota, TRUE);
	gtk_widget_show_all(s.dischi);
	if (primo) gtk_list_box_select_row(GTK_LIST_BOX(s.dischi), primo);
}

static void elencati(JsonNode *json, const char *errore) {
	gtk_spinner_stop(GTK_SPINNER(s.attesa_giro));
	if (!json) {
		char *t = g_strdup_printf(_("Non riesco a leggere i dischi di questo computer. Il motore dice: %s"), errore);
		gtk_label_set_text(GTK_LABEL(s.attesa_testo), t);
		g_free(t);
		gtk_widget_hide(s.attesa_giro);
		return;
	}
	s.elenco = json;
	riempi_dischi(json_node_get_object(json));
	entra("dove");
}

/* ---------- come ---------- */

static void modo_scelto(GtkToggleButton *b, const char *modo) {
	if (gtk_toggle_button_get_active(b)) s.modo = modo;
	aggiorna_pulsanti();
}

static GtkWidget *scelta(GtkWidget *scatola, GtkWidget *gruppo, const char *titolo, const char *modo, GtkWidget **spiega) {
	GtkWidget *b = gruppo ? gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(gruppo), titolo)
		: gtk_radio_button_new_with_label(NULL, titolo);
	gtk_style_context_add_class(gtk_widget_get_style_context(gtk_bin_get_child(GTK_BIN(b))), "sottotitolo");
	g_signal_connect(b, "toggled", G_CALLBACK(modo_scelto), (gpointer)modo);
	*spiega = etichetta("", "nota");
	gtk_widget_set_margin_start(*spiega, 26);
	gtk_widget_set_margin_bottom(*spiega, 8);
	gtk_box_pack_start(GTK_BOX(scatola), b, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), *spiega, FALSE, FALSE, 0);
	return b;
}

static void prepara_come(void) {
	/* quanto si puo' togliere a windows lo dice il motore (cedibili_byte, 0 se non si restringe) */
	s.gb_max = s.windows ? (int)(numero(s.windows, "cedibili_byte") / GB) : 0;
	const char *perche = NULL;
	if (s.windows && (!vero(s.windows, "ridimensionabile") || s.gb_max < MINIMO_GB))
		perche = *testo_di(s.windows, "motivo") ? testo_di(s.windows, "motivo") : _("Windows non si può restringere.");
	/* partiti da windows lo spazio e' gia' stato liberato: "accanto" confonderebbe (windows e' aperto da noi) */
	gboolean da_windows = s.elenco && !strcmp(testo_di(json_node_get_object(s.elenco), "dal_vivo"), "windows");
	gboolean accanto = s.windows != NULL && !da_windows, puo_accanto = accanto && !perche;
	/* il disco con dentro il file da cui resurgo sta girando non si cancella tutto (lo rifiuta anche il motore) */
	gboolean tutto = !(da_windows && !strcmp(testo_di(s.disco, "dev"),
		testo_di(json_node_get_object(s.elenco), "disco_di_avvio")));
	gtk_widget_set_visible(s.r_tutto, tutto);
	gtk_widget_set_visible(s.d_tutto, tutto);
	gtk_widget_set_visible(s.r_accanto, accanto);
	gtk_widget_set_visible(s.d_accanto, accanto);
	gtk_widget_set_sensitive(s.r_accanto, puo_accanto);
	gtk_widget_set_sensitive(s.d_accanto, puo_accanto);
	gtk_widget_set_visible(s.perche_accanto, accanto && perche);
	if (perche) {
		char *t = g_strdup_printf(_("Adesso non si può. %s\nQuando l'hai sistemato, riapri l'installazione."), perche);
		gtk_label_set_text(GTK_LABEL(s.perche_accanto), t);
		g_free(t);
	}
	const char *nome = s.windows && *testo_di(s.windows, "nome") ? testo_di(s.windows, "nome") : "Windows";
	char *t = g_strdup_printf(_("%s resta con i suoi programmi e i suoi file. All'accensione scegli quale dei due far partire."), nome);
	gtk_label_set_text(GTK_LABEL(s.d_accanto), t);
	g_free(t);

	double libero = numero(s.disco, "libero_byte");
	gboolean puo_libero = libero >= MINIMO;
	gtk_widget_set_visible(s.r_libero, puo_libero);
	gtk_widget_set_visible(s.d_libero, puo_libero);
	char *l = gb(libero);
	t = g_strdup_printf(_("Resurgo usa i %s liberi del disco. Quello che c'è già resta com'è."), l);
	gtk_label_set_text(GTK_LABEL(s.d_libero), t);
	g_free(t); g_free(l);

	t = s.windows ? g_strdup_printf(_("Il disco viene cancellato, %s compreso, e Resurgo prende tutto lo spazio."), nome)
		: g_strdup(_("Il disco viene cancellato e Resurgo prende tutto lo spazio."));
	gtk_label_set_text(GTK_LABEL(s.d_tutto), t);
	g_free(t);

	/* la scelta proposta: quella che non cancella niente, se c'e' */
	GtkWidget *proposta = puo_libero ? s.r_libero : puo_accanto ? s.r_accanto : s.r_tutto;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(proposta), TRUE);
	s.modo = proposta == s.r_libero ? "libero" : proposta == s.r_accanto ? "accanto" : "tutto";
}

/* ---------- spazio ---------- */

static void spazio_cambiato(GtkRange *r, gpointer d) {
	(void)d;
	/* resurgo prende quello che toglie a windows piu' lo spazio gia' libero del disco */
	double tolti = gtk_range_get_value(r) * GB, libero = numero(s.disco, "libero_byte");
	double win = numero(s.windows, "byte"), usati = numero(s.windows, "usati_byte");
	char *w = gb(win), *u = gb(usati), *dopo = gb(win - tolti), *rg = gb(tolti + libero), *tg = gb(tolti), *lg = gb(libero);
	char *t = g_strdup_printf(_("Windows: %s, ne usa %s  →  %s"), w, u, dopo);
	gtk_label_set_text(GTK_LABEL(s.n_windows), t);
	g_free(t);
	t = libero >= 1e8 ? g_strdup_printf(_("Resurgo: %s  (%s tolti a Windows e %s già liberi)"), rg, tg, lg)
		: g_strdup_printf(_("Resurgo: %s"), rg);
	gtk_label_set_text(GTK_LABEL(s.n_resurgo), t);
	g_free(t);
	char *tw = g_strdup_printf("Windows %s", dopo), *tr = g_strdup_printf("Resurgo %s", rg);
	barra_metti(&s.dopo, 0, "", usati, C_WIN_USATO);
	barra_metti(&s.dopo, 1, tw, win - tolti - usati, C_WIN_LIBERO);
	barra_metti(&s.dopo, 2, tr, tolti + libero, C_RESURGO);
	gtk_widget_queue_draw(s.barra_dopo);
	g_free(w); g_free(u); g_free(dopo); g_free(rg); g_free(tg); g_free(lg); g_free(tw); g_free(tr);
}

static void prepara_spazio(void) {
	double win = numero(s.windows, "byte"), usati = numero(s.windows, "usati_byte"), libero = numero(s.disco, "libero_byte");
	char *w = gb(win), *l = gb(libero);
	char *tw = g_strdup_printf("Windows %s", w), *tl = g_strdup_printf(_("libero %s"), l);
	s.adesso.n = 0;
	barra_metti(&s.adesso, 0, "", usati, C_WIN_USATO);
	barra_metti(&s.adesso, 1, tw, win - usati, C_WIN_LIBERO);
	if (libero > 0) barra_metti(&s.adesso, 2, tl, libero, C_ALTRO);
	g_free(w); g_free(l); g_free(tw); g_free(tl);
	gtk_range_set_range(GTK_RANGE(s.cursore), MINIMO_GB, s.gb_max);
	gtk_scale_clear_marks(GTK_SCALE(s.cursore));
	/* proposta, come il motore: la meta' di quello che si puo' dare, almeno 20 GB se ci stanno */
	gtk_range_set_value(GTK_RANGE(s.cursore), MIN(s.gb_max, MAX(20, s.gb_max / 2)));
	char *min = gb(MINIMO_GB * GB), *max = gb(s.gb_max * GB), *cons = gb(20 * GB);
	char *consiglio = s.gb_max >= 20 ? g_strdup_printf(_(" Per Resurgo consiglio almeno %s."), cons) : g_strdup("");
	char *t = g_strdup_printf(_("A Windows puoi togliere da %s a %s: tiene sempre lo spazio che usa, più un margine.%s"),
		min, max, consiglio);
	g_free(consiglio);
	gtk_label_set_text(GTK_LABEL(s.n_limiti), t);
	g_free(t); g_free(min); g_free(max); g_free(cons);
	spazio_cambiato(GTK_RANGE(s.cursore), NULL);
}

/* ---------- documenti ---------- */

static void prepara_documenti(void) {
	JsonArray *u = json_object_get_array_member(s.windows, "utenti");
	GString *t = g_string_new("");
	for (guint k = 0; k < json_array_get_length(u); k++) {
		JsonObject *o = json_array_get_object_element(u, k);
		char *q = gb(numero(o, "documenti_byte"));
		g_string_append_printf(t, "%s%s: %s", k ? "\n" : "", testo_di(o, "nome"), q);
		g_free(q);
	}
	gtk_label_set_text(GTK_LABEL(s.d_utenti), t->str);
	g_string_free(t, TRUE);
	gtk_label_set_text(GTK_LABEL(s.d_dove), !strcmp(s.modo, "tutto")
		? _("Prima di cancellare il disco li metto al sicuro sulla chiavetta, poi li sposto in Resurgo.")
		: _("Windows resta com'è: i documenti restano anche lì."));
}

/* ---------- riepilogo ---------- */

static void svuota(GtkWidget *c) {
	GList *figli = gtk_container_get_children(GTK_CONTAINER(c));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
}

static void pianificato(JsonNode *json, const char *errore) {
	gtk_widget_hide(s.r_attesa);
	JsonObject *p = json ? json_node_get_object(json) : NULL;
	s.piano_ok = p && vero(p, "ok");
	if (!s.piano_ok) {
		const char *m = p ? testo_di(p, "motivo") : errore;
		char *t = g_strdup_printf(_("Così non si può installare. %s"), m);
		gtk_label_set_text(GTK_LABEL(s.r_motivo), t);
		g_free(t);
		gtk_widget_show(s.r_motivo);
	} else {
		JsonArray *passi = json_object_get_array_member(p, "passi");
		for (guint k = 0; passi && k < json_array_get_length(passi); k++) {
			char *t = g_strdup_printf("%u.  %s", k + 1, json_array_get_string_element(passi, k));
			gtk_box_pack_start(GTK_BOX(s.r_passi), etichetta(t, NULL), FALSE, FALSE, 0);
			g_free(t);
		}
		gtk_widget_show_all(s.r_passi);
		/* il disco dopo: windows (se resta), resurgo, il resto */
		double tot = numero(s.disco, "byte"), win = numero(p, "windows_byte_dopo"), res = numero(p, "resurgo_byte");
		char *w = gb(win), *r = gb(res);
		char *tw = g_strdup_printf("Windows %s", w), *tr = g_strdup_printf("Resurgo %s", r);
		s.finale.n = 0;
		barra_metti(&s.finale, 0, tw, win, C_WIN_LIBERO);
		barra_metti(&s.finale, 1, tr, res, C_RESURGO);
		barra_metti(&s.finale, 2, "", tot - win - res, C_ALTRO);
		gtk_widget_show(s.r_barra);
		gtk_widget_queue_draw(s.r_barra);
		g_free(w); g_free(r); g_free(tw); g_free(tr);
	}
	if (json) json_node_unref(json);
	aggiorna_pulsanti();
}

static void prepara_riepilogo(void) {
	s.piano_ok = FALSE;
	svuota(s.r_passi);
	gtk_widget_show(s.r_attesa);
	gtk_widget_hide(s.r_motivo);
	gtk_widget_hide(s.r_barra);
	gboolean tutto = !strcmp(s.modo, "tutto");
	gtk_widget_set_visible(s.r_cancella, tutto);
	gtk_widget_set_visible(s.r_capito, tutto);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s.r_capito), FALSE);
	if (tutto) {
		char *g = gb(numero(s.disco, "byte"));
		const char *modello = testo_di(s.disco, "modello");
		char *disco = *modello ? g_strdup_printf(_("il disco %s (%s)"), modello, g) : g_strdup_printf(_("il disco da %s"), g);
		char *t = s.windows
			? g_strdup_printf(_("Verrà cancellato tutto %s: %s e tutti i file che ci sono sopra."), disco, testo_di(s.windows, "nome"))
			: g_strdup_printf(_("Verrà cancellato tutto %s, con tutto quello che c'è sopra."), disco);
		g_free(disco);
		gtk_label_set_text(GTK_LABEL(s.r_cancella), t);
		g_free(t); g_free(g);
	}
	chiedi("piano", pianificato);
}

/* ---------- avanzamento e fine ---------- */

static void fine(void) {
	s.scrivendo = FALSE;
	s.finito = TRUE;
	gtk_label_set_text(GTK_LABEL(s.f_titolo), s.riuscito ? _("Installazione finita") : _("L'installazione non è riuscita"));
	char *t;
	if (s.riuscito) t = g_strdup_printf(_("%s\nQuando riaccendi il computer, Resurgo parte dal disco."),
		s.ultimo_errore ? s.ultimo_errore : _("Togli la chiavetta e riavvia."));
	else t = g_strdup_printf(_("%s\n\nI dettagli sono in %s."),
		s.ultimo_errore ? s.ultimo_errore : _("Il motore si è fermato senza dire perché. Lo stato del disco non è noto."), REGISTRO);
	gtk_label_set_text(GTK_LABEL(s.f_testo), t);
	g_free(t);
	entra("fine");
}

static void finito_processo(GObject *o, GAsyncResult *r, gpointer d) {
	(void)d;
	gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
	s.riuscito = ok && s.riuscito;
	g_object_unref(o);
	fine();
}

static void riga_letta(GObject *o, GAsyncResult *r, gpointer d) {
	GSubprocess *p = d;
	char *riga = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(o), r, NULL, NULL);
	if (!riga) {
		g_object_unref(o);
		g_subprocess_wait_check_async(p, NULL, finito_processo, NULL);
		return;
	}
	FILE *f = fopen(REGISTRO, "a");
	if (f) { fprintf(f, "%s\n", riga); fclose(f); }
	int a, b, n = 0;
	if (sscanf(riga, "PASSO %d %d %n", &a, &b, &n) == 2 && n) {
		char *t = g_strdup_printf(_("Passo %d di %d: %s"), a, b, riga + n);
		gtk_label_set_text(GTK_LABEL(s.a_passo), t);
		g_free(t);
	} else if (sscanf(riga, "PERCENTO %d", &a) == 1) {
		gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(s.a_barra), CLAMP(a, 0, 100) / 100.0);
		char *t = g_strdup_printf("%d%%", CLAMP(a, 0, 100));
		gtk_progress_bar_set_text(GTK_PROGRESS_BAR(s.a_barra), t);
		g_free(t);
	} else if (g_str_has_prefix(riga, "FATTO ")) {
		s.riuscito = TRUE;
		g_free(s.ultimo_errore); s.ultimo_errore = g_strdup(riga + 6);
	} else if (g_str_has_prefix(riga, "ERRORE ")) {
		s.riuscito = FALSE;
		g_free(s.ultimo_errore); s.ultimo_errore = g_strdup(riga + 7);
	}
	g_free(riga);
	g_data_input_stream_read_line_async(G_DATA_INPUT_STREAM(o), G_PRIORITY_DEFAULT, NULL, riga_letta, p);
}

static void installa(void) {
	GPtrArray *a = comando("installa");
	GError *e = NULL;
	remove(REGISTRO);
	GSubprocess *p = g_subprocess_newv((const char *const *)a->pdata,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE, &e);
	g_ptr_array_free(a, TRUE);
	s.riuscito = FALSE;
	if (!p) {
		s.ultimo_errore = g_strdup_printf(_("Non riesco a far partire l'installazione (%s). Il disco non è stato toccato."), e->message);
		g_error_free(e);
		fine();
		return;
	}
	s.scrivendo = TRUE;
	entra("avanzamento");
	GDataInputStream *in = g_data_input_stream_new(g_subprocess_get_stdout_pipe(p));
	g_data_input_stream_read_line_async(in, G_PRIORITY_DEFAULT, NULL, riga_letta, p);
}

/* ---------- navigazione ---------- */

static void entra(const char *nome) {
	const char *da = gtk_stack_get_visible_child_name(GTK_STACK(s.pile));
	/* ogni pagina si prepara quando ci si arriva dalla precedente */
	if (!strcmp(nome, "spazio") && da && !strcmp(da, "come")) prepara_spazio();
	if (!strcmp(nome, "documenti")) prepara_documenti();
	if (!strcmp(nome, "riepilogo")) prepara_riepilogo();
	gtk_stack_set_visible_child_name(GTK_STACK(s.pile), nome);
	aggiorna_pulsanti();
	/* la tastiera parte dal posto giusto */
	GtkWidget *fuoco = s.avanti;
	if (!strcmp(nome, "dove")) {
		GtkListBoxRow *r = gtk_list_box_get_selected_row(GTK_LIST_BOX(s.dischi));
		if (r) fuoco = GTK_WIDGET(r);
	}
	if (!strcmp(nome, "spazio")) fuoco = s.cursore;
	if (!strcmp(nome, "documenti")) fuoco = s.copia;
	if (!strcmp(nome, "riepilogo") && !strcmp(s.modo, "tutto")) fuoco = s.r_capito;
	if (gtk_widget_get_visible(fuoco) && gtk_widget_get_sensitive(fuoco)) gtk_widget_grab_focus(fuoco);
}

static void premuto_avanti(GtkButton *b, gpointer d) {
	(void)b; (void)d;
	const char *ora = gtk_stack_get_visible_child_name(GTK_STACK(s.pile));
	if (!strcmp(ora, "riepilogo")) { installa(); return; }
	if (!strcmp(ora, "fine")) {
		if (s.riuscito && !g_getenv("RESURGO_MOTORE")) {
			char *argv[] = {"doas", "-n", "/sbin/reboot", NULL};
			g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
		}
		gtk_main_quit();
		return;
	}
	sposta(+1);
}

static void lingua_cambiata(GtkComboBox *t, gpointer d) {
	(void)d;
	int k = gtk_combo_box_get_active(t);
	if (k < 0 || s.scrivendo || s.finito) return;
	lingua_scrivi(k);
	lingua_riparti(k, s.argv);
}

static void premuto_indietro(GtkButton *b, gpointer d) { (void)b; (void)d; sposta(-1); }

/* mentre scrive sul disco la finestra non si chiude */
static gboolean chiusura(GtkWidget *w, GdkEvent *e, gpointer d) { (void)w; (void)e; (void)d; return s.scrivendo; }

static void capito(GtkToggleButton *b, gpointer d) { (void)b; (void)d; aggiorna_pulsanti(); }

/* ---------- la finestra ---------- */

static void costruisci(void) {
	GtkWidget *b, *x;

	b = pagina("attesa", _("Installa Resurgo"), NULL);
	x = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	s.attesa_giro = gtk_spinner_new();
	gtk_spinner_start(GTK_SPINNER(s.attesa_giro));
	s.attesa_testo = etichetta(_("Guardo i dischi di questo computer…"), NULL);
	gtk_box_pack_start(GTK_BOX(x), s.attesa_giro, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(x), s.attesa_testo, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(b), x, FALSE, FALSE, 0);

	b = pagina("dove", _("Dove installo Resurgo?"), _("Scegli il disco. Nella prossima pagina decidi se tenere quello che c'è sopra."));
	s.dischi = gtk_list_box_new();
	gtk_style_context_add_class(gtk_widget_get_style_context(s.dischi), "frame");
	g_signal_connect(s.dischi, "row-selected", G_CALLBACK(disco_scelto), NULL);
	gtk_box_pack_start(GTK_BOX(b), s.dischi, FALSE, FALSE, 0);
	s.dove_nota = etichetta("", "nota");
	gtk_box_pack_start(GTK_BOX(b), s.dove_nota, FALSE, FALSE, 0);

	b = pagina("come", _("Come lo installo?"), NULL);
	s.r_accanto = scelta(b, NULL, _("Accanto a Windows"), "accanto", &s.d_accanto);
	s.perche_accanto = etichetta("", "pericolo");
	gtk_widget_set_margin_start(s.perche_accanto, 26);
	gtk_widget_set_margin_bottom(s.perche_accanto, 8);
	gtk_box_pack_start(GTK_BOX(b), s.perche_accanto, FALSE, FALSE, 0);
	s.r_libero = scelta(b, s.r_accanto, _("Nello spazio libero"), "libero", &s.d_libero);
	s.r_tutto = scelta(b, s.r_accanto, _("Usa tutto il disco (cancella tutto)"), "tutto", &s.d_tutto);

	b = pagina("spazio", _("Quanto spazio do a Resurgo?"), _("Sposta il cursore: con la tastiera, frecce a destra e a sinistra."));
	gtk_box_pack_start(GTK_BOX(b), etichetta(_("Adesso"), "nota"), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), nuova_barra(&s.adesso), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), etichetta(_("Dopo"), "nota"), FALSE, FALSE, 0);
	s.barra_dopo = nuova_barra(&s.dopo);
	gtk_box_pack_start(GTK_BOX(b), s.barra_dopo, FALSE, FALSE, 0);
	s.cursore = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, MINIMO_GB, MINIMO_GB + 1, 1);
	gtk_scale_set_draw_value(GTK_SCALE(s.cursore), FALSE);
	gtk_range_set_increments(GTK_RANGE(s.cursore), 1, 5);
	g_signal_connect(s.cursore, "value-changed", G_CALLBACK(spazio_cambiato), NULL);
	gtk_box_pack_start(GTK_BOX(b), s.cursore, FALSE, FALSE, 0);
	s.n_windows = etichetta("", "sottotitolo");
	s.n_resurgo = etichetta("", "sottotitolo");
	s.n_limiti = etichetta("", "nota");
	gtk_box_pack_start(GTK_BOX(b), s.n_windows, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), s.n_resurgo, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), s.n_limiti, FALSE, FALSE, 0);

	b = pagina("documenti", _("Copio i documenti di Windows?"),
		_("Copio Desktop, Documenti, Immagini, Musica, Video e Download di ogni utente. In Resurgo li trovi nella cartella Da Windows."));
	s.copia = gtk_check_button_new_with_mnemonic(_("_Copia i documenti di Windows"));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s.copia), TRUE);
	gtk_box_pack_start(GTK_BOX(b), s.copia, FALSE, FALSE, 0);
	s.d_utenti = etichetta("", NULL);
	gtk_widget_set_margin_start(s.d_utenti, 26);
	gtk_box_pack_start(GTK_BOX(b), s.d_utenti, FALSE, FALSE, 0);
	s.d_dove = etichetta("", "nota");
	gtk_box_pack_start(GTK_BOX(b), s.d_dove, FALSE, FALSE, 0);

	b = pagina("riepilogo", _("Ecco cosa faccio"), NULL);
	s.r_attesa = etichetta(_("Preparo il piano…"), "nota");
	gtk_box_pack_start(GTK_BOX(b), s.r_attesa, FALSE, FALSE, 0);
	s.r_passi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_box_pack_start(GTK_BOX(b), s.r_passi, FALSE, FALSE, 0);
	s.r_barra = nuova_barra(&s.finale);
	gtk_box_pack_start(GTK_BOX(b), s.r_barra, FALSE, FALSE, 0);
	s.r_motivo = etichetta("", "pericolo");
	gtk_box_pack_start(GTK_BOX(b), s.r_motivo, FALSE, FALSE, 0);
	s.r_cancella = etichetta("", "pericolo");
	gtk_box_pack_start(GTK_BOX(b), s.r_cancella, FALSE, FALSE, 0);
	s.r_capito = gtk_check_button_new_with_mnemonic(_("_Ho capito che il disco verrà cancellato"));
	g_signal_connect(s.r_capito, "toggled", G_CALLBACK(capito), NULL);
	gtk_box_pack_start(GTK_BOX(b), s.r_capito, FALSE, FALSE, 0);

	b = pagina("avanzamento", _("Installo Resurgo"), _("Non spegnere il computer e non togliere la chiavetta. Ci vuole qualche minuto."));
	s.a_passo = etichetta(_("Comincio…"), NULL);
	s.a_barra = gtk_progress_bar_new();
	gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(s.a_barra), TRUE);
	gtk_progress_bar_set_text(GTK_PROGRESS_BAR(s.a_barra), "0%");
	gtk_box_pack_start(GTK_BOX(b), s.a_passo, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), s.a_barra, FALSE, FALSE, 0);

	b = pagina("fine", "", NULL);
	GList *figli = gtk_container_get_children(GTK_CONTAINER(b));
	s.f_titolo = figli->data;
	g_list_free(figli);
	s.f_testo = etichetta("", NULL);
	gtk_label_set_selectable(GTK_LABEL(s.f_testo), TRUE);
	gtk_box_pack_start(GTK_BOX(b), s.f_testo, FALSE, FALSE, 0);
}

int main(int argc, char **argv) {
	s.argv = argv;
	lingua_inizia();
	gtk_init(&argc, &argv);
	s.finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(s.finestra), _("Installa Resurgo"));
	gtk_window_set_icon_name(GTK_WINDOW(s.finestra), "drive-harddisk");
	/* sta in uno schermo da netbook (1024x600, col pannello): le pagine lunghe scorrono */
	int larga = 760, alta = 520;
	GdkMonitor *schermo = gdk_display_get_primary_monitor(gdk_display_get_default());
	if (!schermo) schermo = gdk_display_get_monitor(gdk_display_get_default(), 0);
	if (schermo) {
		GdkRectangle r;
		gdk_monitor_get_workarea(schermo, &r);
		larga = MIN(larga, r.width - 32);
		alta = MIN(alta, r.height - 48);
	}
	gtk_window_set_default_size(GTK_WINDOW(s.finestra), larga, alta);
	g_signal_connect(s.finestra, "delete-event", G_CALLBACK(chiusura), NULL);
	g_signal_connect(s.finestra, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *tutto = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	s.pile = gtk_stack_new();
	gtk_box_pack_start(GTK_BOX(tutto), s.pile, TRUE, TRUE, 0);
	costruisci();

	GtkWidget *sotto = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(sotto), 12);
	s.segno = etichetta("", "nota");
	s.indietro = gtk_button_new_with_mnemonic(_("In_dietro"));
	s.avanti = gtk_button_new_with_mnemonic(_("_Avanti"));
	gtk_style_context_add_class(gtk_widget_get_style_context(s.avanti), "suggested-action");
	g_signal_connect(s.indietro, "clicked", G_CALLBACK(premuto_indietro), NULL);
	g_signal_connect(s.avanti, "clicked", G_CALLBACK(premuto_avanti), NULL);
	s.lingua = lingua_tendina(G_CALLBACK(lingua_cambiata), NULL);
	gtk_widget_set_valign(s.lingua, GTK_ALIGN_CENTER);
	gtk_box_pack_start(GTK_BOX(sotto), s.lingua, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(sotto), s.segno, TRUE, TRUE, 0);
	gtk_box_pack_end(GTK_BOX(sotto), s.avanti, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(sotto), s.indietro, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(tutto), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(tutto), sotto, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(s.finestra), tutto);

	gtk_widget_show_all(s.finestra);
	gtk_stack_set_visible_child_name(GTK_STACK(s.pile), "attesa");
	aggiorna_pulsanti();
	chiedi("elenca", elencati);
	gtk_main();
	return 0;
}
