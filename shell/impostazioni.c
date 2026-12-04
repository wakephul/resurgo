/*
 * resurgo-impostazioni: prima versione, solo da leggere.
 * pagine: questo computer (versione, ora, regolazioni di mantice), aspetto, rete, privacy, aggiornamenti, schermo,
 * altri computer (condividere resurgo in rete per installarlo), informazioni.
 * le cose da cambiare arriveranno pagina per pagina, ognuna con il suo controllo dei permessi.
 * la prima e' il wi-fi, nella pagina rete: parla con iwd sul bus di sistema (l'utente e' nel gruppo netdev).
 * aspetto: stile (windows o mac) e modo (completo o solo internet), si applicano subito (aspetto.h);
 *   sotto, per chi vede poco, testo piu' grande e contrasto alto (resurgo-aspetto).
 * questo computer: le regolazioni di mantice, area per area, con un interruttore per spegnerle (via doas).
 * bluetooth: i dispositivi vicini e quelli accoppiati, con bluetoothctl.
 * stampanti: quelle aggiunte con la pagina di prova, e cerca e aggiungi (resurgo-stampanti, via doas).
 * batteria e coperchio (solo sui portatili): cosa fa il coperchio chiuso e dopo quanto sospendere a batteria.
 * copia di sicurezza: le cartelle della casa su un disco esterno scelto, adesso o quando lo si collega (resurgo-copia).
 * password e blocco: la password che sblocca lo schermo (resurgo-password-utente, via doas) e quando bloccarlo.
 * programmi: quelli in piu' da installare (resurgo-programmi, via doas), con l'avanzamento nella pagina.
 *   resurgo-impostazioni programmi ID (da resurgo-apri) apre questa pagina e installa subito quel programma.
 */
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include "lingua.h"
#include "aspetto.h"

static char *leggi(const char *percorso) {
	char *testo = NULL;
	if (!g_file_get_contents(percorso, &testo, NULL, NULL)) return NULL;
	return g_strstrip(testo);
}

static char *esegui(const char *comando) {
	char *uscita = NULL;
	if (!g_spawn_command_line_sync(comando, &uscita, NULL, NULL, NULL)) return NULL;
	return uscita ? g_strstrip(uscita) : NULL;
}

/* una pagina: titolo, poi righe "voce: valore" in due colonne, poi testo libero */
static GtkWidget *nuova_pagina(const char *titolo, GtkWidget **griglia) {
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 20);
	GtkWidget *t = gtk_label_new(titolo);
	gtk_style_context_add_class(gtk_widget_get_style_context(t), "titolo");
	gtk_label_set_xalign(GTK_LABEL(t), 0);
	gtk_box_pack_start(GTK_BOX(scatola), t, FALSE, FALSE, 0);
	*griglia = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(*griglia), 8);
	gtk_grid_set_column_spacing(GTK_GRID(*griglia), 16);
	gtk_box_pack_start(GTK_BOX(scatola), *griglia, FALSE, FALSE, 0);
	GtkWidget *scorri = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scorri), scatola);
	g_object_set_data(G_OBJECT(scorri), "scatola", scatola);
	return scorri;
}

static void riga(GtkWidget *griglia, const char *voce, const char *valore) {
	int n = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(griglia), "righe"));
	GtkWidget *v = gtk_label_new(voce);
	gtk_style_context_add_class(gtk_widget_get_style_context(v), "nota");
	gtk_label_set_xalign(GTK_LABEL(v), 0);
	gtk_label_set_yalign(GTK_LABEL(v), 0);
	GtkWidget *d = gtk_label_new(valore && *valore ? valore : _("non disponibile"));
	gtk_label_set_xalign(GTK_LABEL(d), 0);
	gtk_label_set_line_wrap(GTK_LABEL(d), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(d), 52);
	gtk_label_set_selectable(GTK_LABEL(d), TRUE);
	gtk_grid_attach(GTK_GRID(griglia), v, 0, n, 1, 1);
	gtk_grid_attach(GTK_GRID(griglia), d, 1, n, 1, 1);
	g_object_set_data(G_OBJECT(griglia), "righe", GINT_TO_POINTER(n + 1));
}

static void testo(GtkWidget *pagina, const char *contenuto) {
	GtkWidget *l = gtk_label_new(contenuto);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 70);
	gtk_label_set_selectable(GTK_LABEL(l), TRUE);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(pagina), "scatola")), l, FALSE, FALSE, 0);
}

#define FATTO "/var/lib/mantice/fatto"
#define DISATTIVATI "/var/lib/mantice/disattivati"

static const struct { const char *area, *nome; } aree[] = {
	{"memoria", N_("Memoria")},
	{"processore", N_("Processore")},
	{"disco", N_("Disco")},
	{"grafica", N_("Grafica")},
	{"batteria", N_("Batteria")},
	{"ventole", N_("Ventole e temperatura")},
};

static gboolean disattivata(const char *area) {
	char *elenco = NULL;
	gboolean si = FALSE;
	if (g_file_get_contents(DISATTIVATI, &elenco, NULL, NULL)) {
		char **righe = g_strsplit(elenco, "\n", -1);
		for (int k = 0; righe[k]; k++) if (!strcmp(g_strstrip(righe[k]), area)) si = TRUE;
		g_strfreev(righe);
		g_free(elenco);
	}
	return si;
}

static GtkWidget *avviso_mantice;

/* il file e' di root: si passa da doas, con una regola per ogni comando esatto (shell/doas-resurgo.conf) */
static gboolean regolazione(GtkSwitch *interruttore, gboolean acceso, gpointer area) {
	char *argv[] = {"doas", "-n", "/usr/bin/mantice", acceso ? "riattiva" : "disattiva", area, NULL};
	int stato = 0;
	gboolean partito = g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL
		| G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, &stato, NULL);
	if (!partito || !g_spawn_check_wait_status(stato, NULL)) {
		gtk_label_set_text(GTK_LABEL(avviso_mantice), _("Non sono riuscito a salvare la scelta: resta com'era."));
		gtk_widget_show(avviso_mantice);
		return TRUE; /* l'interruttore resta com'era */
	}
	gtk_widget_hide(avviso_mantice);
	gtk_switch_set_state(interruttore, acceso);
	return TRUE;
}

/* la versione, poi cosa ha regolato mantice, area per area: ogni regolazione si spegne dal prossimo avvio */
static GtkWidget *computer(void) {
	GtkWidget *g, *p = nuova_pagina(_("Questo computer"), &g);
	char *versione = leggi("/etc/resurgo-versione");
	char *v = g_strdup_printf("Resurgo %s", versione ? versione : "?");
	riga(g, _("Sistema"), v);
	g_free(v); g_free(versione);
	/* l'ora la prende da internet resurgo-ora (ntpd): su un pc con la pila scarica finche' non la prende e' indietro */
	char *ora = leggi("/run/resurgo-ora");
	riga(g, _("Ora"), !ora ? NULL : !strcmp(ora, "presa") ? _("giusta, presa da internet")
		: !strcmp(ora, "persa") ? _("presa da internet, ora il computer non è collegato")
		: _("non ancora presa da internet: finché il computer non si collega, data e ora possono essere indietro"));
	g_free(ora);
	/* la fascia la scrive mantice all'avvio; la usera' anche la pagina dei programmi */
	char *fascia = leggi("/run/mantice/fascia");
	const char *adatto = NULL;
	if (fascia) {
		if (strstr(fascia, "fascia=leggero")) adatto = _("Questo computer è adatto ai programmi leggeri.");
		else if (strstr(fascia, "fascia=normale")) adatto = _("Questo computer è adatto ai programmi normali.");
		else if (strstr(fascia, "fascia=completo")) adatto = _("Questo computer è adatto ai programmi completi.");
	}
	if (adatto) testo(p, adatto);
	g_free(fascia);
	testo(p, _("Resurgo ha guardato questo computer e l'ha regolato. Se una regolazione non ti va, "
		"spegnila: vale dal prossimo avvio."));

	char *fatto = NULL;
	g_file_get_contents(FATTO, &fatto, NULL, NULL);
	char **righe = g_strsplit(fatto ? fatto : "", "\n", -1);
	GtkWidget *elenco = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(elenco), GTK_SELECTION_NONE);
	for (guint k = 0; k < G_N_ELEMENTS(aree); k++) {
		/* le righe del rapporto di questa area */
		GString *dettagli = g_string_new("");
		for (int j = 0; righe[j]; j++) {
			char **parti = g_strsplit(righe[j], "\t", 2);
			if (parti[0] && parti[1] && !strcmp(parti[0], aree[k].area))
				g_string_append_printf(dettagli, "%s%s", dettagli->len ? "\n" : "", parti[1]);
			g_strfreev(parti);
		}
		GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
		gtk_container_set_border_width(GTK_CONTAINER(r), 6);
		GtkWidget *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
		GtkWidget *nome = gtk_label_new(_(aree[k].nome));
		gtk_label_set_xalign(GTK_LABEL(nome), 0);
		GtkWidget *cosa = gtk_label_new(dettagli->len ? dettagli->str : _("niente da regolare su questo computer"));
		gtk_style_context_add_class(gtk_widget_get_style_context(cosa), "nota");
		gtk_label_set_xalign(GTK_LABEL(cosa), 0);
		gtk_label_set_line_wrap(GTK_LABEL(cosa), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(cosa), 52);
		gtk_box_pack_start(GTK_BOX(testi), nome, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(testi), cosa, FALSE, FALSE, 0);
		GtkWidget *interruttore = gtk_switch_new();
		gtk_switch_set_active(GTK_SWITCH(interruttore), !disattivata(aree[k].area));
		gtk_widget_set_valign(interruttore, GTK_ALIGN_CENTER);
		g_signal_connect(interruttore, "state-set", G_CALLBACK(regolazione), (gpointer)aree[k].area);
		gtk_box_pack_start(GTK_BOX(r), testi, TRUE, TRUE, 0);
		gtk_box_pack_end(GTK_BOX(r), interruttore, FALSE, FALSE, 0);
		gtk_list_box_insert(GTK_LIST_BOX(elenco), r, -1);
		g_string_free(dettagli, TRUE);
	}
	g_strfreev(righe);
	g_free(fatto);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	gtk_box_pack_start(GTK_BOX(scatola), elenco, FALSE, FALSE, 0);
	avviso_mantice = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(avviso_mantice), 0);
	gtk_style_context_add_class(gtk_widget_get_style_context(avviso_mantice), "pericolo");
	gtk_widget_set_no_show_all(avviso_mantice, TRUE);
	gtk_box_pack_start(GTK_BOX(scatola), avviso_mantice, FALSE, FALSE, 0);
	return p;
}

/* lo sfondo, scuro o chiaro: lo scrive e lo mette resurgo-sfondo */
static void sfondo_cambiato(GtkToggleButton *b, gpointer nome) {
	if (!gtk_toggle_button_get_active(b)) return;
	char *argv[] = {"resurgo-sfondo", nome, NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static GtkWidget *sfondo(void) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "sfondo", NULL), *scelto = leggi(f);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_size_request(scatola, 480, -1);
	gtk_widget_set_halign(scatola, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Sfondo")), FALSE, FALSE, 8);
	GtkWidget *scuro = aspetto_scelta(NULL, _("Scuro"), _("Pieghe grigio azzurre su fondo scuro"), 0);
	GtkWidget *chiaro = aspetto_scelta(scuro, _("Chiaro"), _("Le stesse pieghe su fondo chiaro"), 0);
	/* la scelta di aspetto.h applica l'aspetto: qui serve solo lo sfondo */
	g_signal_handlers_disconnect_by_func(scuro, aspetto_cambiata, NULL);
	g_signal_handlers_disconnect_by_func(chiaro, aspetto_cambiata, NULL);
	if (scelto && g_str_has_prefix(scelto, "chiaro")) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chiaro), TRUE);
	g_signal_connect(scuro, "toggled", G_CALLBACK(sfondo_cambiato), "scuro");
	g_signal_connect(chiaro, "toggled", G_CALLBACK(sfondo_cambiato), "chiaro");
	gtk_box_pack_start(GTK_BOX(scatola), scuro, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), chiaro, FALSE, FALSE, 0);
	g_free(f); g_free(scelto);
	return scatola;
}

/* testo e contrasto: righe "testo=..." e "contrasto=..." nello stesso file, le scrive e applica resurgo-aspetto */
static void vista_cambiata(GtkToggleButton *b, gpointer riga) {
	if (!gtk_toggle_button_get_active(b)) return;
	char *argv[] = {"resurgo-aspetto", riga, g_object_get_data(G_OBJECT(b), "valore"), NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

/* una fila di scelte come quelle dell'aspetto; la prima e' quella di partenza */
static GtkWidget *vista_fila(const char *riga, const char *scelto, const char *const *scelte, GCallback cambiata) {
	GtkWidget *fila = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *prima = NULL;
	gtk_box_set_homogeneous(GTK_BOX(fila), TRUE);
	for (int k = 0; scelte[k]; k += 3) {
		GtkWidget *b = aspetto_scelta(prima, _(scelte[k + 1]), _(scelte[k + 2]), 0);
		g_signal_handlers_disconnect_by_func(b, aspetto_cambiata, NULL);
		g_object_set_data(G_OBJECT(b), "valore", (gpointer)scelte[k]);
		if (!prima) prima = b;
		if (scelto && !strcmp(scelto, scelte[k])) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), TRUE);
		g_signal_connect(b, "toggled", cambiata, (gpointer)riga);
		gtk_box_pack_start(GTK_BOX(fila), b, TRUE, TRUE, 0);
	}
	return fila;
}

/* per chi vede poco: testo piu' grande e contrasto alto */
static GtkWidget *vedere_meglio(void) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "aspetto", NULL), *t = leggi(f);
	char *scelto = NULL, **righe = g_strsplit(t ? t : "", "\n", -1);
	for (int k = 0; righe[k]; k++) if (g_str_has_prefix(righe[k], "testo=")) { g_free(scelto); scelto = g_strdup(righe[k] + 6); }
	g_strfreev(righe);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_size_request(scatola, 480, -1);
	gtk_widget_set_halign(scatola, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Testo")), FALSE, FALSE, 8);
	static const char *const testi[] = {"normale", N_("Normale"), N_("La grandezza di sempre"),
		"grande", N_("Grande"), N_("Un quarto più grande"), "molto-grande", N_("Molto grande"), N_("Una volta e mezzo"), NULL};
	gtk_box_pack_start(GTK_BOX(scatola), vista_fila("testo", scelto, testi, G_CALLBACK(vista_cambiata)), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Contrasto")), FALSE, FALSE, 8);
	static const char *const contrasti[] = {"no", N_("Normale"), N_("Grigi chiari e linee sottili"),
		"si", N_("Contrasto alto"), N_("Testo nero, bordi scuri, finestra attiva in rosso"), NULL};
	gtk_box_pack_start(GTK_BOX(scatola), vista_fila("contrasto", t && strstr(t, "contrasto=si") ? "si" : "no", contrasti, G_CALLBACK(vista_cambiata)), FALSE, FALSE, 0);
	GtkWidget *n = gtk_label_new(_("Il testo cambia subito, nel terminale dalle prossime finestre. "
		"Il contrasto cambia subito nella barra e nei bordi delle finestre, dentro le finestre vale dalle prossime finestre."));
	gtk_style_context_add_class(gtk_widget_get_style_context(n), "nota");
	gtk_label_set_xalign(GTK_LABEL(n), 0);
	gtk_label_set_line_wrap(GTK_LABEL(n), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(n), 60);
	gtk_box_pack_start(GTK_BOX(scatola), n, FALSE, FALSE, 0);
	g_free(f); g_free(t); g_free(scelto);
	return scatola;
}

/* la lingua: si scrive subito, vale dal prossimo avvio (lo dice nella lingua scelta, vedi lingua.h) */
static void lingua_cambiata(GtkComboBox *t, GtkWidget *nota) {
	int k = gtk_combo_box_get_active(t);
	if (k < 0) return;
	lingua_scrivi(k);
	gtk_label_set_text(GTK_LABEL(nota), lingue[k].quando);
	gtk_widget_show(nota);
}

static GtkWidget *lingua(void) {
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Lingua")), FALSE, FALSE, 0);
	GtkWidget *nota = gtk_label_new("");
	gtk_style_context_add_class(gtk_widget_get_style_context(nota), "nota");
	gtk_label_set_xalign(GTK_LABEL(nota), 0);
	gtk_widget_set_no_show_all(nota, TRUE);
	GtkWidget *t = lingua_tendina(G_CALLBACK(lingua_cambiata), nota);
	gtk_widget_set_halign(t, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(scatola), t, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), nota, FALSE, FALSE, 0);
	gtk_widget_set_margin_bottom(scatola, 8);
	return scatola;
}

/* la lingua, poi stile e modo come nel benvenuto: qui ogni clic si applica subito */
static GtkWidget *aspetto(void) {
	GtkWidget *g, *p = nuova_pagina(_("Aspetto"), &g);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), lingua(), FALSE, FALSE, 0);
	GtkWidget *d = aspetto_domande(TRUE);
	gtk_widget_set_size_request(d, 480, -1);
	gtk_widget_set_halign(d, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), d, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), sfondo(), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), vedere_meglio(), FALSE, FALSE, 0);
	return p;
}

/* ---- batteria e coperchio, solo sui portatili ----
 * le scelte in ~/.config/resurgo/energia: coperchio=sospendi|spegni|niente, letta da resurgo-sospendi quando acpid
 * vede il coperchio chiuso, e inattivo=minuti (0 mai), letta dal pannello, che sospende dopo quei minuti senza
 * usarlo a batteria. senza file: sospendi e 15 */
static char *energia_file(void) {
	return g_build_filename(g_get_user_config_dir(), "resurgo", "energia", NULL);
}

/* il valore di una riga "riga=valore" di ~/.config/resurgo/NOME, o NULL */
static char *valore_in(const char *nome, const char *riga) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", nome, NULL), *t = leggi(f), *valore = NULL;
	char *prefisso = g_strconcat(riga, "=", NULL);
	char **righe = g_strsplit(t ? t : "", "\n", -1);
	for (int k = 0; righe[k]; k++)
		if (g_str_has_prefix(righe[k], prefisso)) { g_free(valore); valore = g_strdup(righe[k] + strlen(prefisso)); }
	g_strfreev(righe);
	g_free(f); g_free(t); g_free(prefisso);
	return valore;
}
static char *energia_valore(const char *riga) { return valore_in("energia", riga); }

/* cambia una riga del file, le altre restano */
static void energia_scrivi(const char *riga, const char *valore) {
	char *f = energia_file(), *t = leggi(f), *prefisso = g_strconcat(riga, "=", NULL), *cartella = g_path_get_dirname(f);
	char **righe = g_strsplit(t ? t : "", "\n", -1);
	GString *nuovo = g_string_new("");
	for (int k = 0; righe[k]; k++)
		if (*righe[k] && !g_str_has_prefix(righe[k], prefisso)) g_string_append_printf(nuovo, "%s\n", righe[k]);
	g_string_append_printf(nuovo, "%s%s\n", prefisso, valore);
	g_mkdir_with_parents(cartella, 0755);
	g_file_set_contents(f, nuovo->str, -1, NULL);
	g_string_free(nuovo, TRUE);
	g_strfreev(righe);
	g_free(f); g_free(t); g_free(prefisso); g_free(cartella);
}

static void energia_cambiata(GtkToggleButton *b, gpointer riga) {
	if (gtk_toggle_button_get_active(b)) energia_scrivi(riga, g_object_get_data(G_OBJECT(b), "valore"));
}

/* un portatile: ha il coperchio, o una batteria del computer (non quella del mouse senza fili, scope Device) */
static gboolean portatile(void) {
	if (g_file_test("/proc/acpi/button/lid", G_FILE_TEST_IS_DIR)) return TRUE;
	GDir *d = g_dir_open("/sys/class/power_supply", 0, NULL);
	const char *nome;
	gboolean si = FALSE;
	while (d && !si && (nome = g_dir_read_name(d))) {
		char *p = g_strdup_printf("/sys/class/power_supply/%s/type", nome), *tipo = leggi(p);
		g_free(p);
		p = g_strdup_printf("/sys/class/power_supply/%s/scope", nome);
		char *scope = leggi(p);
		si = tipo && !strcmp(tipo, "Battery") && !(scope && !strcmp(scope, "Device"));
		g_free(p); g_free(tipo); g_free(scope);
	}
	if (d) g_dir_close(d);
	return si;
}

static GtkWidget *energia(void) {
	GtkWidget *g, *p = nuova_pagina(_("Batteria e coperchio"), &g);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_size_request(scatola, 480, -1);
	gtk_widget_set_halign(scatola, GTK_ALIGN_START);
	char *coperchio = energia_valore("coperchio"), *minuti = energia_valore("inattivo");
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Quando chiudi il coperchio")), FALSE, FALSE, 8);
	static const char *const coperchi[] = {"sospendi", N_("Sospendi"), N_("Riapri e sei dove eri"),
		"spegni", N_("Spegni"), N_("Si spegne del tutto"), "niente", N_("Non fare niente"), N_("Resta acceso"), NULL};
	gtk_box_pack_start(GTK_BOX(scatola), vista_fila("coperchio", coperchio, coperchi, G_CALLBACK(energia_cambiata)), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Se non lo usi, a batteria")), FALSE, FALSE, 8);
	static const char *const tempi[] = {"15", N_("Dopo 15 minuti"), N_("Si sospende da solo"),
		"30", N_("Dopo 30 minuti"), N_("Si sospende da solo"), "0", N_("Mai"), N_("Resta acceso finché c'è carica"), NULL};
	gtk_box_pack_start(GTK_BOX(scatola), vista_fila("inattivo", minuti, tempi, G_CALLBACK(energia_cambiata)), FALSE, FALSE, 0);
	char *stato = leggi("/sys/power/state");
	gboolean sa = stato && (strstr(stato, "mem") || strstr(stato, "freeze"));
	GtkWidget *n = gtk_label_new(sa ? _("Con uno schermo esterno collegato, chiudere il coperchio non fa niente. Mentre suona "
		"musica o un video non si sospende da solo, tranne con le cuffie bluetooth. Alcuni computer vecchi non si risvegliano bene: se succede, scegli "
		"Spegni o Non fare niente.")
		: _("Questo computer non sa sospendersi: Sospendi e i minuti non fanno niente, Spegni sì."));
	gtk_style_context_add_class(gtk_widget_get_style_context(n), "nota");
	gtk_label_set_xalign(GTK_LABEL(n), 0);
	gtk_label_set_line_wrap(GTK_LABEL(n), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(n), 60);
	gtk_box_pack_start(GTK_BOX(scatola), n, FALSE, FALSE, 8);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), scatola, FALSE, FALSE, 0);
	g_free(coperchio); g_free(minuti); g_free(stato);
	return p;
}

/* gli indirizzi delle interfacce collegate: si rifanno a ogni cambio del wi-fi */
static void indirizzi(GtkWidget *g) {
	GList *figli = gtk_container_get_children(GTK_CONTAINER(g));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	g_object_set_data(G_OBJECT(g), "righe", GINT_TO_POINTER(0));
	struct ifaddrs *ifa, *i;
	int trovate = 0;
	if (getifaddrs(&ifa) == 0) {
		for (i = ifa; i; i = i->ifa_next) {
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK)) continue;
			char indirizzo[INET_ADDRSTRLEN];
			inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, indirizzo, sizeof indirizzo);
			riga(g, i->ifa_name, indirizzo);
			trovate++;
		}
		freeifaddrs(ifa);
	}
	if (!trovate) riga(g, _("Collegamento"), _("nessuna rete collegata"));
	gtk_widget_show_all(g);
}

/* ---- wi-fi ----
 * iwd tiene le schede (Device, con Station quando e' acceso), le reti viste (Network) e quelle salvate.
 * per collegarsi si chiama Network.Connect; se serve la password iwd la chiede all'agente registrato qui
 * (RequestPassphrase), che apre la finestra. cosi' funziona anche quando una password salvata non va piu'. */
#define IWD "net.connman.iwd"
#define AGENTE "/resurgo/agente"
static GtkWidget *finestra, *griglia_rete, *wifi_stato, *wifi_avviso, *wifi_elenco, *wifi_cerca, *wifi_scollega, *wifi_accendi;
static GDBusConnection *bus;
static char *iwd_proprietario, *stazione, *da_accendere, *interfaccia_da_accendere;
static GtkWidget *finestra_password;
/* la rete cliccata: iwd puo' chiedere la password solo per questa, non per una rete qualsiasi */
static char *rete_scelta;
static guint rinfresco;
/* aperte da "resurgo-impostazioni rete" (il pannello): la tastiera parte dalla prima rete, una volta sola */
static gboolean fuoco_alle_reti;

static void avviso(const char *t) {
	gtk_label_set_text(GTK_LABEL(wifi_avviso), t ? t : "");
	gtk_widget_set_visible(wifi_avviso, t != NULL);
}

static GVariant *chiama(const char *percorso, const char *interfaccia, const char *metodo, GVariant *argomenti, const char *tipo) {
	return g_dbus_connection_call_sync(bus, IWD, percorso, interfaccia, metodo, argomenti,
		tipo ? G_VARIANT_TYPE(tipo) : NULL, G_DBUS_CALL_FLAGS_NONE, 5000, NULL, NULL);
}

/* il nome di una rete lo sceglie chi la trasmette: utf-8 valido, senza a capo, caratteri di controllo
 * o di direzione del testo (che girerebbero la frase della password), al massimo 32 caratteri */
static char *pulito(const char *nome) {
	char *valido = g_utf8_make_valid(nome, -1);
	GString *s = g_string_new(NULL);
	for (const char *c = valido; *c && g_utf8_strlen(s->str, -1) < 32; c = g_utf8_next_char(c)) {
		gunichar u = g_utf8_get_char(c);
		if (g_unichar_iscntrl(u) || g_unichar_type(u) == G_UNICODE_FORMAT) continue;
		g_string_append_unichar(s, u);
	}
	g_free(valido);
	return g_string_free(s, FALSE);
}

static char *proprieta_testo(GVariant *proprieta, const char *nome) {
	const char *v = NULL;
	return proprieta && g_variant_lookup(proprieta, nome, "&s", &v) ? g_strdup(v) : NULL;
}

static gboolean proprieta_vero(GVariant *proprieta, const char *nome) {
	gboolean v = FALSE;
	return proprieta && g_variant_lookup(proprieta, nome, "b", &v) && v;
}

static char *nome_rete(const char *percorso) {
	GVariant *r = chiama(percorso, "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", IWD ".Network", "Name"), "(v)");
	if (!r) return g_strdup(_("senza nome"));
	GVariant *v;
	g_variant_get(r, "(v)", &v);
	char *nome = g_variant_is_of_type(v, G_VARIANT_TYPE_STRING) ? pulito(g_variant_get_string(v, NULL)) : g_strdup(_("senza nome"));
	g_variant_unref(v);
	g_variant_unref(r);
	return nome;
}

/* -6000 e' -60 dBm */
static const char *segnale(gint16 s) {
	return s > -6000 ? _("segnale forte") : s > -7500 ? _("segnale buono") : _("segnale debole");
}

static void wifi_aggiorna(void);

static gboolean rinfresca(gpointer dati) {
	(void)dati;
	rinfresco = 0;
	wifi_aggiorna();
	return G_SOURCE_REMOVE;
}

static void piu_tardi(void) {
	if (!rinfresco) rinfresco = g_timeout_add(300, rinfresca, NULL);
}

static void fatto(GObject *o, GAsyncResult *risultato, gpointer messaggio) {
	GError *errore = NULL;
	GVariant *r = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), risultato, &errore);
	if (r) g_variant_unref(r);
	if (errore) {
		char *nome = g_dbus_error_get_remote_error(errore);
		/* annullato da chi chiudeva la finestra della password, o una ricerca gia' in corso: niente da dire */
		gboolean muto = nome && (g_str_has_suffix(nome, ".Aborted") || g_str_has_suffix(nome, ".Canceled")
			|| g_str_has_suffix(nome, ".Busy") || g_str_has_suffix(nome, ".InProgress"));
		if (!muto && messaggio) avviso(messaggio);
		g_free(nome);
		g_error_free(errore);
	}
	piu_tardi();
}

static void manda(const char *percorso, const char *interfaccia, const char *metodo, GVariant *argomenti, const char *messaggio) {
	/* connect aspetta anche la password e l'associazione: niente scadenza corta */
	g_dbus_connection_call(bus, IWD, percorso, interfaccia, metodo, argomenti, NULL, G_DBUS_CALL_FLAGS_NONE,
		G_MAXINT, NULL, fatto, (gpointer)messaggio);
}

static void cerca(void) {
	if (stazione) manda(stazione, IWD ".Station", "Scan", NULL, NULL);
}

static void scollega(void) {
	avviso(NULL);
	if (stazione) manda(stazione, IWD ".Station", "Disconnect", NULL, NULL);
}

static void accendi(void) {
	avviso(NULL);
	if (da_accendere) manda(da_accendere, "org.freedesktop.DBus.Properties", "Set",
		g_variant_new("(ssv)", interfaccia_da_accendere, "Powered", g_variant_new_boolean(TRUE)),
		_("Non si accende: forse il Wi-Fi è spento con l'interruttore del computer o con un tasto Fn."));
}

static void scelta(GtkListBox *l, GtkListBoxRow *r, gpointer dati) {
	(void)l; (void)dati;
	const char *percorso = g_object_get_data(G_OBJECT(r), "rete"), *tipo = g_object_get_data(G_OBJECT(r), "tipo");
	if (!percorso || g_object_get_data(G_OBJECT(r), "collegata")) return;
	if (tipo && !strcmp(tipo, "8021x")) {
		avviso(_("Le reti aziendali (802.1X) per ora si configurano solo dal terminale, con iwctl."));
		return;
	}
	avviso(NULL);
	g_free(rete_scelta);
	rete_scelta = g_strdup(percorso);
	gtk_label_set_text(GTK_LABEL(wifi_stato), _("Mi sto collegando"));
	manda(percorso, IWD ".Network", "Connect", NULL,
		_("Il collegamento non è riuscito. Se la rete ha la password, controlla di averla scritta giusta."));
}

static void wifi_aggiorna(void) {
	indirizzi(griglia_rete);
	/* l'elenco si rifa' a ogni segnale di iwd: la rete che aveva la tastiera la riprende dopo */
	GtkWidget *a_fuoco = gtk_container_get_focus_child(GTK_CONTAINER(wifi_elenco));
	char *rete_a_fuoco = a_fuoco && gtk_widget_is_focus(a_fuoco) ? g_strdup(g_object_get_data(G_OBJECT(a_fuoco), "rete")) : NULL;
	GList *figli = gtk_container_get_children(GTK_CONTAINER(wifi_elenco));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	g_clear_pointer(&stazione, g_free);
	g_clear_pointer(&da_accendere, g_free);
	g_clear_pointer(&interfaccia_da_accendere, g_free);
	/* i pulsanti cambiano solo se serve: nascondere quello con la tastiera la perderebbe */
	gboolean mostra_cerca = FALSE, mostra_scollega = FALSE;

	GVariant *oggetti = iwd_proprietario ? chiama("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", NULL, "(a{oa{sa{sv}}})") : NULL;
	if (!oggetti) {
		gtk_label_set_text(GTK_LABEL(wifi_stato), _("Il servizio del Wi-Fi (iwd) non risponde."));
		g_free(rete_a_fuoco);
		for (GtkWidget **w = (GtkWidget *[]){wifi_cerca, wifi_scollega, wifi_accendi, wifi_elenco, NULL}; *w; w++)
			gtk_widget_set_visible(*w, FALSE);
		return;
	}
	/* la prima scheda in modo stazione (le altre possono fare da punto di accesso) */
	GHashTable *reti = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)g_variant_unref);
	GVariant *prop_stazione = NULL;
	char *adattatore_spento = NULL, *dispositivo_spento = NULL;
	gboolean schede = FALSE;
	GVariantIter *it;
	const char *percorso;
	GVariant *interfacce;
	g_variant_get(oggetti, "(a{oa{sa{sv}}})", &it);
	while (g_variant_iter_next(it, "{&o@a{sa{sv}}}", &percorso, &interfacce)) {
		GVariant *v;
		if ((v = g_variant_lookup_value(interfacce, IWD ".Station", NULL))) {
			if (!stazione) { stazione = g_strdup(percorso); prop_stazione = g_variant_ref(v); }
			g_variant_unref(v);
		}
		if ((v = g_variant_lookup_value(interfacce, IWD ".Device", NULL))) {
			char *modo = proprieta_testo(v, "Mode");
			if (!modo || !strcmp(modo, "station")) {
				schede = TRUE;
				if (!proprieta_vero(v, "Powered") && !dispositivo_spento) dispositivo_spento = g_strdup(percorso);
			}
			g_free(modo);
			g_variant_unref(v);
		}
		if ((v = g_variant_lookup_value(interfacce, IWD ".Adapter", NULL))) {
			if (!proprieta_vero(v, "Powered") && !adattatore_spento) adattatore_spento = g_strdup(percorso);
			g_variant_unref(v);
		}
		if ((v = g_variant_lookup_value(interfacce, IWD ".Network", NULL))) g_hash_table_insert(reti, g_strdup(percorso), v);
		g_variant_unref(interfacce);
	}
	g_variant_iter_free(it);
	g_variant_unref(oggetti);

	if (!stazione) {
		/* spenta: si riaccende la scheda, o prima l'adattatore se e' spento lui */
		if (adattatore_spento) { da_accendere = g_strdup(adattatore_spento); interfaccia_da_accendere = g_strdup(IWD ".Adapter"); }
		else if (dispositivo_spento) { da_accendere = g_strdup(dispositivo_spento); interfaccia_da_accendere = g_strdup(IWD ".Device"); }
		gtk_label_set_text(GTK_LABEL(wifi_stato), da_accendere ? _("Il Wi-Fi è spento.") :
			schede ? _("La scheda Wi-Fi non è pronta.") : _("Questo computer non ha una scheda Wi-Fi che Resurgo riconosce."));
		goto fine;
	}

	char *stato = proprieta_testo(prop_stazione, "State");
	const char *collegata = NULL;
	g_variant_lookup(prop_stazione, "ConnectedNetwork", "&o", &collegata);
	GVariant *rc = collegata ? g_hash_table_lookup(reti, collegata) : NULL;
	char *grezzo = rc ? proprieta_testo(rc, "Name") : NULL, *nome = grezzo ? pulito(grezzo) : NULL, *t;
	g_free(grezzo);
	if (stato && !strcmp(stato, "connected")) t = g_strdup_printf(_("Collegato a %s."), nome ? nome : _("una rete senza nome"));
	else if (stato && (!strcmp(stato, "connecting") || !strcmp(stato, "roaming"))) t = g_strdup_printf(_("Mi sto collegando a %s."), nome ? nome : _("una rete"));
	else t = g_strdup(_("Non collegato."));
	if (proprieta_vero(prop_stazione, "Scanning")) { char *u = g_strconcat(t, _(" Sto cercando le reti."), NULL); g_free(t); t = u; }
	gtk_label_set_text(GTK_LABEL(wifi_stato), t);
	mostra_scollega = stato && strcmp(stato, "disconnected");
	mostra_cerca = TRUE;
	g_free(t); g_free(nome); g_free(stato);

	/* le reti in ordine di iwd (prima le migliori), col segnale in centesimi di dBm */
	GVariant *ordinate = chiama(stazione, IWD ".Station", "GetOrderedNetworks", NULL, "(a(on))");
	if (ordinate) {
		GVariantIter *ir;
		gint16 forza;
		g_variant_get(ordinate, "(a(on))", &ir);
		while (g_variant_iter_next(ir, "(&on)", &percorso, &forza)) {
			GVariant *p = g_hash_table_lookup(reti, percorso);
			if (!p) continue;
			char *grezzo = proprieta_testo(p, "Name"), *n = grezzo ? pulito(grezzo) : NULL, *tipo = proprieta_testo(p, "Type");
			const char *salvata = NULL;
			gboolean questa = proprieta_vero(p, "Connected");
			g_variant_lookup(p, "KnownNetwork", "&o", &salvata);
			const char *come = questa ? _("collegata") : salvata ? _("salvata") : !tipo ? "" : !strcmp(tipo, "open") ? _("aperta, senza password")
				: !strcmp(tipo, "8021x") ? _("aziendale") : _("con password");
			char *nota = g_strdup_printf("%s%s%s", come, *come ? ", " : "", segnale(forza));
			GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
			gtk_container_set_border_width(GTK_CONTAINER(scatola), 6);
			GtkWidget *ln = gtk_label_new(n ? n : _("senza nome")), *lc = gtk_label_new(nota);
			gtk_label_set_xalign(GTK_LABEL(ln), 0);
			gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
			gtk_style_context_add_class(gtk_widget_get_style_context(lc), "nota");
			gtk_box_pack_start(GTK_BOX(scatola), ln, TRUE, TRUE, 0);
			gtk_box_pack_end(GTK_BOX(scatola), lc, FALSE, FALSE, 0);
			GtkWidget *r = gtk_list_box_row_new();
			gtk_container_add(GTK_CONTAINER(r), scatola);
			g_object_set_data_full(G_OBJECT(r), "rete", g_strdup(percorso), g_free);
			g_object_set_data_full(G_OBJECT(r), "tipo", tipo, g_free);
			if (questa) g_object_set_data(G_OBJECT(r), "collegata", GINT_TO_POINTER(1));
			gtk_list_box_insert(GTK_LIST_BOX(wifi_elenco), r, -1);
			gtk_widget_show_all(r);
			gtk_widget_show(wifi_elenco);
			if (rete_a_fuoco && !strcmp(rete_a_fuoco, percorso)) gtk_widget_grab_focus(r);
			g_free(n); g_free(grezzo); g_free(nota);
		}
		g_variant_iter_free(ir);
		g_variant_unref(ordinate);
		GtkListBoxRow *prima = gtk_list_box_get_row_at_index(GTK_LIST_BOX(wifi_elenco), 0);
		/* solo se si sta ancora guardando la pagina della rete */
		if (fuoco_alle_reti && prima && gtk_widget_get_mapped(wifi_stato)) { gtk_widget_grab_focus(GTK_WIDGET(prima)); fuoco_alle_reti = FALSE; }
	}
fine:
	gtk_widget_set_visible(wifi_cerca, mostra_cerca);
	gtk_widget_set_visible(wifi_scollega, mostra_scollega);
	gtk_widget_set_visible(wifi_accendi, da_accendere != NULL);
	gtk_widget_set_visible(wifi_elenco, gtk_list_box_get_row_at_index(GTK_LIST_BOX(wifi_elenco), 0) != NULL);
	g_free(rete_a_fuoco);
	if (prop_stazione) g_variant_unref(prop_stazione);
	g_free(adattatore_spento);
	g_free(dispositivo_spento);
	g_hash_table_unref(reti);
}

/* la finestra della password. NULL se annullata (anche da iwd, con Cancel) */
static char *chiedi_password(const char *nome) {
	GtkWidget *d = gtk_dialog_new_with_buttons(_("Password del Wi-Fi"), GTK_WINDOW(finestra),
		GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, _("Annulla"), GTK_RESPONSE_CANCEL, _("Collegati"), GTK_RESPONSE_OK, NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
	gtk_window_set_default_size(GTK_WINDOW(d), 380, -1);
	GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(d));
	gtk_container_set_border_width(GTK_CONTAINER(area), 16);
	gtk_box_set_spacing(GTK_BOX(area), 10);
	GtkWidget *l = gtk_label_new(_("Questa rete chiede la password:")), *n = gtk_label_new(nome), *e = gtk_entry_new(), *mostra = gtk_check_button_new_with_label(_("Mostra la password"));
	GtkWidget *corta = gtk_label_new(_("La password del Wi-Fi è lunga da 8 a 63 caratteri, senza lettere accentate."));
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_xalign(GTK_LABEL(n), 0);
	gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
	gtk_style_context_add_class(gtk_widget_get_style_context(n), "sottotitolo");
	gtk_label_set_xalign(GTK_LABEL(corta), 0);
	gtk_entry_set_visibility(GTK_ENTRY(e), FALSE);
	gtk_entry_set_input_purpose(GTK_ENTRY(e), GTK_INPUT_PURPOSE_PASSWORD);
	gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
	g_object_bind_property(mostra, "active", e, "visibility", G_BINDING_DEFAULT);
	gtk_box_pack_start(GTK_BOX(area), l, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(area), n, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(area), e, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(area), mostra, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(area), corta, FALSE, FALSE, 0);
	gtk_widget_show_all(area);
	gtk_widget_hide(corta);
	gtk_widget_grab_focus(e);
	finestra_password = d;
	char *password = NULL;
	while (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
		const char *p = gtk_entry_get_text(GTK_ENTRY(e));
		size_t n = strlen(p);
		/* come la vuole iwd: da 8 a 63 caratteri ascii stampabili */
		gboolean buona = n >= 8 && n <= 63;
		for (size_t k = 0; buona && k < n; k++) buona = p[k] >= 0x20 && p[k] <= 0x7e;
		if (buona) { password = g_strdup(p); break; }
		gtk_widget_show(corta);
	}
	finestra_password = NULL;
	gtk_widget_destroy(d);
	return password;
}

static void agente(GDBusConnection *c, const char *mittente, const char *percorso, const char *interfaccia,
		const char *metodo, GVariant *parametri, GDBusMethodInvocation *chiamata, gpointer dati) {
	(void)c; (void)percorso; (void)interfaccia; (void)dati;
	/* risponde solo a iwd */
	if (!iwd_proprietario || g_strcmp0(mittente, iwd_proprietario)) {
		g_dbus_method_invocation_return_dbus_error(chiamata, "net.connman.iwd.Agent.Error.Canceled", "solo iwd");
		return;
	}
	if (!strcmp(metodo, "RequestPassphrase")) {
		const char *rete;
		g_variant_get(parametri, "(&o)", &rete);
		/* 3. una finestra alla volta, e solo per la rete cliccata */
		if (finestra_password || g_strcmp0(rete, rete_scelta)) {
			g_dbus_method_invocation_return_dbus_error(chiamata, "net.connman.iwd.Agent.Error.Canceled", "non richiesta");
			return;
		}
		g_clear_pointer(&rete_scelta, g_free);
		char *nome = nome_rete(rete), *password = chiedi_password(nome);
		g_free(nome);
		if (password) {
			g_dbus_method_invocation_return_value(chiamata, g_variant_new("(s)", password));
			memset(password, 0, strlen(password));
			g_free(password);
		} else {
			g_dbus_method_invocation_return_dbus_error(chiamata, "net.connman.iwd.Agent.Error.Canceled", "annullata");
		}
		return;
	}
	if (!strcmp(metodo, "Cancel") && finestra_password) gtk_dialog_response(GTK_DIALOG(finestra_password), GTK_RESPONSE_CANCEL);
	g_dbus_method_invocation_return_value(chiamata, NULL);
}

static void segnale_iwd(GDBusConnection *c, const char *mittente, const char *percorso, const char *interfaccia,
		const char *nome, GVariant *parametri, gpointer dati) {
	(void)c; (void)mittente; (void)percorso; (void)interfaccia; (void)nome; (void)parametri; (void)dati;
	piu_tardi();
}

static void iwd_comparso(GDBusConnection *c, const char *nome, const char *proprietario, gpointer dati) {
	(void)c; (void)nome; (void)dati;
	g_free(iwd_proprietario);
	iwd_proprietario = g_strdup(proprietario);
	/* se c'e' gia' un altro agente (iwctl aperto) va bene lo stesso */
	GVariant *r = chiama("/net/connman/iwd", IWD ".AgentManager", "RegisterAgent", g_variant_new("(o)", AGENTE), NULL);
	if (r) g_variant_unref(r);
	wifi_aggiorna();
	cerca();
}

static void iwd_sparito(GDBusConnection *c, const char *nome, gpointer dati) {
	(void)c; (void)nome; (void)dati;
	g_clear_pointer(&iwd_proprietario, g_free);
	if (finestra_password) gtk_dialog_response(GTK_DIALOG(finestra_password), GTK_RESPONSE_CANCEL);
	wifi_aggiorna();
}

static GtkWidget *rete(void) {
	GtkWidget *p = nuova_pagina(_("Rete"), &griglia_rete);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	indirizzi(griglia_rete);

	GtkWidget *titolo = gtk_label_new("Wi-Fi");
	gtk_style_context_add_class(gtk_widget_get_style_context(titolo), "sottotitolo");
	gtk_label_set_xalign(GTK_LABEL(titolo), 0);
	gtk_widget_set_margin_top(titolo, 12);
	wifi_stato = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(wifi_stato), 0);
	gtk_label_set_line_wrap(GTK_LABEL(wifi_stato), TRUE);
	wifi_avviso = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(wifi_avviso), 0);
	gtk_label_set_line_wrap(GTK_LABEL(wifi_avviso), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(wifi_avviso), 70);
	gtk_widget_set_no_show_all(wifi_avviso, TRUE);
	wifi_cerca = gtk_button_new_with_label(_("Cerca le reti"));
	wifi_scollega = gtk_button_new_with_label(_("Scollega"));
	wifi_accendi = gtk_button_new_with_label(_("Accendi il Wi-Fi"));
	g_signal_connect(wifi_cerca, "clicked", G_CALLBACK(cerca), NULL);
	g_signal_connect(wifi_scollega, "clicked", G_CALLBACK(scollega), NULL);
	g_signal_connect(wifi_accendi, "clicked", G_CALLBACK(accendi), NULL);
	GtkWidget *pulsanti = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_pack_start(GTK_BOX(pulsanti), wifi_cerca, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pulsanti), wifi_scollega, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pulsanti), wifi_accendi, FALSE, FALSE, 0);
	wifi_elenco = gtk_list_box_new();
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(wifi_elenco), TRUE);
	g_signal_connect(wifi_elenco, "row-activated", G_CALLBACK(scelta), NULL);
	for (GtkWidget **w = (GtkWidget *[]){titolo, wifi_stato, wifi_avviso, pulsanti, wifi_elenco, NULL}; *w; w++)
		gtk_box_pack_start(GTK_BOX(scatola), *w, FALSE, FALSE, 0);
	/* i pulsanti e l'elenco li mostra wifi_aggiorna quando servono */
	for (GtkWidget **w = (GtkWidget *[]){wifi_cerca, wifi_scollega, wifi_accendi, wifi_elenco, NULL}; *w; w++)
		gtk_widget_set_no_show_all(*w, TRUE);

	bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
	if (!bus) {
		gtk_label_set_text(GTK_LABEL(wifi_stato), _("Il servizio del Wi-Fi (iwd) non risponde."));
		return p;
	}
	static const char xml[] = "<node><interface name='net.connman.iwd.Agent'>"
		"<method name='Release'/>"
		"<method name='RequestPassphrase'><arg type='o' direction='in'/><arg type='s' direction='out'/></method>"
		"<method name='Cancel'><arg type='s' direction='in'/></method>"
		"</interface></node>";
	static const GDBusInterfaceVTable vt = {agente, NULL, NULL, {0}};
	GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(xml, NULL);
	g_dbus_connection_register_object(bus, AGENTE, info->interfaces[0], &vt, NULL, NULL, NULL);
	g_dbus_node_info_unref(info);
	g_dbus_connection_signal_subscribe(bus, IWD, NULL, NULL, NULL, NULL, G_DBUS_SIGNAL_FLAGS_NONE, segnale_iwd, NULL, NULL);
	g_bus_watch_name_on_connection(bus, IWD, G_BUS_NAME_WATCHER_FLAGS_NONE, iwd_comparso, iwd_sparito, NULL, NULL);
	gtk_label_set_text(GTK_LABEL(wifi_stato), _("Cerco il servizio del Wi-Fi."));
	return p;
}

/* ---- il motore di ricerca ----
 * la scelta sta in ~/.config/resurgo/ricerca, una riga: searxng, mwmbl o duckduckgo. la leggono favilla e
 * searxng (/usr/bin/searxng, che parte con la sessione solo se e' la scelta). senza scelta: searxng se e'
 * installato, se no quello del sistema (/etc/resurgo/ricerca) */
static const struct { const char *id, *nome, *nota; } motori[] = {
	{"searxng", N_("SearXNG su questo computer"), N_("Gira qui e chiede a Mwmbl, Wikipedia e OpenStreetMap. Niente Google e niente Bing.")},
	{"mwmbl", N_("Mwmbl"), N_("Open source e senza scopo di lucro, con un indice suo. Sulle cose vicino a te trova poco.")},
	{"duckduckgo", N_("DuckDuckGo (usa Bing)"), N_("Trova bene anche in italiano, ma non è open source e i risultati li prende da Bing, di Microsoft.")},
};

static gboolean searxng_installato(void) { return g_file_test("/usr/bin/searxng", G_FILE_TEST_IS_EXECUTABLE); }

/* la prima riga che non e' un commento */
static char *ricerca_letta(const char *percorso) {
	char *testo = leggi(percorso), *id = NULL;
	char **righe = g_strsplit(testo ? testo : "", "\n", -1);
	for (char **r = righe; *r && !id; r++) if (*g_strstrip(*r) && **r != '#') id = g_strdup(*r);
	g_strfreev(righe);
	g_free(testo);
	return id;
}

static char *ricerca_file(void) { return g_build_filename(g_get_user_config_dir(), "resurgo", "ricerca", NULL); }

/* searxng acceso da /usr/bin/searxng scrive il suo numero di processo: lo si spegne solo se e' davvero lui */
static void searxng_ferma(void) {
	char *f = g_strdup_printf("%s/searxng-%u.pid", g_getenv("XDG_RUNTIME_DIR") ? g_getenv("XDG_RUNTIME_DIR") : "/tmp", getuid());
	char *pid = leggi(f), *cmd = NULL, *proc = pid ? g_strdup_printf("/proc/%d/cmdline", atoi(pid)) : NULL;
	gsize n = 0;
	if (proc && atoi(pid) > 1 && g_file_get_contents(proc, &cmd, &n, NULL) && g_strstr_len(cmd, n, "searx.webapp")) kill(atoi(pid), SIGTERM);
	g_free(f); g_free(pid); g_free(cmd); g_free(proc);
}

static void ricerca_cambiata(GtkToggleButton *b, gpointer id) {
	if (!gtk_toggle_button_get_active(b)) return;
	char *f = ricerca_file(), *dir = g_path_get_dirname(f), *riga = g_strconcat(id, "\n", NULL);
	g_mkdir_with_parents(dir, 0700);
	g_file_set_contents(f, riga, -1, NULL);
	if (!strcmp(id, "searxng")) g_spawn_command_line_async("searxng", NULL); else searxng_ferma();
	g_free(f); g_free(dir); g_free(riga);
}

static GtkWidget *ricerca(void) {
	char *f = ricerca_file(), *scelto = ricerca_letta(f);
	g_free(f);
	if (scelto && !strcmp(scelto, "searxng") && !searxng_installato()) { g_free(scelto); scelto = NULL; }
	if (!scelto) scelto = searxng_installato() ? g_strdup("searxng") : ricerca_letta("/etc/resurgo/ricerca");
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8), *gruppo = NULL;
	gtk_widget_set_size_request(scatola, 480, -1);
	gtk_widget_set_halign(scatola, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(scatola), aspetto_domanda(_("Motore di ricerca")), FALSE, FALSE, 0);
	for (guint i = 0; i < G_N_ELEMENTS(motori); i++) {
		if (!strcmp(motori[i].id, "searxng") && !searxng_installato()) continue;
		GtkWidget *b = aspetto_scelta(gruppo, _(motori[i].nome), _(motori[i].nota), 0);
		/* la scelta di aspetto.h applica l'aspetto: qui serve solo scrivere il motore */
		g_signal_handlers_disconnect_by_func(b, aspetto_cambiata, NULL);
		if (!gruppo) gruppo = b;
		if (scelto && !strcmp(scelto, motori[i].id)) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), TRUE);
		g_signal_connect(b, "toggled", G_CALLBACK(ricerca_cambiata), (gpointer)motori[i].id);
		gtk_box_pack_start(GTK_BOX(scatola), b, FALSE, FALSE, 0);
	}
	g_free(scelto);
	return scatola;
}

static GtkWidget *privacy(void) {
	GtkWidget *g, *p = nuova_pagina(_("Privacy"), &g);
	// cosa usa adesso lo dice resurgo-dns: il cifrato, o quello della rete se la rete chiude il cifrato
	char *conf = leggi("/etc/unbound/unbound.conf"), *stato = leggi("/run/resurgo-dns");
	gboolean cifrato = conf && strstr(conf, "forward-tls-upstream: yes");
	riga(g, "DNS", !cifrato ? _("ricorsivo: Resurgo chiede ai server radice, in chiaro.")
		: stato && g_str_has_prefix(stato, "rete")
		? _("quello della rete, in chiaro: questa rete blocca il DNS cifrato. Ogni 5 minuti riprovo il cifrato.")
		: _("cifrato, verso Quad9 (DNS su TLS)"));
	g_free(conf);
	g_free(stato);
	char *elenco = leggi("/usr/share/favilla/dns-blocco.conf");
	if (elenco) {
		int n = 0;
		for (char *c = elenco; *c; c++) if (*c == '\n') n++;
		char *t = g_strdup_printf(_("%d domini di pubblicità e tracciamento bloccati per tutto il sistema"), n + 1);
		riga(g, _("Blocco"), t);
		g_free(t); g_free(elenco);
	} else {
		riga(g, _("Blocco"), _("nessun elenco installato"));
	}
	riga(g, _("Telemetria"), _("nessuna: Resurgo non manda niente a nessuno"));
	GtkWidget *r = ricerca();
	gtk_widget_set_margin_top(r, 12);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), r, FALSE, FALSE, 0);
	return p;
}

/* da internet: resurgo-scarica-aggiornamento (il servizio una volta al giorno, o il pulsante via doas, con la
 * regola del comando esatto) scrive cosa sta facendo in una frase. la si rilegge ogni due secondi */
#define AGG_STATO "/run/resurgo-aggiornamenti"
#define AGG_ULTIMO "/var/lib/resurgo/ultimo-controllo"
static GtkWidget *agg_stato, *agg_ultimo;

static gboolean agg_mostra(gpointer dati) {
	(void)dati;
	char *t = leggi(AGG_STATO);
	gtk_label_set_text(GTK_LABEL(agg_stato), t && *t ? t : _("Non ho ancora cercato da quando il computer è acceso."));
	g_free(t);
	GStatBuf st;
	if (g_stat(AGG_ULTIMO, &st) == 0) {
		GDateTime *d = g_date_time_new_from_unix_local(st.st_mtime);
		char *u = g_date_time_format(d, _("%d/%m/%Y alle %H:%M"));
		gtk_label_set_text(GTK_LABEL(agg_ultimo), u);
		g_free(u); g_date_time_unref(d);
	} else {
		gtk_label_set_text(GTK_LABEL(agg_ultimo), _("mai"));
	}
	return G_SOURCE_CONTINUE;
}

static void agg_cerca(GtkButton *b, gpointer dati) {
	(void)b; (void)dati;
	char *argv[] = {"doas", "-n", "/usr/sbin/resurgo-scarica-aggiornamento", "cerca", NULL};
	if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL))
		gtk_label_set_text(GTK_LABEL(agg_stato), _("Non riesco a far partire la ricerca."));
	else
		gtk_label_set_text(GTK_LABEL(agg_stato), _("Cerco."));
}

static GtkWidget *aggiornamenti(void) {
	GtkWidget *g, *p = nuova_pagina(_("Aggiornamenti"), &g);
	char *versione = leggi("/etc/resurgo-versione");
	riga(g, _("Versione"), versione);
	g_free(versione);
	char *cmd = leggi("/proc/cmdline");
	char *slot = cmd ? strstr(cmd, "resurgo.slot=") : NULL;
	char *s = g_strdup_printf(_("sistema %c (l'altro tiene la versione precedente o la prossima)"), slot ? slot[13] : '?');
	riga(g, _("In uso"), s);
	g_free(s); g_free(cmd);
	char *avviso = leggi("/var/lib/resurgo/avviso");
	if (avviso) { riga(g, _("Ultimo aggiornamento"), avviso); g_free(avviso); }
	/* le due righe che cambiano: le etichette dei valori le tiene agg_mostra */
	riga(g, _("Da internet"), "");
	agg_stato = gtk_grid_get_child_at(GTK_GRID(g), 1, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(g), "righe")) - 1);
	riga(g, _("Ultimo controllo"), "");
	agg_ultimo = gtk_grid_get_child_at(GTK_GRID(g), 1, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(g), "righe")) - 1);
	agg_mostra(NULL);
	g_timeout_add_seconds(2, agg_mostra, NULL);
	GtkWidget *cerca = gtk_button_new_with_label(_("Cerca aggiornamenti"));
	gtk_widget_set_halign(cerca, GTK_ALIGN_START);
	g_signal_connect(cerca, "clicked", G_CALLBACK(agg_cerca), NULL);
	gtk_box_pack_start(GTK_BOX(g_object_get_data(G_OBJECT(p), "scatola")), cerca, FALSE, FALSE, 0);
	testo(p, _("Una volta al giorno Resurgo cerca da solo la versione nuova e la scarica piano, senza rallentarti. "
		"Gli aggiornamenti arrivano firmati e si installano nel sistema che non è in uso: la versione nuova parte "
		"al prossimo riavvio. Se non parte, dopo tre tentativi torna da sola quella di prima."));
	return p;
}

static GtkWidget *schermo(void) {
	GtkWidget *g, *p = nuova_pagina(_("Schermo"), &g);
	char *uscite = esegui("wlr-randr");
	char **righe = uscite ? g_strsplit(uscite, "\n", -1) : NULL;
	for (int k = 0; righe && righe[k]; k++) {
		/* il nome dell'uscita e la modalita' in uso */
		if (righe[k][0] && righe[k][0] != ' ') riga(g, _("Uscita"), righe[k]);
		else if (strstr(righe[k], "current")) riga(g, _("Risoluzione"), g_strstrip(righe[k]));
	}
	g_strfreev(righe);
	g_free(uscite);
	return p;
}

/* ---- bluetooth ----
 * bluetoothd parte solo se il computer ha un adattatore (regola di udev, vedi costruisci.sh). la pagina chiede tutto a
 * bluetoothctl, che va anche come utente (le regole di dbus di bluez lasciano parlare tutti con org.bluez): l'elenco
 * viene da "devices", "devices Paired" e "devices Connected"; Accoppia e' pair, trust (cosi' il dispositivo si
 * ricollega da solo) e connect. le cuffie le prende wireplumber, col pezzo bluetooth di pipewire; appena collegate
 * diventano l'uscita del suono (pactl, di pipewire-pulse).
 * ponytail: l'agente e' NoInputNoOutput, che basta per cuffie, casse e mouse; le tastiere che chiedono di scrivere un
 * codice non si accoppiano, serve un agente vero (finestra col codice) */
#define BT_SUONO " && { m=$(echo \"$1\" | tr : _); for i in 1 2 3 4 5; do s=$(pactl list short sinks | grep -o \"bluez_output\\.$m[^[:space:]]*\" | head -n 1); " \
	"if [ -n \"$s\" ]; then pactl set-default-sink \"$s\"; break; fi; sleep 1; done; true; }"
static const struct { const char *pulsante, *script, *frase, *errore; } bt_azioni[] = {
	{N_("Accoppia"), "bluetoothctl info \"$1\" >/dev/null || bluetoothctl --timeout 8 scan on >/dev/null; "
		"bluetoothctl --agent NoInputNoOutput pair \"$1\" && bluetoothctl trust \"$1\" && bluetoothctl connect \"$1\"" BT_SUONO,
		N_("Mi accoppio e mi collego."), N_("L'accoppiamento non è riuscito. Metti il dispositivo in modo accoppiamento (di solito si tiene "
		"premuto il tasto di accensione finché la luce lampeggia) e riprova.")},
	{N_("Collega"), "bluetoothctl connect \"$1\"" BT_SUONO, N_("Mi collego."), N_("Non si collega: controlla che sia acceso e vicino.")},
	{N_("Scollega"), "bluetoothctl disconnect \"$1\"", N_("Scollego."), N_("Non sono riuscito a scollegarlo.")},
	{N_("Dimentica"), "bluetoothctl remove \"$1\"", N_("Lo dimentico."), N_("Non sono riuscito a dimenticarlo.")},
	{N_("Cerca dispositivi"), "bluetoothctl --timeout 10 scan on", N_("Cerco i dispositivi vicini per 10 secondi."), NULL},
	{N_("Accendi il Bluetooth"), "bluetoothctl power on", N_("Accendo."), N_("Non si accende: forse è spento con un interruttore del computer o con un tasto Fn.")},
};
enum { BT_ACCOPPIA, BT_COLLEGA, BT_SCOLLEGA, BT_DIMENTICA, BT_CERCA, BT_ACCENDI };
static GtkWidget *bt_stato, *bt_avviso, *bt_elenco, *bt_cerca, *bt_accendi;
static gboolean bt_al_lavoro;
static guint bt_giro;

static gboolean bt_adattatore(void) {
	GDir *d = g_dir_open("/sys/class/bluetooth", 0, NULL);
	const char *n;
	gboolean si = FALSE;
	while (d && (n = g_dir_read_name(d))) if (g_str_has_prefix(n, "hci")) si = TRUE;
	if (d) g_dir_close(d);
	return si;
}

/* bluetoothd c'e' se ha il suo nome sul bus: senza, bluetoothctl lo aspetterebbe per sempre */
static gboolean bt_servizio(void) {
	GDBusConnection *b = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
	GVariant *r = b ? g_dbus_connection_call_sync(b, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
		"NameHasOwner", g_variant_new("(s)", "org.bluez"), G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL) : NULL;
	gboolean si = FALSE;
	if (r) { g_variant_get(r, "(b)", &si); g_variant_unref(r); }
	if (b) g_object_unref(b);
	return si;
}

/* AA:BB:CC:DD:EE:FF: va nella riga di comando, quindi solo cifre esadecimali e due punti */
static gboolean bt_mac(const char *m) {
	for (int k = 0; k < 17; k++)
		if (k % 3 == 2 ? m[k] != ':' : !g_ascii_isxdigit(m[k])) return FALSE;
	return m[17] == '\0' || m[17] == ' ';
}

/* le righe "Device AA:BB:CC:DD:EE:FF nome" di bluetoothctl devices [filtro]: mac -> nome */
static GHashTable *bt_dispositivi(const char *filtro) {
	char *c = g_strconcat("bluetoothctl devices", filtro, NULL), *uscita = esegui(c);
	GHashTable *t = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	for (char **r = righe; *r; r++)
		if (g_str_has_prefix(*r, "Device ") && strlen(*r) >= 24 && bt_mac(*r + 7))
			g_hash_table_insert(t, g_strndup(*r + 7, 17), g_strdup(*r + 7 + 17 + ((*r)[24] == ' ')));
	g_strfreev(righe);
	g_free(uscita); g_free(c);
	return t;
}

static void bt_aggiorna(void);
static void bt_esegui(int azione, const char *mac);

static void bt_clic(GtkButton *b, gpointer azione) {
	bt_esegui(GPOINTER_TO_INT(azione), g_object_get_data(G_OBJECT(b), "mac"));
}

static void bt_pulsante(GtkWidget *riga, int azione, const char *mac) {
	GtkWidget *b = gtk_button_new_with_label(_(bt_azioni[azione].pulsante));
	g_object_set_data_full(G_OBJECT(b), "mac", g_strdup(mac), g_free);
	gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
	g_signal_connect(b, "clicked", G_CALLBACK(bt_clic), GINT_TO_POINTER(azione));
	gtk_box_pack_end(GTK_BOX(riga), b, FALSE, FALSE, 0);
}

/* prima i collegati, poi gli accoppiati, poi gli altri; ognuno per nome */
static GHashTable *bt_accoppiati, *bt_collegati;
static int bt_posto(const char *mac) { return g_hash_table_contains(bt_collegati, mac) ? 0 : g_hash_table_contains(bt_accoppiati, mac) ? 1 : 2; }
static GHashTable *bt_nomi;
static gint bt_ordine(gconstpointer a, gconstpointer b) {
	int d = bt_posto(a) - bt_posto(b);
	return d ? d : g_utf8_collate(g_hash_table_lookup(bt_nomi, a), g_hash_table_lookup(bt_nomi, b));
}

static void bt_aggiorna(void) {
	GList *figli = gtk_container_get_children(GTK_CONTAINER(bt_elenco));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	gboolean acceso = FALSE, servizio = FALSE;
	if (!bt_adattatore()) {
		gtk_label_set_text(GTK_LABEL(bt_stato), _("Questo computer non ha il Bluetooth, o Resurgo non lo riconosce."));
	} else if (!(servizio = bt_servizio())) {
		gtk_label_set_text(GTK_LABEL(bt_stato), _("Il servizio del Bluetooth non risponde."));
	} else {
		char *mostra = esegui("bluetoothctl show");
		acceso = mostra && strstr(mostra, "Powered: yes");
		g_free(mostra);
		gtk_label_set_text(GTK_LABEL(bt_stato), acceso ? _("Il Bluetooth è acceso. Un dispositivo si accoppia una volta sola: "
			"poi si ricollega da solo quando lo accendi.") : _("Il Bluetooth è spento."));
	}
	gtk_widget_set_visible(bt_accendi, servizio && !acceso);
	gtk_widget_set_visible(bt_cerca, acceso);
	if (acceso) {
		bt_nomi = bt_dispositivi("");
		bt_accoppiati = bt_dispositivi(" Paired");
		bt_collegati = bt_dispositivi(" Connected");
		GList *macs = g_list_sort(g_hash_table_get_keys(bt_nomi), bt_ordine);
		for (GList *l = macs; l; l = l->next) {
			const char *mac = l->data, *grezzo = g_hash_table_lookup(bt_nomi, mac);
			int posto = bt_posto(mac);
			/* senza nome bluetoothctl mette l'indirizzo coi trattini: se non e' accoppiato non serve vederlo */
			gboolean senza_nome = !*grezzo || (strlen(grezzo) == 17 && grezzo[2] == '-');
			if (senza_nome && posto == 2) continue;
			char *nome = senza_nome ? g_strdup(mac) : pulito(grezzo);
			GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
			gtk_container_set_border_width(GTK_CONTAINER(r), 6);
			GtkWidget *ln = gtk_label_new(nome), *lc = gtk_label_new(posto == 0 ? _("collegato") : posto == 1 ? _("accoppiato") : _("da accoppiare"));
			gtk_label_set_xalign(GTK_LABEL(ln), 0);
			gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
			gtk_label_set_xalign(GTK_LABEL(lc), 0);
			gtk_style_context_add_class(gtk_widget_get_style_context(lc), "nota");
			gtk_box_pack_start(GTK_BOX(testi), ln, FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(testi), lc, FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(r), testi, TRUE, TRUE, 0);
			if (posto == 0) bt_pulsante(r, BT_SCOLLEGA, mac);
			if (posto == 1) { bt_pulsante(r, BT_DIMENTICA, mac); bt_pulsante(r, BT_COLLEGA, mac); }
			if (posto == 2) bt_pulsante(r, BT_ACCOPPIA, mac);
			/* bt_elenco ha no_show_all: show_all su di lui non scende nelle righe */
			gtk_widget_show_all(r);
			gtk_list_box_insert(GTK_LIST_BOX(bt_elenco), r, -1);
			g_free(nome);
		}
		g_list_free(macs);
		g_clear_pointer(&bt_nomi, g_hash_table_unref);
		g_clear_pointer(&bt_accoppiati, g_hash_table_unref);
		g_clear_pointer(&bt_collegati, g_hash_table_unref);
	}
	gboolean righe = gtk_list_box_get_row_at_index(GTK_LIST_BOX(bt_elenco), 0) != NULL;
	if (acceso && !righe && !bt_al_lavoro)
		gtk_label_set_text(GTK_LABEL(bt_stato), _("Il Bluetooth è acceso. Per aggiungere delle cuffie o un mouse: mettili in modo "
			"accoppiamento e premi Cerca dispositivi."));
	gtk_widget_set_visible(bt_elenco, righe);
	/* mentre bluetoothctl lavora niente altri clic */
	for (GtkWidget **w = (GtkWidget *[]){bt_elenco, bt_cerca, bt_accendi, NULL}; *w; w++) gtk_widget_set_sensitive(*w, !bt_al_lavoro);
}

/* durante la ricerca l'elenco si rifa' ogni tre secondi, coi dispositivi trovati */
static gboolean bt_rifai(gpointer dati) {
	(void)dati;
	bt_aggiorna();
	return G_SOURCE_CONTINUE;
}

static void bt_finito(GObject *o, GAsyncResult *r, gpointer errore) {
	gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
	g_object_unref(o);
	bt_al_lavoro = FALSE;
	if (bt_giro) { g_source_remove(bt_giro); bt_giro = 0; }
	gtk_label_set_text(GTK_LABEL(bt_avviso), !ok && errore ? _(errore) : "");
	gtk_widget_set_visible(bt_avviso, !ok && errore);
	bt_aggiorna();
}

static void bt_esegui(int azione, const char *mac) {
	if (bt_al_lavoro || (mac && !bt_mac(mac))) return;
	const char *argv[] = {"sh", "-c", bt_azioni[azione].script, "sh", mac ? mac : "", NULL};
	GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!p) return;
	bt_al_lavoro = TRUE;
	gtk_label_set_text(GTK_LABEL(bt_avviso), _(bt_azioni[azione].frase));
	gtk_widget_show(bt_avviso);
	g_subprocess_wait_check_async(p, NULL, bt_finito, (gpointer)bt_azioni[azione].errore);
	if (azione == BT_CERCA) bt_giro = g_timeout_add_seconds(3, bt_rifai, NULL);
	bt_aggiorna();
}

static GtkWidget *bluetooth(void) {
	GtkWidget *g, *p = nuova_pagina(_("Bluetooth"), &g);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	bt_stato = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(bt_stato), 0);
	gtk_label_set_line_wrap(GTK_LABEL(bt_stato), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(bt_stato), 70);
	bt_avviso = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(bt_avviso), 0);
	gtk_label_set_line_wrap(GTK_LABEL(bt_avviso), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(bt_avviso), 70);
	bt_cerca = gtk_button_new_with_label(_(bt_azioni[BT_CERCA].pulsante));
	bt_accendi = gtk_button_new_with_label(_(bt_azioni[BT_ACCENDI].pulsante));
	g_signal_connect(bt_cerca, "clicked", G_CALLBACK(bt_clic), GINT_TO_POINTER(BT_CERCA));
	g_signal_connect(bt_accendi, "clicked", G_CALLBACK(bt_clic), GINT_TO_POINTER(BT_ACCENDI));
	GtkWidget *pulsanti = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_pack_start(GTK_BOX(pulsanti), bt_cerca, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pulsanti), bt_accendi, FALSE, FALSE, 0);
	bt_elenco = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(bt_elenco), GTK_SELECTION_NONE);
	for (GtkWidget **w = (GtkWidget *[]){bt_stato, bt_avviso, pulsanti, bt_elenco, NULL}; *w; w++)
		gtk_box_pack_start(GTK_BOX(scatola), *w, FALSE, FALSE, 0);
	for (GtkWidget **w = (GtkWidget *[]){bt_avviso, bt_cerca, bt_accendi, bt_elenco, NULL}; *w; w++)
		gtk_widget_set_no_show_all(*w, TRUE);
	/* bluetoothctl si chiama solo quando la pagina si vede, non a ogni apertura delle impostazioni */
	g_signal_connect_swapped(scatola, "map", G_CALLBACK(bt_aggiorna), NULL);
	return p;
}

/* ---- installare su altri pc dalla rete ----
 * il servizio resurgo-condividi (proxy dhcp, tftp e nbd-server) si accende e si spegne con doas,
 * con una regola per ciascuno dei due comandi. lo stato lo scrive lui in /run */
static GtkWidget *condividi_stato;
static gboolean condividi_cambia(GtkSwitch *s, gboolean acceso, gpointer dati);

static void condividi_mostra(GtkSwitch *s) {
	char *ip = leggi("/run/resurgo-condividi/indirizzo");
	char *errore = leggi("/run/resurgo-condividi.errore");
	char *t = ip ? g_strdup_printf(_("Acceso. Gli altri computer prendono Resurgo da questo (%s)."), ip)
		: errore ? g_strdup_printf(_("Non è partito. %s"), errore) : g_strdup(_("Spento."));
	gtk_label_set_text(GTK_LABEL(condividi_stato), t);
	g_signal_handlers_block_by_func(s, condividi_cambia, NULL);
	gtk_switch_set_active(s, ip != NULL);
	gtk_switch_set_state(s, ip != NULL);
	g_signal_handlers_unblock_by_func(s, condividi_cambia, NULL);
	g_free(t); g_free(ip); g_free(errore);
}

static gboolean condividi_cambia(GtkSwitch *s, gboolean acceso, gpointer dati) {
	gtk_label_set_text(GTK_LABEL(condividi_stato), acceso ? _("Accendo.") : _("Spengo."));
	while (gtk_events_pending()) gtk_main_iteration();
	char *argv[] = {"doas", "-n", "/sbin/rc-service", "resurgo-condividi", acceso ? "start" : "stop", NULL};
	g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL, NULL, NULL);
	condividi_mostra(s);
	return TRUE;
}

static GtkWidget *condividi(void) {
	GtkWidget *g, *p = nuova_pagina(_("Installa su altri computer"), &g);
	GtkWidget *voce = gtk_label_new(_("Installa Resurgo su altri computer di questa rete"));
	gtk_label_set_xalign(GTK_LABEL(voce), 0);
	gtk_widget_set_hexpand(voce, TRUE);
	GtkWidget *interruttore = gtk_switch_new();
	gtk_widget_set_valign(interruttore, GTK_ALIGN_CENTER);
	gtk_grid_attach(GTK_GRID(g), voce, 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(g), interruttore, 1, 0, 1, 1);
	condividi_stato = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(condividi_stato), 0);
	gtk_label_set_line_wrap(GTK_LABEL(condividi_stato), TRUE);
	gtk_style_context_add_class(gtk_widget_get_style_context(condividi_stato), "nota");
	gtk_grid_attach(GTK_GRID(g), condividi_stato, 0, 1, 2, 1);
	condividi_mostra(GTK_SWITCH(interruttore));
	g_signal_connect(interruttore, "state-set", G_CALLBACK(condividi_cambia), NULL);
	testo(p, _("Sull'altro computer: collegalo con il cavo alla stessa rete di questo, accendilo e scegli "
		"l'avvio dalla rete. Di solito si preme F12 appena si accende, oppure c'è una voce nel BIOS."));
	testo(p, _("Resurgo parte sull'altro computer e apre l'installazione. "
		"Lascia acceso questo computer finché l'installazione non è finita."));
	return p;
}

/* ---- programmi in piu' ----
 * l'elenco lo da' resurgo-programmi elenco (righe separate da tab, vedi build/sistema/resurgo-programmi).
 * installa e togli passano da doas, con una regola per ogni comando esatto; l'avanzamento arriva in righe
 * PASSO/PERCENTO/FATTO/ERRORE, come per l'installatore */
#define PROGRAMMI "/usr/sbin/resurgo-programmi"
static GtkWidget *prog_righe, *prog_stato, *prog_passo, *prog_barra, *prog_esito;
static gboolean prog_al_lavoro;
/* resurgo-impostazioni programmi ID (da resurgo-apri): il pulsante Installa di quel programma, premuto all'apertura */
static const char *prog_chiesto;
static GtkWidget *prog_da_premere;
static void programmi_riempi(void);

static void prog_riga_letta(GObject *o, GAsyncResult *r, gpointer d) {
	GSubprocess *p = d;
	char *l = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(o), r, NULL, NULL);
	if (!l) {
		g_object_unref(o);
		g_object_unref(p);
		prog_al_lavoro = FALSE;
		/* searxng appena installato parte subito (se e' la ricerca scelta); appena tolto si spegne */
		if (searxng_installato()) g_spawn_command_line_async("searxng", NULL); else searxng_ferma();
		gtk_widget_hide(prog_passo);
		gtk_widget_hide(prog_barra);
		programmi_riempi();
		return;
	}
	int a, b, n = 0;
	if (sscanf(l, "PASSO %d %d %n", &a, &b, &n) == 2 && n) {
		gtk_label_set_text(GTK_LABEL(prog_passo), l + n);
	} else if (sscanf(l, "PERCENTO %d", &a) == 1) {
		gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(prog_barra), CLAMP(a, 0, 100) / 100.0);
	} else if (g_str_has_prefix(l, "FATTO ") || g_str_has_prefix(l, "ERRORE ")) {
		gtk_label_set_text(GTK_LABEL(prog_esito), strchr(l, ' ') + 1);
		gtk_widget_show(prog_esito);
	}
	g_free(l);
	g_data_input_stream_read_line_async(G_DATA_INPUT_STREAM(o), G_PRIORITY_DEFAULT, NULL, prog_riga_letta, p);
}

/* comando: installa, togli, consigliati, ripara. id solo con installa e togli */
static void prog_esegui(const char *comando, const char *id) {
	if (prog_al_lavoro) return;
	const char *argv[] = {"doas", "-n", PROGRAMMI, comando, id, NULL};
	GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!p) {
		gtk_label_set_text(GTK_LABEL(prog_esito), _("Non riesco a far partire l'installazione."));
		gtk_widget_show(prog_esito);
		return;
	}
	prog_al_lavoro = TRUE;
	gtk_widget_hide(prog_esito);
	gtk_label_set_text(GTK_LABEL(prog_passo), _("Comincio"));
	gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(prog_barra), 0);
	gtk_widget_show(prog_passo);
	gtk_widget_show(prog_barra);
	/* niente clic su altri pulsanti mentre lavora */
	gtk_widget_set_sensitive(prog_righe, FALSE);
	GDataInputStream *in = g_data_input_stream_new(g_subprocess_get_stdout_pipe(p));
	g_data_input_stream_read_line_async(in, G_PRIORITY_DEFAULT, NULL, prog_riga_letta, p);
}

static void prog_clic(GtkButton *b, gpointer dati) {
	(void)dati;
	const char *id = g_object_get_data(G_OBJECT(b), "id"), *cosa = g_object_get_data(G_OBJECT(b), "cosa");
	/* un programma per computer piu' potenti: prima lo si dice */
	if (g_object_get_data(G_OBJECT(b), "pesante")) {
		GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(finestra), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
			_("Su questo computer %s può essere lento."), (char *)g_object_get_data(G_OBJECT(b), "nome"));
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), _("Lo puoi installare lo stesso, e toglierlo se non ti va."));
		gtk_dialog_add_buttons(GTK_DIALOG(d), _("Annulla"), GTK_RESPONSE_CANCEL, _("Installa lo stesso"), GTK_RESPONSE_OK, NULL);
		int r = gtk_dialog_run(GTK_DIALOG(d));
		gtk_widget_destroy(d);
		if (r != GTK_RESPONSE_OK) return;
	}
	prog_esegui(cosa, id);
}

static GtkWidget *prog_etichetta(const char *t, const char *classe) {
	GtkWidget *l = gtk_label_new(t);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 60);
	if (classe) gtk_style_context_add_class(gtk_widget_get_style_context(l), classe);
	return l;
}

/* keepassxc installato: le password di favilla possono stare nel suo file (resurgo-password, come l'utente) */
static GtkWidget *password_nota;

static void password_mostra(GtkSwitch *s) {
	char *dove = esegui("resurgo-password");
	gboolean keepassxc = dove && !strcmp(dove, "keepassxc");
	gtk_label_set_text(GTK_LABEL(password_nota), keepassxc
		? _("Favilla Browser salva le password nel file di KeePassXC, che è cifrato. Quando KeePassXC è chiuso o bloccato, Favilla "
		  "te lo dice. Se non hai ancora un file, KeePassXC te lo fa creare alla prima password. Se ce l'hai già, nelle "
		  "impostazioni del database, alla voce Secret Service, scegli il gruppo dove metterle. Se KeePassXC era aperto, "
		  "chiudilo e riaprilo.\n\nLe password salvate prima restano nel portachiavi di Resurgo, non passano in KeePassXC: "
		  "Favilla ti chiederà di salvarle di nuovo quando entri nei siti.")
		: _("Ora Favilla Browser salva le password nel portachiavi di Resurgo. Non ha una sua password, perché si entra senza: "
		  "chi ha in mano questo computer le può leggere. In KeePassXC stanno in un file cifrato."));
	g_signal_handlers_block_matched(s, G_SIGNAL_MATCH_DATA, 0, 0, NULL, NULL, password_nota);
	gtk_switch_set_active(s, keepassxc);
	gtk_switch_set_state(s, keepassxc);
	g_signal_handlers_unblock_matched(s, G_SIGNAL_MATCH_DATA, 0, 0, NULL, NULL, password_nota);
	g_free(dove);
}

static gboolean password_cambia(GtkSwitch *s, gboolean acceso, gpointer dati) {
	(void)dati;
	char *argv[] = {"resurgo-password", acceso ? "keepassxc" : "portachiavi", NULL};
	g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL, NULL, NULL);
	password_mostra(s);
	return TRUE;
}

/* sotto KeePassXC, quando e' installato */
static void password_sezione(GtkWidget *testi) {
	GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_widget_set_margin_top(r, 8);
	GtkWidget *interruttore = gtk_switch_new();
	gtk_widget_set_valign(interruttore, GTK_ALIGN_CENTER);
	gtk_box_pack_start(GTK_BOX(r), interruttore, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(r), prog_etichetta(_("Le password di Favilla Browser in KeePassXC"), NULL), TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(testi), r, FALSE, FALSE, 0);
	password_nota = prog_etichetta("", "nota");
	gtk_box_pack_start(GTK_BOX(testi), password_nota, FALSE, FALSE, 0);
	password_mostra(GTK_SWITCH(interruttore));
	g_signal_connect(interruttore, "state-set", G_CALLBACK(password_cambia), password_nota);
}

/* l'elenco si rifa' da capo, all'apertura e dopo ogni installazione */
static void programmi_riempi(void) {
	GList *figli = gtk_container_get_children(GTK_CONTAINER(prog_righe));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	gtk_widget_set_sensitive(prog_righe, TRUE);
	char *uscita = esegui(PROGRAMMI " elenco");
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	GtkWidget *adatti = gtk_list_box_new(), *pesanti = gtk_list_box_new();
	GString *consigliati = g_string_new("");
	int da_consigliare = 0;
	const char *stato = "";
	gboolean da_rifare = FALSE;
	for (int k = 0; righe[k]; k++) {
		char **c = g_strsplit(righe[k], "\t", -1);
		if (g_strv_length(c) >= 2 && !strcmp(c[0], "STATO")) {
			da_rifare = !strcmp(c[1], "da-rifare");
			stato = !strcmp(c[1], "vivo") ? _("Resurgo non è installato su questo computer: i programmi che aggiungi spariscono quando lo spegni.")
				: !strcmp(c[1], "da-rifare") ? _("Dopo l'aggiornamento di Resurgo i programmi in più vanno rimessi. Lo faccio da solo appena c'è la rete.")
				: "";
		}
		/* PROGRAMMA id nome descrizione MB installato adatto consigliato */
		if (g_strv_length(c) == 8 && !strcmp(c[0], "PROGRAMMA")) {
			gboolean installato = !strcmp(c[5], "si"), adatto = !strcmp(c[6], "si");
			if (!strcmp(c[7], "si") && !installato) {
				g_string_append_printf(consigliati, "%s%s", consigliati->len ? _(" e ") : "", _(c[2]));
				da_consigliare++;
			}
			GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
			gtk_container_set_border_width(GTK_CONTAINER(r), 6);
			GtkWidget *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
			char *misura = g_strdup_printf(installato ? _("%s Circa %s MB, installato.") : _("%s Circa %s MB."), _(c[3]), c[4]);
			gtk_box_pack_start(GTK_BOX(testi), prog_etichetta(_(c[2]), NULL), FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(testi), prog_etichetta(misura, "nota"), FALSE, FALSE, 0);
			g_free(misura);
			if (installato && !strcmp(c[1], "keepassxc")) password_sezione(testi);
			GtkWidget *b = gtk_button_new_with_label(installato ? _("Togli") : _("Installa"));
			g_object_set_data_full(G_OBJECT(b), "id", g_strdup(c[1]), g_free);
			g_object_set_data_full(G_OBJECT(b), "nome", g_strdup(_(c[2])), g_free);
			g_object_set_data(G_OBJECT(b), "cosa", installato ? "togli" : "installa");
			if (!installato && !adatto) g_object_set_data(G_OBJECT(b), "pesante", GINT_TO_POINTER(1));
			if (!installato && prog_chiesto && !strcmp(c[1], prog_chiesto)) prog_da_premere = b;
			g_signal_connect(b, "clicked", G_CALLBACK(prog_clic), NULL);
			gtk_widget_set_valign(b, installato && !strcmp(c[1], "keepassxc") ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
			gtk_box_pack_start(GTK_BOX(r), testi, TRUE, TRUE, 0);
			gtk_box_pack_end(GTK_BOX(r), b, FALSE, FALSE, 0);
			gtk_list_box_insert(GTK_LIST_BOX(adatto ? adatti : pesanti), r, -1);
		}
		g_strfreev(c);
	}
	gtk_label_set_text(GTK_LABEL(prog_stato), stato);
	gtk_widget_set_visible(prog_stato, *stato);
	if (da_consigliare) {
		char *t = g_strdup_printf(_("Installa quelli consigliati: %s"), consigliati->str);
		GtkWidget *b = gtk_button_new_with_label(t);
		g_free(t);
		g_object_set_data(G_OBJECT(b), "cosa", "consigliati");
		g_signal_connect(b, "clicked", G_CALLBACK(prog_clic), NULL);
		gtk_widget_set_halign(b, GTK_ALIGN_START);
		gtk_box_pack_start(GTK_BOX(prog_righe), b, FALSE, FALSE, 0);
	}
	if (da_rifare) {
		GtkWidget *b = gtk_button_new_with_label(_("Rimettili adesso"));
		g_object_set_data(G_OBJECT(b), "cosa", "ripara");
		g_signal_connect(b, "clicked", G_CALLBACK(prog_clic), NULL);
		gtk_widget_set_halign(b, GTK_ALIGN_START);
		gtk_box_pack_start(GTK_BOX(prog_righe), b, FALSE, FALSE, 0);
	}
	for (GtkWidget **l = (GtkWidget *[]){adatti, pesanti, NULL}; *l; l++) {
		gtk_list_box_set_selection_mode(GTK_LIST_BOX(*l), GTK_SELECTION_NONE);
		if (!gtk_list_box_get_row_at_index(GTK_LIST_BOX(*l), 0)) { gtk_widget_destroy(*l); continue; }
		if (*l == pesanti) {
			GtkWidget *t = prog_etichetta(_("Per computer più potenti"), "sottotitolo");
			gtk_widget_set_margin_top(t, 12);
			gtk_box_pack_start(GTK_BOX(prog_righe), t, FALSE, FALSE, 0);
		}
		gtk_box_pack_start(GTK_BOX(prog_righe), *l, FALSE, FALSE, 0);
	}
	if (!uscita) gtk_box_pack_start(GTK_BOX(prog_righe), prog_etichetta(_("Non riesco a leggere l'elenco dei programmi."), "pericolo"), FALSE, FALSE, 0);
	g_string_free(consigliati, TRUE);
	g_strfreev(righe);
	g_free(uscita);
	gtk_widget_show_all(prog_righe);
}

static GtkWidget *programmi(void) {
	GtkWidget *g, *p = nuova_pagina(_("Programmi"), &g);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	testo(p, _("Programmi in più, da scaricare. Arrivano da Alpine Linux, firmati, e finiscono nel menu."));
	prog_stato = prog_etichetta("", NULL);
	prog_passo = prog_etichetta("", NULL);
	prog_barra = gtk_progress_bar_new();
	prog_esito = prog_etichetta("", NULL);
	prog_righe = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	for (GtkWidget **w = (GtkWidget *[]){prog_stato, prog_passo, prog_barra, prog_esito, prog_righe, NULL}; *w; w++)
		gtk_box_pack_start(GTK_BOX(scatola), *w, FALSE, FALSE, 0);
	for (GtkWidget **w = (GtkWidget *[]){prog_stato, prog_passo, prog_barra, prog_esito, NULL}; *w; w++)
		gtk_widget_set_no_show_all(*w, TRUE);
	programmi_riempi();
	return p;
}

/* ---- stampanti ----
 * cups, i filtri e avahi arrivano dal catalogo dei programmi (stampanti): senza, la pagina offre di installarli.
 * cercare e aggiungere passano da resurgo-stampanti via doas, con una regola per ogni comando esatto: l'indirizzo
 * scelto va sullo standard input, e lo script lo accetta solo se l'ha trovato lui. l'elenco delle stampanti
 * aggiunte (lpstat) e la pagina di prova (lp) vanno come utente. cups parte solo quando si preme Cerca; se alla
 * chiusura non e' stata aggiunta nessuna stampante si spegne di nuovo.
 * ponytail: non si toglie una stampante dalla pagina, per ora solo con lpadmin -x dal terminale */
#define STAMPANTI "/usr/sbin/resurgo-stampanti"
static GtkWidget *st_stato, *st_avviso, *st_aggiunte, *st_trovate, *st_cerca, *st_installa;
static gboolean st_al_lavoro, st_cercato;

static void st_dici(const char *t) {
	gtk_label_set_text(GTK_LABEL(st_avviso), t ? t : "");
	gtk_widget_set_visible(st_avviso, t != NULL);
}

static void st_lavoro(gboolean si) {
	st_al_lavoro = si;
	for (GtkWidget **w = (GtkWidget *[]){st_aggiunte, st_trovate, st_cerca, NULL}; *w; w++) gtk_widget_set_sensitive(*w, !si);
}

/* una riga dell'elenco: il nome, sotto una nota, a destra il pulsante */
static GtkWidget *st_riga(GtkWidget *elenco, const char *nome, const char *nota, GtkWidget *pulsante) {
	GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_container_set_border_width(GTK_CONTAINER(r), 6);
	gtk_box_pack_start(GTK_BOX(testi), prog_etichetta(nome, NULL), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(testi), prog_etichetta(nota, "nota"), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(r), testi, TRUE, TRUE, 0);
	gtk_widget_set_valign(pulsante, GTK_ALIGN_CENTER);
	gtk_box_pack_end(GTK_BOX(r), pulsante, FALSE, FALSE, 0);
	/* l'elenco ha no_show_all: show_all su di lui non scende nelle righe */
	gtk_widget_show_all(r);
	gtk_list_box_insert(GTK_LIST_BOX(elenco), r, -1);
	return r;
}

static void st_prova_fatta(GObject *o, GAsyncResult *r, gpointer nome) {
	gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
	g_object_unref(o);
	char *t = ok ? g_strdup_printf(_("Ho mandato la pagina di prova a %s."), (char *)nome)
		: g_strdup_printf(_("La pagina di prova per %s non è partita."), (char *)nome);
	st_dici(t);
	g_free(t); g_free(nome);
}

static void st_prova(GtkButton *b, gpointer dati) {
	(void)dati;
	const char *coda = g_object_get_data(G_OBJECT(b), "coda");
	const char *argv[] = {"lp", "-d", coda, "/usr/share/cups/data/testprint", NULL};
	GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!p) { st_dici(_("La pagina di prova non è partita.")); return; }
	g_subprocess_wait_check_async(p, NULL, st_prova_fatta, g_strdup(g_object_get_data(G_OBJECT(b), "nome")));
}

/* le stampanti aggiunte, dalle righe "device for CODA: indirizzo" di lpstat. senza cups acceso nessuna */
static void st_aggiorna(void) {
	GList *figli = gtk_container_get_children(GTK_CONTAINER(st_aggiunte));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	gboolean installato = g_file_test("/usr/sbin/cupsd", G_FILE_TEST_IS_EXECUTABLE);
	gtk_widget_set_visible(st_installa, !installato);
	gtk_widget_set_visible(st_cerca, installato);
	if (!installato) {
		gtk_label_set_text(GTK_LABEL(st_stato), _("Per stampare serve il programma Stampanti, circa 85 MB da scaricare. "
			"Le stampanti in rete di questi anni vanno senza driver; per quelle più vecchie, di solito con il cavo USB, "
			"c'è anche Driver per stampanti vecchie, nella pagina Programmi."));
		gtk_widget_hide(st_aggiunte);
		gtk_widget_hide(st_trovate);
		return;
	}
	char *uscita = esegui("env LC_ALL=C lpstat -v");
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	for (char **r = righe; *r; r++) {
		char *due = strstr(*r, ": ");
		if (!g_str_has_prefix(*r, "device for ") || !due) continue;
		char *coda = g_strndup(*r + 11, due - (*r + 11)), *nome = g_strdelimit(g_strdup(coda), "_", ' ');
		GtkWidget *b = gtk_button_new_with_label(_("Stampa una pagina di prova"));
		g_object_set_data_full(G_OBJECT(b), "coda", coda, g_free);
		g_object_set_data_full(G_OBJECT(b), "nome", nome, g_free);
		g_signal_connect(b, "clicked", G_CALLBACK(st_prova), NULL);
		st_riga(st_aggiunte, nome, g_str_has_prefix(due + 2, "usb:") || g_str_has_prefix(due + 2, "hp:/usb") ?
			_("con il cavo USB") : _("in rete"), b);
	}
	gboolean ce = gtk_list_box_get_row_at_index(GTK_LIST_BOX(st_aggiunte), 0) != NULL;
	gtk_label_set_text(GTK_LABEL(st_stato), ce ? _("Le stampanti di questo computer. Si vedono anche quando stampi da "
		"Favilla e dagli altri programmi.") : _("Non hai ancora aggiunto una stampante. Accendila, collegala alla stessa rete "
		"di questo computer o con il cavo USB, poi premi Cerca stampanti."));
	gtk_widget_set_visible(st_aggiunte, ce);
	g_strfreev(righe);
	g_free(uscita);
}

/* doas resurgo-stampanti COMANDO, con ingresso sullo standard input; l'uscita va a fatto */
static gboolean st_esegui(const char *comando, const char *ingresso, GAsyncReadyCallback fatto, gpointer dati) {
	const char *argv[] = {"doas", "-n", STAMPANTI, comando, NULL};
	GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE
		| (ingresso ? G_SUBPROCESS_FLAGS_STDIN_PIPE : 0), NULL);
	if (!p) return FALSE;
	st_lavoro(TRUE);
	g_subprocess_communicate_utf8_async(p, ingresso, NULL, fatto, dati);
	return TRUE;
}

/* la riga ERRORE o FATTO dell'uscita, senza la parola davanti */
static const char *st_esito(char **righe, const char *chi) {
	for (char **r = righe; *r; r++) if (g_str_has_prefix(*r, chi)) return *r + strlen(chi);
	return NULL;
}

static void st_aggiunta(GObject *o, GAsyncResult *r, gpointer riga) {
	char *uscita = NULL;
	g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &uscita, NULL, NULL);
	g_object_unref(o);
	st_lavoro(FALSE);
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	const char *ok = st_esito(righe, "FATTO "), *no = st_esito(righe, "ERRORE ");
	st_dici(ok ? ok : no ? no : _("Non sono riuscito ad aggiungerla."));
	/* aggiunta: passa dall'elenco delle trovate a quello di sopra */
	if (ok) gtk_widget_destroy(gtk_widget_get_parent(riga));
	gtk_widget_set_visible(st_trovate, gtk_list_box_get_row_at_index(GTK_LIST_BOX(st_trovate), 0) != NULL);
	st_aggiorna();
	g_strfreev(righe);
	g_free(uscita);
}

static void st_aggiungi(GtkButton *b, gpointer riga) {
	if (st_al_lavoro) return;
	char *uri = g_strconcat(g_object_get_data(G_OBJECT(b), "uri"), "\n", NULL);
	if (st_esegui("aggiungi", uri, st_aggiunta, riga)) st_dici(_("La aggiungo."));
	g_free(uri);
}

static void st_trovato(GObject *o, GAsyncResult *r, gpointer dati) {
	(void)dati;
	char *uscita = NULL;
	g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &uscita, NULL, NULL);
	g_object_unref(o);
	st_lavoro(FALSE);
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	for (char **l = righe; *l; l++) {
		/* TROVATA indirizzo nome */
		char **c = g_strsplit(*l, "\t", 3);
		if (g_strv_length(c) == 3 && !strcmp(c[0], "TROVATA")) {
			GtkWidget *b = gtk_button_new_with_label(_("Aggiungi"));
			g_object_set_data_full(G_OBJECT(b), "uri", g_strdup(c[1]), g_free);
			char *nome = pulito(c[2]);
			GtkWidget *riga = st_riga(st_trovate, nome, g_str_has_prefix(c[1], "usb:") || g_str_has_prefix(c[1], "hp:/usb")
				? _("con il cavo USB") : _("in rete"), b);
			g_signal_connect(b, "clicked", G_CALLBACK(st_aggiungi), riga);
			g_free(nome);
		}
		g_strfreev(c);
	}
	gboolean ce = gtk_list_box_get_row_at_index(GTK_LIST_BOX(st_trovate), 0) != NULL;
	const char *no = st_esito(righe, "ERRORE ");
	st_dici(no ? no : ce ? NULL : _("Non ho trovato stampanti da aggiungere. Controlla che sia accesa e collegata alla stessa "
		"rete di questo computer, o con il cavo USB, poi riprova."));
	gtk_widget_set_visible(st_trovate, ce);
	st_aggiorna();
	g_strfreev(righe);
	g_free(uscita);
}

static void st_trova(void) {
	if (st_al_lavoro) return;
	GList *figli = gtk_container_get_children(GTK_CONTAINER(st_trovate));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	gtk_widget_hide(st_trovate);
	if (!st_esegui("trova", NULL, st_trovato, NULL)) { st_dici(_("Non riesco a cercare le stampanti.")); return; }
	st_cercato = TRUE;
	st_dici(_("Cerco le stampanti, ci vogliono una decina di secondi."));
}

/* si installa dalla pagina Programmi, che mostra l'avanzamento */
static void st_installa_clic(GtkButton *b, gpointer dati) {
	(void)dati;
	gtk_stack_set_visible_child_name(GTK_STACK(gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_STACK)), "programmi");
	prog_esegui("installa", "stampanti");
}

/* alla chiusura: se si e' cercato ma non aggiunto niente, cups e avahi si spengono (lo script controlla) */
static void st_chiudi(void) {
	if (!st_cercato) return;
	char *argv[] = {"doas", "-n", STAMPANTI, "spegni", NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL);
}

static GtkWidget *stampanti(void) {
	GtkWidget *g, *p = nuova_pagina(_("Stampanti"), &g);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	st_stato = prog_etichetta("", NULL);
	st_avviso = prog_etichetta("", NULL);
	st_installa = gtk_button_new_with_label(_("Installa Stampanti"));
	st_cerca = gtk_button_new_with_label(_("Cerca stampanti"));
	g_signal_connect(st_installa, "clicked", G_CALLBACK(st_installa_clic), NULL);
	g_signal_connect_swapped(st_cerca, "clicked", G_CALLBACK(st_trova), NULL);
	GtkWidget *pulsanti = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_pack_start(GTK_BOX(pulsanti), st_installa, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pulsanti), st_cerca, FALSE, FALSE, 0);
	st_aggiunte = gtk_list_box_new();
	st_trovate = gtk_list_box_new();
	for (GtkWidget **l = (GtkWidget *[]){st_aggiunte, st_trovate, NULL}; *l; l++)
		gtk_list_box_set_selection_mode(GTK_LIST_BOX(*l), GTK_SELECTION_NONE);
	for (GtkWidget **w = (GtkWidget *[]){st_stato, st_aggiunte, pulsanti, st_avviso, st_trovate, NULL}; *w; w++)
		gtk_box_pack_start(GTK_BOX(scatola), *w, FALSE, FALSE, 0);
	for (GtkWidget **w = (GtkWidget *[]){st_avviso, st_installa, st_cerca, st_aggiunte, st_trovate, NULL}; *w; w++)
		gtk_widget_set_no_show_all(*w, TRUE);
	/* lpstat solo quando la pagina si vede; dopo un'installazione dalla pagina Programmi si rilegge tornando qui */
	g_signal_connect_swapped(scatola, "map", G_CALLBACK(st_aggiorna), NULL);
	return p;
}

/* ---- copia di sicurezza ----
 * le cartelle della casa su un disco esterno, con resurgo-copia (come l'utente, niente doas): il disco si sceglie
 * tra quelli attaccati, la copia si fa da qui o da sola quando lo si collega (la fa partire il pannello) */
#define COPIA "resurgo-copia"
static GtkWidget *co_dischi, *co_vuoto, *co_ultima, *co_auto, *co_fai, *co_stato;
static gboolean co_al_lavoro;

static void co_scelto(GtkComboBox *c, gpointer d);
static gboolean co_automatica(GtkSwitch *s, gboolean acceso, gpointer d);

/* la riga sotto il pulsante: nascosta quando non c'e' niente da dire */
static void co_dici(const char *t) {
	gtk_label_set_text(GTK_LABEL(co_stato), t);
	gtk_widget_set_visible(co_stato, *t);
}

static int co_esegui(const char *a, const char *b) {
	char *argv[] = {COPIA, (char *)a, (char *)b, NULL};
	int stato = 1;
	g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL, &stato, NULL);
	return stato;
}

static void co_aggiorna(void) {
	char *uuid = valore_in("copia", "uuid"), *nome = valore_in("copia", "nome"), *acceso = valore_in("copia", "automatica");
	char *ultima = valore_in("copia", "ultima"), *saltati = valore_in("copia", "saltati"), *uscita = esegui(COPIA " dischi");
	gboolean attaccato = FALSE;
	int n = 0;
	g_signal_handlers_block_by_func(co_dischi, co_scelto, NULL);
	gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(co_dischi));
	char **righe = g_strsplit(uscita ? uscita : "", "\n", -1);
	for (char **r = righe; *r; r++) {
		char *c = strchr(*r, '|');
		if (!c || !strrchr(c, '/')) continue;
		*c++ = 0;
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(co_dischi), c, strrchr(c, '/') + 1);
		if (uuid && !strcmp(*r, uuid) && !attaccato) { gtk_combo_box_set_active_id(GTK_COMBO_BOX(co_dischi), c); attaccato = TRUE; }
		n++;
	}
	if (uuid && *uuid && !attaccato) {
		char *t = g_strdup_printf(_("%s (non collegato)"), nome ? nome : "");
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(co_dischi), "", t);
		gtk_combo_box_set_active_id(GTK_COMBO_BOX(co_dischi), "");
		g_free(t);
		n++;
	}
	g_signal_handlers_unblock_by_func(co_dischi, co_scelto, NULL);
	gtk_widget_set_visible(co_dischi, n > 0);
	gtk_widget_set_visible(co_vuoto, n == 0);

	char *u = NULL;
	if (ultima && *ultima) {
		GDateTime *d = g_date_time_new_from_unix_local(g_ascii_strtoll(ultima, NULL, 10));
		u = g_date_time_format(d, _("%d/%m/%Y alle %H:%M"));
		g_date_time_unref(d);
		if (saltati && strcmp(saltati, "0")) {
			char *v = u;
			u = g_strdup_printf(_("%s. File non copiati: %s, di solito per un nome che il disco non accetta."), v, saltati);
			g_free(v);
		}
	}
	gtk_label_set_text(GTK_LABEL(co_ultima), u ? u : _("mai"));
	g_free(u);

	g_signal_handlers_block_by_func(co_auto, co_automatica, NULL);
	gtk_switch_set_active(GTK_SWITCH(co_auto), acceso && !strcmp(acceso, "1"));
	g_signal_handlers_unblock_by_func(co_auto, co_automatica, NULL);
	gtk_widget_set_sensitive(co_auto, uuid && *uuid);
	gtk_widget_set_sensitive(co_fai, attaccato && !co_al_lavoro);
	if (!co_al_lavoro)
		co_dici(!(uuid && *uuid) && n ? _("Scegli il disco dove fare la copia.")
			: uuid && *uuid && !attaccato ? _("Collega il disco per fare la copia.") : "");
	g_strfreev(righe);
	g_free(uuid); g_free(nome); g_free(acceso); g_free(ultima); g_free(saltati); g_free(uscita);
}

static void co_scelto(GtkComboBox *c, gpointer d) {
	(void)d;
	const char *cartella = gtk_combo_box_get_active_id(c);
	if (cartella && *cartella) co_esegui("scegli", cartella);
	co_aggiorna();
}

static gboolean co_automatica(GtkSwitch *s, gboolean acceso, gpointer d) {
	(void)s; (void)d;
	co_esegui("automatica", acceso ? "1" : "0");
	return FALSE;
}

static void co_finita(GObject *o, GAsyncResult *r, gpointer d) {
	(void)d;
	GSubprocess *p = G_SUBPROCESS(o);
	int stato = g_subprocess_wait_finish(p, r, NULL) && g_subprocess_get_if_exited(p) ? g_subprocess_get_exit_status(p) : 1;
	co_al_lavoro = FALSE;
	co_aggiorna();
	co_dici(stato == 0 ? _("Copia fatta.")
		: stato == 5 ? _("Copia fatta, ma alcuni file non sono stati copiati.")
		: stato == 2 ? _("Il disco non è più collegato.")
		: stato == 3 ? _("C'è già una copia in corso.")
		: stato == 4 ? _("Su questo disco non posso scrivere. Usa un disco in FAT, exFAT o NTFS.")
		: stato == 6 ? _("Il disco è pieno: la copia non è finita.")
		: stato == 7 ? _("Windows non è stato spento del tutto: su questo disco posso solo leggere. Spegni Windows del tutto e riprova.")
		: _("Non sono riuscito a fare la copia."));
	g_object_unref(p);
}

static void co_fai_clic(GtkButton *b, gpointer d) {
	(void)b; (void)d;
	GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, COPIA, "fai", NULL);
	if (!p) { co_dici(_("Non sono riuscito a fare la copia.")); return; }
	co_al_lavoro = TRUE;
	gtk_widget_set_sensitive(co_fai, FALSE);
	co_dici(_("Copio. La prima volta ci vuole un po': non staccare il disco."));
	g_subprocess_wait_async(p, NULL, co_finita, NULL);
}

static GtkWidget *copia(void) {
	GtkWidget *g, *p = nuova_pagina(_("Copia di sicurezza"), &g);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	GtkWidget *v = prog_etichetta(_("Disco"), "nota");
	gtk_grid_attach(GTK_GRID(g), v, 0, 0, 1, 1);
	co_dischi = gtk_combo_box_text_new();
	co_vuoto = prog_etichetta(_("Collega una chiavetta o un disco esterno."), NULL);
	GtkWidget *b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_pack_start(GTK_BOX(b), co_dischi, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(b), co_vuoto, FALSE, FALSE, 0);
	gtk_grid_attach(GTK_GRID(g), b, 1, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(g), prog_etichetta(_("Ultima copia"), "nota"), 0, 1, 1, 1);
	co_ultima = prog_etichetta("", NULL);
	gtk_grid_attach(GTK_GRID(g), co_ultima, 1, 1, 1, 1);
	gtk_grid_attach(GTK_GRID(g), prog_etichetta(_("Quando colleghi questo disco"), "nota"), 0, 2, 1, 1);
	co_auto = gtk_switch_new();
	gtk_widget_set_halign(co_auto, GTK_ALIGN_START);
	gtk_widget_set_tooltip_text(co_auto, _("Fai la copia da sola"));
	gtk_grid_attach(GTK_GRID(g), co_auto, 1, 2, 1, 1);
	co_fai = gtk_button_new_with_label(_("Fai la copia adesso"));
	gtk_widget_set_halign(co_fai, GTK_ALIGN_START);
	co_stato = prog_etichetta("", NULL);
	gtk_box_pack_start(GTK_BOX(scatola), co_fai, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), co_stato, FALSE, FALSE, 0);
	testo(p, _("Copia le cartelle della tua casa (Documenti, Immagini, Musica, Scaricati, Video e le altre) nella cartella "
		"Resurgo-copia del disco. La prima volta ci vuole un po', poi copia solo i file nuovi o cambiati. "
		"I file che cancelli dal computer restano sul disco."));
	gtk_widget_set_no_show_all(co_vuoto, TRUE);
	gtk_widget_set_no_show_all(co_stato, TRUE);
	gtk_widget_set_no_show_all(co_dischi, TRUE);
	g_signal_connect(co_dischi, "changed", G_CALLBACK(co_scelto), NULL);
	g_signal_connect(co_auto, "state-set", G_CALLBACK(co_automatica), NULL);
	g_signal_connect(co_fai, "clicked", G_CALLBACK(co_fai_clic), NULL);
	/* si rilegge quando la pagina si vede e quando si attacca o si stacca un disco */
	g_signal_connect_swapped(scatola, "map", G_CALLBACK(co_aggiorna), NULL);
	GFileMonitor *m = g_file_monitor_file(g_file_new_for_path("/run/resurgo-dispositivi"), G_FILE_MONITOR_NONE, NULL, NULL);
	if (m) g_signal_connect_swapped(m, "changed", G_CALLBACK(co_aggiorna), NULL);
	co_aggiorna();
	return p;
}

/* ---- password e blocco dello schermo ----
 * la password la scrive resurgo-password-utente (via doas, sullo standard input); si entra comunque senza
 * (login -f), la password sblocca lo schermo. le scelte del blocco, spente di partenza, in ~/.config/resurgo/energia:
 * blocca_risveglio=1 (la legge resurgo-sospendi) e blocca_dopo=minuti (il pannello). senza password non si accendono:
 * lo schermo non si sbloccherebbe piu' */
#define PASSWORD_C_E "/var/lib/resurgo/password-utente"
static GtkWidget *pw_nuova, *pw_ripeti, *pw_stato, *pw_pulsante, *pw_scelte;

static void pw_aggiorna(void) {
	gboolean c_e = g_file_test(PASSWORD_C_E, G_FILE_TEST_EXISTS);
	gtk_button_set_label(GTK_BUTTON(pw_pulsante), c_e ? _("Cambia la password") : _("Metti la password"));
	gtk_widget_set_sensitive(pw_scelte, c_e);
}

static void pw_dici(const char *t) {
	gtk_label_set_text(GTK_LABEL(pw_stato), t);
	gtk_widget_set_visible(pw_stato, *t);
}

static void pw_metti(GtkButton *b, gpointer d) {
	(void)b; (void)d;
	const char *p = gtk_entry_get_text(GTK_ENTRY(pw_nuova));
	if (!*p) { pw_dici(_("Scrivi la password.")); return; }
	if (strcmp(p, gtk_entry_get_text(GTK_ENTRY(pw_ripeti)))) { pw_dici(_("Le due password non sono uguali.")); return; }
	const char *argv[] = {"doas", "-n", "/usr/sbin/resurgo-password-utente", NULL};
	GSubprocess *s = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_SILENCE
		| G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	char *riga = g_strconcat(p, "\n", NULL);
	gboolean ok = s && g_subprocess_communicate_utf8(s, riga, NULL, NULL, NULL, NULL) && g_subprocess_get_successful(s);
	g_free(riga);
	if (s) g_object_unref(s);
	if (ok) { gtk_entry_set_text(GTK_ENTRY(pw_nuova), ""); gtk_entry_set_text(GTK_ENTRY(pw_ripeti), ""); }
	pw_dici(ok ? _("Password salvata.") : _("Non sono riuscito a salvare la password."));
	pw_aggiorna();
}

static gboolean pw_risveglio(GtkSwitch *s, gboolean acceso, gpointer d) {
	(void)s; (void)d;
	energia_scrivi("blocca_risveglio", acceso ? "1" : "0");
	return FALSE;
}

static GtkWidget *pw_campo(GtkWidget *g, int riga_n, const char *voce) {
	GtkWidget *e = gtk_entry_new();
	gtk_entry_set_visibility(GTK_ENTRY(e), FALSE);
	gtk_entry_set_input_purpose(GTK_ENTRY(e), GTK_INPUT_PURPOSE_PASSWORD);
	gtk_entry_set_width_chars(GTK_ENTRY(e), 24);
	gtk_widget_set_halign(e, GTK_ALIGN_START);
	gtk_grid_attach(GTK_GRID(g), prog_etichetta(voce, "nota"), 0, riga_n, 1, 1);
	gtk_grid_attach(GTK_GRID(g), e, 1, riga_n, 1, 1);
	return e;
}

static GtkWidget *password_blocco(void) {
	GtkWidget *g, *p = nuova_pagina(_("Password e blocco"), &g);
	GtkWidget *scatola = g_object_get_data(G_OBJECT(p), "scatola");
	pw_nuova = pw_campo(g, 0, _("Nuova password"));
	pw_ripeti = pw_campo(g, 1, _("Ripeti la password"));
	g_signal_connect_swapped(pw_nuova, "activate", G_CALLBACK(gtk_widget_grab_focus), pw_ripeti);
	pw_pulsante = gtk_button_new_with_label("");
	gtk_widget_set_halign(pw_pulsante, GTK_ALIGN_START);
	g_signal_connect(pw_pulsante, "clicked", G_CALLBACK(pw_metti), NULL);
	g_signal_connect_swapped(pw_ripeti, "activate", G_CALLBACK(gtk_button_clicked), pw_pulsante);
	pw_stato = prog_etichetta("", NULL);
	gtk_widget_set_no_show_all(pw_stato, TRUE);
	gtk_box_pack_start(GTK_BOX(scatola), pw_pulsante, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), pw_stato, FALSE, FALSE, 0);
	testo(p, _("Il computer si accende ancora senza password: la password serve a sbloccare lo schermo. "
		"Le password salvate da Favilla non cambiano."));

	pw_scelte = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_size_request(pw_scelte, 480, -1);
	gtk_widget_set_halign(pw_scelte, GTK_ALIGN_START);
	gtk_box_pack_start(GTK_BOX(pw_scelte), aspetto_domanda(_("Blocca lo schermo")), FALSE, FALSE, 8);
	GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16), *sw = gtk_switch_new();
	char *risveglio = energia_valore("blocca_risveglio"), *dopo = energia_valore("blocca_dopo");
	gtk_switch_set_active(GTK_SWITCH(sw), risveglio && !strcmp(risveglio, "1"));
	g_signal_connect(sw, "state-set", G_CALLBACK(pw_risveglio), NULL);
	gtk_box_pack_start(GTK_BOX(r), prog_etichetta(_("Quando si risveglia dalla sospensione"), NULL), FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(r), sw, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pw_scelte), r, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pw_scelte), aspetto_domanda(_("Se non lo usi")), FALSE, FALSE, 8);
	static const char *const tempi[] = {"0", N_("Mai"), N_("Lo schermo resta aperto"),
		"5", N_("Dopo 5 minuti"), N_("Si blocca da solo"), "15", N_("Dopo 15 minuti"), N_("Si blocca da solo"), NULL};
	gtk_box_pack_start(GTK_BOX(pw_scelte), vista_fila("blocca_dopo", dopo, tempi, G_CALLBACK(energia_cambiata)), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pw_scelte), prog_etichetta(_("Per sbloccare scrivi la password e premi Invio."), "nota"), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), pw_scelte, FALSE, FALSE, 0);
	g_free(risveglio); g_free(dopo);
	pw_aggiorna();
	return p;
}

static GtkWidget *informazioni(void) {
	GtkWidget *g, *p = nuova_pagina(_("Informazioni"), &g);
	testo(p, _("Resurgo è un sistema operativo libero per far tornare utilizzabili i computer vecchi. "
		"Il codice è GPL-3.0, logo e documentazione CC BY-SA 4.0."));
	riga(g, _("Progetto"), "github.com/wakephul/resurgo");
	return p;
}

int main(int argc, char **argv) {
	lingua_inizia();
	gtk_init(&argc, &argv);
	if (argc > 2 && !strcmp(argv[1], "programmi")) prog_chiesto = argv[2];
	finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(finestra), _("Impostazioni"));
	/* entra in uno schermo da 1024x600 con il pannello */
	gtk_window_set_default_size(GTK_WINDOW(finestra), 820, 500);
	g_signal_connect(finestra, "destroy", G_CALLBACK(st_chiudi), NULL);
	g_signal_connect(finestra, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *pile = gtk_stack_new();
	gtk_stack_set_transition_type(GTK_STACK(pile), GTK_STACK_TRANSITION_TYPE_NONE);
	gtk_stack_add_titled(GTK_STACK(pile), computer(), "computer", _("Questo computer"));
	gtk_stack_add_titled(GTK_STACK(pile), aspetto(), "aspetto", _("Aspetto"));
	gtk_stack_add_titled(GTK_STACK(pile), rete(), "rete", _("Rete"));
	gtk_stack_add_titled(GTK_STACK(pile), bluetooth(), "bluetooth", _("Bluetooth"));
	gtk_stack_add_titled(GTK_STACK(pile), stampanti(), "stampanti", _("Stampanti"));
	gtk_stack_add_titled(GTK_STACK(pile), privacy(), "privacy", _("Privacy"));
	gtk_stack_add_titled(GTK_STACK(pile), programmi(), "programmi", _("Programmi"));
	gtk_stack_add_titled(GTK_STACK(pile), aggiornamenti(), "aggiornamenti", _("Aggiornamenti"));
	gtk_stack_add_titled(GTK_STACK(pile), schermo(), "schermo", _("Schermo"));
	if (portatile()) gtk_stack_add_titled(GTK_STACK(pile), energia(), "energia", _("Batteria e coperchio"));
	gtk_stack_add_titled(GTK_STACK(pile), copia(), "copia", _("Copia di sicurezza"));
	gtk_stack_add_titled(GTK_STACK(pile), password_blocco(), "password", _("Password e blocco"));
	gtk_stack_add_titled(GTK_STACK(pile), condividi(), "condividi", _("Altri computer"));
	gtk_stack_add_titled(GTK_STACK(pile), informazioni(), "informazioni", _("Informazioni"));
	GtkWidget *lato = gtk_stack_sidebar_new();
	gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(lato), GTK_STACK(pile));
	gtk_widget_set_size_request(lato, 180, -1);

	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_pack_start(GTK_BOX(scatola), lato, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), pile, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(finestra), scatola);
	gtk_widget_show_all(finestra);
	/* la pagina da aprire (resurgo-impostazioni rete): solo dopo show_all, le pagine nascoste non si scelgono */
	if (argc > 1) gtk_stack_set_visible_child_name(GTK_STACK(pile), argv[1]);
	fuoco_alle_reti = argc > 1 && !strcmp(argv[1], "rete");
	if (prog_da_premere) { gtk_widget_grab_focus(prog_da_premere); gtk_button_clicked(GTK_BUTTON(prog_da_premere)); }
	gtk_main();
	return 0;
}
