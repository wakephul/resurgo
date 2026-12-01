/*
 * resurgo-pannello: la barra, il menu dei programmi e, nello stile mac, il dock.
 * lo stile lo legge da ~/.config/resurgo/aspetto (vedi aspetto.h e resurgo-aspetto):
 *   windows: barra in basso alta 42: la r (menu), "Cerca" (menu con la ricerca), i programmi fissati,
 *            le finestre aperte; a destra rete, batteria se c'e', ora e data su due righe.
 *   mac: barra in alto alta 26 con la r, il programma attivo, rete, batteria, orologio;
 *        dock in basso al centro coi programmi fissati e quelli aperti (puntino sotto quelli aperti).
 *   solo internet (modo=web): la r col menu ridotto (favilla, impostazioni, spegni), rete e orologio.
 * le finestre aperte arrivano da labwc col protocollo wlr-foreign-toplevel-management.
 * il menu si apre col tasto Super (labwc manda SIGUSR1, vedi labwc/rc.xml); SIGHUP fa ripartire il pannello
 * da capo (lo manda resurgo-aspetto quando cambia lo stile).
 */
#include <gtk/gtk.h>
#include <gdk/gdkwayland.h>
#include <gio/gdesktopappinfo.h>
#include <gtk-layer-shell.h>
#include <glib-unix.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <glib/gstdio.h>
#include "finestre-protocollo.h"
#include "dal-vivo.h"
#include "aspetto.h"

static gboolean mac, web;
static char **argomenti;
static GtkWidget *menu, *ricerca, *elenco, *orologio, *rete, *batteria, *batteria_icona, *batteria_testo, *programmi;
static GtkWidget *compiti, *dock, *attivo; /* windows: le finestre; mac: il dock e il nome del programma attivo */

/* i programmi che non vanno nel menu: le varianti di foot (c'e' gia' "Terminale"), pcmanfm col suo nome
 * (c'e' "File") e le sue preferenze, gli strumenti che arrivano con webkit e labwc */
static const char *nascosti[] = {"foot.desktop", "footclient.desktop", "foot-server.desktop",
	"pcmanfm.desktop", "pcmanfm-desktop-pref.desktop", "libfm-pref-apps.desktop", "lxshortcut.desktop",
	"gcr-viewer.desktop", "gcr-prompter.desktop", "org.freedesktop.Xwayland.desktop", NULL};

/* i programmi fissati nella barra e nel dock: il loro .desktop e l'app_id delle loro finestre */
static const struct { const char *desktop, *app; } fissati[] = {
	{"favilla.desktop", "favilla"},
	{"resurgo-file.desktop", "pcmanfm"},
	{"resurgo-terminale.desktop", "foot"},
};

static const char *giorni[] = {"lun", "mar", "mer", "gio", "ven", "sab", "dom"};
static const char *mesi[] = {"gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"};

static char *leggi(const char *percorso) {
	char *testo = NULL;
	if (!g_file_get_contents(percorso, &testo, NULL, NULL)) return NULL;
	return g_strstrip(testo);
}

/* ---- i programmi: dal nome della finestra (app_id) al .desktop, al nome e all'icona ---- */

static GDesktopAppInfo *info_di(const char *app) {
	if (!app || !*app) return NULL;
	/* app_id lo sceglie la finestra stessa: niente percorsi */
	if (strchr(app, '/') || strchr(app, '\\') || strstr(app, "..")) return NULL;
	for (guint k = 0; k < G_N_ELEMENTS(fissati); k++)
		if (!strcmp(app, fissati[k].app)) return g_desktop_app_info_new(fissati[k].desktop);
	char *id = g_strconcat(app, ".desktop", NULL);
	GDesktopAppInfo *i = g_desktop_app_info_new(id);
	g_free(id);
	return i;
}

static char *nome_di(const char *app, const char *titolo) {
	GDesktopAppInfo *i = info_di(app);
	char *n = g_strdup(i ? g_app_info_get_display_name(G_APP_INFO(i)) : titolo ? titolo : "");
	if (i) g_object_unref(i);
	return n;
}

/* un programma come tessera colorata col suo simbolo bianco dentro, lato x lato */
static GtkWidget *tessera(const char *app, int lato) {
	GDesktopAppInfo *i = info_di(app);
	GIcon *icona = i ? g_app_info_get_icon(G_APP_INFO(i)) : NULL;
	const char *nome = icona && G_IS_THEMED_ICON(icona) ? g_themed_icon_get_names(G_THEMED_ICON(icona))[0]
		: "application-x-executable";
	char *simbolo = g_str_has_suffix(nome, "-symbolic") ? g_strdup(nome) : g_strconcat(nome, "-symbolic", NULL);
	GtkWidget *img = gtk_image_new_from_icon_name(simbolo, GTK_ICON_SIZE_BUTTON);
	gtk_image_set_pixel_size(GTK_IMAGE(img), lato * 11 / 20);
	GtkWidget *t = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_size_request(t, lato, lato);
	gtk_box_pack_start(GTK_BOX(t), img, TRUE, TRUE, 0);
	GtkStyleContext *s = gtk_widget_get_style_context(t);
	gtk_style_context_add_class(s, "tessera");
	for (guint k = 0; k < G_N_ELEMENTS(fissati); k++)
		if (app && !strcmp(app, fissati[k].app)) gtk_style_context_add_class(s, fissati[k].app);
	g_free(simbolo);
	if (i) g_object_unref(i);
	return t;
}

/* ---- le finestre aperte, da labwc ---- */

typedef struct {
	struct zwlr_foreign_toplevel_handle_v1 *h;
	char *titolo, *app;
	gboolean attiva, ridotta;
} Finestra;
static GList *finestre; /* in ordine di apertura */
static struct wl_seat *sedile;

static void porta_avanti(Finestra *f) {
	if (f->ridotta) zwlr_foreign_toplevel_handle_v1_unset_minimized(f->h);
	if (sedile) zwlr_foreign_toplevel_handle_v1_activate(f->h, sedile);
}

/* clic su una finestra della barra: se e' quella attiva si riduce, se no viene avanti */
static void clic_finestra(GtkButton *b, Finestra *f) {
	(void)b;
	if (f->attiva && !f->ridotta) zwlr_foreign_toplevel_handle_v1_set_minimized(f->h);
	else porta_avanti(f);
}

/* clic su un programma fissato o del dock: se e' aperto viene avanti la sua ultima finestra, se no parte */
static void clic_app(GtkButton *b, gpointer d) {
	(void)d;
	const char *app = g_object_get_data(G_OBJECT(b), "app");
	Finestra *ultima = NULL;
	for (GList *l = finestre; l; l = l->next) {
		Finestra *f = l->data;
		if (f->app && !strcmp(f->app, app)) ultima = f;
	}
	if (ultima) { porta_avanti(ultima); return; }
	GDesktopAppInfo *i = info_di(app);
	if (i) { g_app_info_launch(G_APP_INFO(i), NULL, NULL, NULL); g_object_unref(i); }
}

static GtkWidget *pulsante_app(const char *app, int lato, gboolean aperto) {
	GtkWidget *b = gtk_button_new();
	g_object_set_data_full(G_OBJECT(b), "app", g_strdup(app), g_free);
	char *n = nome_di(app, NULL);
	gtk_widget_set_tooltip_text(b, n);
	g_free(n);
	GtkWidget *dentro = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
	gtk_box_pack_start(GTK_BOX(dentro), tessera(app, lato), FALSE, FALSE, 0);
	if (dock) {
		GtkWidget *puntino = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_set_halign(puntino, GTK_ALIGN_CENTER);
		gtk_style_context_add_class(gtk_widget_get_style_context(puntino), aperto ? "puntino" : "senza-puntino");
		gtk_box_pack_start(GTK_BOX(dentro), puntino, FALSE, FALSE, 0);
	}
	gtk_container_add(GTK_CONTAINER(b), dentro);
	g_signal_connect(b, "clicked", G_CALLBACK(clic_app), NULL);
	return b;
}

static gboolean aperto(const char *app) {
	for (GList *l = finestre; l; l = l->next)
		if (((Finestra *)l->data)->app && !strcmp(((Finestra *)l->data)->app, app)) return TRUE;
	return FALSE;
}

/* rifa' i pezzi che dipendono dalle finestre: si chiama a ogni "done" di labwc */
static void ridisegna(void) {
	Finestra *a = NULL;
	for (GList *l = finestre; l; l = l->next) if (((Finestra *)l->data)->attiva) a = l->data;
	if (attivo) {
		char *n = a ? nome_di(a->app, a->titolo) : g_strdup("");
		gtk_label_set_text(GTK_LABEL(attivo), n);
		g_free(n);
	}
	if (compiti) {
		gtk_container_foreach(GTK_CONTAINER(compiti), (GtkCallback)gtk_widget_destroy, NULL);
		for (GList *l = finestre; l; l = l->next) {
			Finestra *f = l->data;
			GtkWidget *b = gtk_button_new(), *dentro = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
			GtkWidget *t = gtk_label_new(f->titolo && *f->titolo ? f->titolo : f->app);
			gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
			gtk_label_set_max_width_chars(GTK_LABEL(t), 18);
			gtk_box_pack_start(GTK_BOX(dentro), tessera(f->app, 22), FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(dentro), t, TRUE, TRUE, 0);
			gtk_container_add(GTK_CONTAINER(b), dentro);
			gtk_widget_set_tooltip_text(b, f->titolo);
			gtk_style_context_add_class(gtk_widget_get_style_context(b), "finestra");
			if (f == a && !f->ridotta) gtk_style_context_add_class(gtk_widget_get_style_context(b), "attiva");
			g_signal_connect(b, "clicked", G_CALLBACK(clic_finestra), f);
			gtk_box_pack_start(GTK_BOX(compiti), b, FALSE, FALSE, 0);
		}
		gtk_widget_show_all(compiti);
	}
	if (dock) {
		gtk_container_foreach(GTK_CONTAINER(dock), (GtkCallback)gtk_widget_destroy, NULL);
		GPtrArray *visti = g_ptr_array_new();
		for (guint k = 0; k < G_N_ELEMENTS(fissati); k++) {
			gtk_box_pack_start(GTK_BOX(dock), pulsante_app(fissati[k].app, 40, aperto(fissati[k].app)), FALSE, FALSE, 0);
			g_ptr_array_add(visti, (gpointer)fissati[k].app);
		}
		/* poi gli altri programmi aperti, una volta sola ciascuno */
		for (GList *l = finestre; l; l = l->next) {
			Finestra *f = l->data;
			gboolean gia = !f->app || !*f->app;
			for (guint k = 0; k < visti->len && !gia; k++) gia = !strcmp(f->app, g_ptr_array_index(visti, k));
			if (gia) continue;
			gtk_box_pack_start(GTK_BOX(dock), pulsante_app(f->app, 40, TRUE), FALSE, FALSE, 0);
			g_ptr_array_add(visti, f->app);
		}
		g_ptr_array_free(visti, TRUE);
		gtk_widget_show_all(dock);
	}
}

static void f_titolo(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *t) {
	(void)h;
	Finestra *f = d;
	g_free(f->titolo);
	f->titolo = g_strdup(t);
}

static void f_app(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *a) {
	(void)h;
	Finestra *f = d;
	g_free(f->app);
	f->app = g_strdup(a);
}

static void f_schermo(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {
	(void)d; (void)h; (void)o;
}

static void f_stato(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_array *stati) {
	(void)h;
	Finestra *f = d;
	uint32_t *s;
	f->attiva = f->ridotta = FALSE;
	wl_array_for_each(s, stati) {
		if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED) f->attiva = TRUE;
		if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED) f->ridotta = TRUE;
	}
}

static void f_fatto(void *d, struct zwlr_foreign_toplevel_handle_v1 *h) {
	(void)d; (void)h;
	ridisegna();
}

/* prima si rifanno i pulsanti (che puntano alla finestra), poi si libera */
static void f_chiusa(void *d, struct zwlr_foreign_toplevel_handle_v1 *h) {
	Finestra *f = d;
	finestre = g_list_remove(finestre, f);
	ridisegna();
	zwlr_foreign_toplevel_handle_v1_destroy(h);
	g_free(f->titolo); g_free(f->app); g_free(f);
}

static void f_genitore(void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct zwlr_foreign_toplevel_handle_v1 *p) {
	(void)d; (void)h; (void)p;
}

static const struct zwlr_foreign_toplevel_handle_v1_listener ascolta_finestra = {
	f_titolo, f_app, f_schermo, f_schermo, f_stato, f_fatto, f_chiusa, f_genitore,
};

static void nuova_finestra(void *d, struct zwlr_foreign_toplevel_manager_v1 *g, struct zwlr_foreign_toplevel_handle_v1 *h) {
	(void)d; (void)g;
	Finestra *f = g_new0(Finestra, 1);
	f->h = h;
	zwlr_foreign_toplevel_handle_v1_add_listener(h, &ascolta_finestra, f);
	finestre = g_list_append(finestre, f);
}

static void gestore_finito(void *d, struct zwlr_foreign_toplevel_manager_v1 *g) {
	(void)d; (void)g;
}

static const struct zwlr_foreign_toplevel_manager_v1_listener ascolta_gestore = {nuova_finestra, gestore_finito};

static void globale(void *d, struct wl_registry *r, uint32_t nome, const char *interfaccia, uint32_t versione) {
	(void)d;
	if (strcmp(interfaccia, zwlr_foreign_toplevel_manager_v1_interface.name)) return;
	struct zwlr_foreign_toplevel_manager_v1 *g =
		wl_registry_bind(r, nome, &zwlr_foreign_toplevel_manager_v1_interface, MIN(versione, 3));
	zwlr_foreign_toplevel_manager_v1_add_listener(g, &ascolta_gestore, NULL);
}

static void globale_tolto(void *d, struct wl_registry *r, uint32_t nome) {
	(void)d; (void)r; (void)nome;
}

static const struct wl_registry_listener ascolta_registro = {globale, globale_tolto};

/* gdk legge gia' gli eventi della connessione wayland: basta aggiungere i nostri ascoltatori */
static void ascolta_finestre(void) {
	GdkDisplay *schermo = gdk_display_get_default();
	if (!GDK_IS_WAYLAND_DISPLAY(schermo)) return;
	sedile = gdk_wayland_seat_get_wl_seat(gdk_display_get_default_seat(schermo));
	struct wl_registry *r = wl_display_get_registry(gdk_wayland_display_get_wl_display(schermo));
	wl_registry_add_listener(r, &ascolta_registro, NULL);
}

/* ---- orologio, rete, batteria ---- */

static gboolean aggiorna(gpointer dati) {
	(void)dati;
	GDateTime *ora = g_date_time_new_now_local();
	char *t = mac ? g_strdup_printf("%s %d %s %02d:%02d", giorni[g_date_time_get_day_of_week(ora) - 1],
			g_date_time_get_day_of_month(ora), mesi[g_date_time_get_month(ora) - 1],
			g_date_time_get_hour(ora), g_date_time_get_minute(ora))
		: g_date_time_format(ora, "%H:%M\n%d/%m/%Y");
	gtk_label_set_text(GTK_LABEL(orologio), t);
	g_free(t);
	g_date_time_unref(ora);

	/* rete: la prima interfaccia con un indirizzo ipv4, esclusa lo; senza fili se ha /sys/class/net/X/wireless */
	struct ifaddrs *ifa, *i;
	char indirizzo[INET_ADDRSTRLEN] = "";
	gboolean senza_fili = FALSE;
	if (getifaddrs(&ifa) == 0) {
		for (i = ifa; i; i = i->ifa_next) {
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK)) continue;
			inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, indirizzo, sizeof indirizzo);
			char *w = g_strdup_printf("/sys/class/net/%s/wireless", i->ifa_name);
			senza_fili = g_file_test(w, G_FILE_TEST_IS_DIR);
			g_free(w);
			break;
		}
		freeifaddrs(ifa);
	}
	gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_image(GTK_BUTTON(rete))),
		!*indirizzo ? "network-offline-symbolic" : senza_fili ? "network-wireless-signal-good-symbolic"
		: "network-wired-symbolic", GTK_ICON_SIZE_BUTTON);
	char *nota = *indirizzo ? g_strdup_printf("Rete collegata (%s)", indirizzo) : g_strdup("Nessuna rete");
	gtk_widget_set_tooltip_text(rete, nota);
	g_free(nota);

	/* batteria: la prima che c'e' */
	GDir *d = g_dir_open("/sys/class/power_supply", 0, NULL);
	const char *nome;
	gboolean trovata = FALSE;
	while (d && (nome = g_dir_read_name(d))) {
		char *p = g_strdup_printf("/sys/class/power_supply/%s/type", nome), *tipo = leggi(p);
		g_free(p);
		if (tipo && !strcmp(tipo, "Battery")) {
			p = g_strdup_printf("/sys/class/power_supply/%s/capacity", nome);
			char *carica = leggi(p);
			g_free(p);
			p = g_strdup_printf("/sys/class/power_supply/%s/status", nome);
			char *stato = leggi(p);
			g_free(p);
			int c = carica ? CLAMP(atoi(carica), 0, 100) : 50;
			char *icona = g_strdup_printf("battery-level-%d%s-symbolic", (c + 5) / 10 * 10,
				stato && !strcmp(stato, "Charging") ? "-charging" : "");
			gtk_image_set_from_icon_name(GTK_IMAGE(batteria_icona), icona, GTK_ICON_SIZE_BUTTON);
			char *testo = g_strdup_printf("%d%%", c);
			gtk_label_set_text(GTK_LABEL(batteria_testo), testo);
			g_free(testo); g_free(icona); g_free(carica); g_free(stato);
			trovata = TRUE;
		}
		g_free(tipo);
		if (trovata) break;
	}
	if (d) g_dir_close(d);
	gtk_widget_set_visible(batteria, trovata);

	/* i programmi in piu' che si rifanno dopo un aggiornamento (resurgo-programmi rifai): "stato frase".
	 * mentre lavora sempre, finito per dieci minuti */
	char *avviso = leggi("/run/resurgo-programmi/avviso"), *frase = avviso ? strchr(avviso, ' ') : NULL;
	GStatBuf st;
	gboolean vedi = frase && (g_str_has_prefix(avviso, "in-corso ") ||
		(g_stat("/run/resurgo-programmi/avviso", &st) == 0 && time(NULL) - st.st_mtime < 600));
	if (vedi) gtk_label_set_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(programmi))), frase + 1);
	gtk_widget_set_visible(programmi, vedi);
	g_free(avviso);
	return G_SOURCE_CONTINUE;
}

/* ---- il menu ---- */

static void chiudi_menu(void) {
	gtk_widget_hide(menu);
	if (ricerca) gtk_entry_set_text(GTK_ENTRY(ricerca), "");
}

static gboolean alterna_menu(gpointer dati) {
	(void)dati;
	if (gtk_widget_get_visible(menu)) {
		chiudi_menu();
	} else {
		gtk_widget_show_all(menu);
		gtk_widget_grab_focus(ricerca ? ricerca : elenco);
	}
	return G_SOURCE_CONTINUE;
}

/* SIGHUP: si riparte da capo, con lo stile appena scelto */
static gboolean riparti(gpointer dati) {
	(void)dati;
	execv("/proc/self/exe", argomenti);
	return G_SOURCE_CONTINUE;
}

static void lancia(const char *comando) {
	g_spawn_command_line_async(comando, NULL);
	chiudi_menu();
}

static void avvia_programma(GtkListBox *l, GtkListBoxRow *riga, gpointer dati) {
	(void)l; (void)dati;
	GAppInfo *app = g_object_get_data(G_OBJECT(riga), "app");
	if (app) g_app_info_launch(app, NULL, NULL, NULL);
	chiudi_menu();
}

static gboolean filtra(GtkListBoxRow *riga, gpointer dati) {
	(void)dati;
	const char *cerca = ricerca ? gtk_entry_get_text(GTK_ENTRY(ricerca)) : "";
	if (!*cerca) return TRUE;
	GAppInfo *app = g_object_get_data(G_OBJECT(riga), "app");
	char *nome = g_utf8_casefold(g_app_info_get_display_name(app), -1);
	char *chiave = g_utf8_casefold(cerca, -1);
	gboolean ok = strstr(nome, chiave) != NULL;
	g_free(nome); g_free(chiave);
	return ok;
}

static void ricerca_cambiata(GtkSearchEntry *e, gpointer dati) {
	(void)e; (void)dati;
	gtk_list_box_invalidate_filter(GTK_LIST_BOX(elenco));
}

/* invio nella ricerca: parte il primo programma visibile */
static void ricerca_invio(GtkEntry *e, gpointer dati) {
	(void)e; (void)dati;
	for (int n = 0;; n++) {
		GtkListBoxRow *riga = gtk_list_box_get_row_at_index(GTK_LIST_BOX(elenco), n);
		if (!riga) break;
		if (gtk_widget_get_child_visible(GTK_WIDGET(riga))) { avvia_programma(NULL, riga, NULL); return; }
	}
}

static gboolean tasto_menu(GtkWidget *w, GdkEventKey *ev, gpointer dati) {
	(void)w; (void)dati;
	if (ev->keyval == GDK_KEY_Escape) { chiudi_menu(); return TRUE; }
	return FALSE;
}

static gint per_nome(gconstpointer a, gconstpointer b) {
	return g_utf8_collate(g_app_info_get_display_name((GAppInfo *)a), g_app_info_get_display_name((GAppInfo *)b));
}

static void riempi_elenco(void) {
	GList *apps = g_list_sort(g_app_info_get_all(), per_nome);
	for (GList *a = apps; a; a = a->next) {
		GAppInfo *app = a->data;
		const char *id = g_app_info_get_id(app);
		gboolean nascosto = !g_app_info_should_show(app);
		for (int k = 0; nascosti[k] && id; k++) if (!strcmp(id, nascosti[k])) nascosto = TRUE;
		/* l'installazione solo quando resurgo gira dalla chiavetta, da un file o dalla rete */
		if (id && !strcmp(id, "resurgo-installa.desktop") && !dal_vivo()) nascosto = TRUE;
		/* solo internet: il menu ridotto */
		if (web && (!id || (strcmp(id, "favilla.desktop") && strcmp(id, "resurgo-impostazioni.desktop")))) nascosto = TRUE;
		if (nascosto) continue;
		GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		GtkWidget *nome = gtk_label_new(g_app_info_get_display_name(app));
		gtk_label_set_xalign(GTK_LABEL(nome), 0);
		gtk_label_set_ellipsize(GTK_LABEL(nome), PANGO_ELLIPSIZE_END);
		char *app_id = g_strdup(id ? id : "");
		if (g_str_has_suffix(app_id, ".desktop")) app_id[strlen(app_id) - 8] = 0;
		/* la tessera prende i colori dei fissati dal loro app_id: qui il nome del .desktop */
		for (guint k = 0; k < G_N_ELEMENTS(fissati); k++)
			if (id && !strcmp(id, fissati[k].desktop)) { g_free(app_id); app_id = g_strdup(fissati[k].app); }
		gtk_box_pack_start(GTK_BOX(riga), tessera(app_id, 28), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(riga), nome, TRUE, TRUE, 0);
		g_free(app_id);
		GtkWidget *r = gtk_list_box_row_new();
		gtk_container_add(GTK_CONTAINER(r), riga);
		g_object_set_data_full(G_OBJECT(r), "app", g_object_ref(app), g_object_unref);
		gtk_list_box_insert(GTK_LIST_BOX(elenco), r, -1);
	}
	g_list_free_full(apps, g_object_unref);
}

static GtkWidget *pulsante(const char *testo, const char *comando) {
	GtkWidget *b = gtk_button_new_with_label(testo);
	g_signal_connect_swapped(b, "clicked", G_CALLBACK(lancia), (gpointer)comando);
	return b;
}

static void crea_menu(void) {
	menu = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_layer_init_for_window(GTK_WINDOW(menu));
	gtk_layer_set_layer(GTK_WINDOW(menu), GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_set_anchor(GTK_WINDOW(menu), mac ? GTK_LAYER_SHELL_EDGE_TOP : GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_layer_set_anchor(GTK_WINDOW(menu), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
	gtk_layer_set_keyboard_mode(GTK_WINDOW(menu), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
	gtk_style_context_add_class(gtk_widget_get_style_context(menu), "resurgo-menu");
	g_signal_connect(menu, "key-press-event", G_CALLBACK(tasto_menu), NULL);

	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	if (!web) {
		ricerca = gtk_search_entry_new();
		gtk_entry_set_placeholder_text(GTK_ENTRY(ricerca), "Cerca un programma");
		g_signal_connect(ricerca, "search-changed", G_CALLBACK(ricerca_cambiata), NULL);
		g_signal_connect(ricerca, "activate", G_CALLBACK(ricerca_invio), NULL);
		gtk_widget_set_margin_start(ricerca, 12);
		gtk_widget_set_margin_end(ricerca, 12);
		gtk_widget_set_margin_top(ricerca, 12);
		gtk_widget_set_margin_bottom(ricerca, 8);
		gtk_box_pack_start(GTK_BOX(scatola), ricerca, FALSE, FALSE, 0);
	}

	elenco = gtk_list_box_new();
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(elenco), TRUE);
	gtk_list_box_set_filter_func(GTK_LIST_BOX(elenco), filtra, NULL, NULL);
	g_signal_connect(elenco, "row-activated", G_CALLBACK(avvia_programma), NULL);
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(elenco), GTK_SELECTION_NONE);
	riempi_elenco();
	GtkWidget *scorri = elenco;
	if (web) {
		/* il menu ridotto: due righe, niente da scorrere */
		gtk_widget_set_size_request(elenco, 240, -1);
		gtk_widget_set_margin_top(elenco, 6);
	} else {
		/* le finestre del pannello prendono la misura naturale: l'elenco deve chiedere la sua altezza.
		 * 340 x 320 sta comodo anche a 1024x600 sopra la barra */
		scorri = gtk_scrolled_window_new(NULL, NULL);
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
		gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scorri), 320);
		gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(scorri), 340);
		gtk_container_add(GTK_CONTAINER(scorri), elenco);
	}
	gtk_widget_set_margin_start(scorri, 6);
	gtk_widget_set_margin_end(scorri, 6);
	gtk_box_pack_start(GTK_BOX(scatola), scorri, TRUE, TRUE, 0);

	GtkWidget *fondo = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_style_context_add_class(gtk_widget_get_style_context(fondo), "fondo");
	if (!web) {
		gtk_box_pack_start(GTK_BOX(fondo), pulsante("Impostazioni", "resurgo-impostazioni"), FALSE, FALSE, 0);
		gtk_box_pack_end(GTK_BOX(fondo), pulsante("Spegni", "doas -n /sbin/poweroff"), FALSE, FALSE, 0);
		gtk_box_pack_end(GTK_BOX(fondo), pulsante("Riavvia", "doas -n /sbin/reboot"), FALSE, FALSE, 0);
	} else {
		gtk_box_pack_start(GTK_BOX(fondo), pulsante("Spegni", "doas -n /sbin/poweroff"), FALSE, FALSE, 0);
	}
	gtk_box_pack_start(GTK_BOX(scatola), fondo, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(menu), scatola);
}

/* ---- la barra e il dock ---- */

static GtkWidget *finestra_shell(gboolean in_alto, int alto) {
	GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_layer_init_for_window(GTK_WINDOW(w));
	gtk_layer_set_layer(GTK_WINDOW(w), GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_set_anchor(GTK_WINDOW(w), in_alto ? GTK_LAYER_SHELL_EDGE_TOP : GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_layer_set_anchor(GTK_WINDOW(w), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
	gtk_layer_set_anchor(GTK_WINDOW(w), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
	gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(w));
	gtk_style_context_add_class(gtk_widget_get_style_context(w), "resurgo-pannello");
	gtk_style_context_add_class(gtk_widget_get_style_context(w), in_alto ? "in-alto" : "in-basso");
	gtk_widget_set_size_request(w, -1, alto);
	return w;
}

static GtkWidget *la_r(int lato) {
	GtkWidget *r = gtk_button_new();
	GdkPixbuf *logo = gdk_pixbuf_new_from_file_at_size("/usr/share/resurgo/r.svg", lato, lato, NULL);
	gtk_button_set_image(GTK_BUTTON(r), logo ? gtk_image_new_from_pixbuf(logo) : gtk_label_new("r"));
	gtk_widget_set_tooltip_text(r, "Programmi (tasto Super)");
	gtk_style_context_add_class(gtk_widget_get_style_context(r), "la-r");
	g_signal_connect_swapped(r, "clicked", G_CALLBACK(alterna_menu), NULL);
	return r;
}

/* a destra: rete, batteria, orologio */
static void stato(GtkWidget *scatola) {
	orologio = gtk_label_new("");
	gtk_label_set_justify(GTK_LABEL(orologio), GTK_JUSTIFY_CENTER);
	gtk_style_context_add_class(gtk_widget_get_style_context(orologio), "orologio");
	rete = gtk_button_new();
	gtk_button_set_image(GTK_BUTTON(rete), gtk_image_new());
	g_signal_connect_swapped(rete, "clicked", G_CALLBACK(lancia), (gpointer)"resurgo-impostazioni rete");
	batteria = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	batteria_icona = gtk_image_new();
	batteria_testo = gtk_label_new("");
	gtk_box_pack_start(GTK_BOX(batteria), batteria_icona, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(batteria), batteria_testo, FALSE, FALSE, 0);
	programmi = gtk_button_new_with_label("");
	gtk_widget_set_no_show_all(programmi, TRUE);
	g_signal_connect_swapped(programmi, "clicked", G_CALLBACK(lancia), (gpointer)"resurgo-impostazioni programmi");
	gtk_box_pack_end(GTK_BOX(scatola), orologio, FALSE, FALSE, 8);
	gtk_box_pack_end(GTK_BOX(scatola), batteria, FALSE, FALSE, 6);
	gtk_box_pack_end(GTK_BOX(scatola), rete, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(scatola), programmi, FALSE, FALSE, 4);
}

static void barra_windows(void) {
	GtkWidget *barra = finestra_shell(FALSE, 42);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 3);
	gtk_box_pack_start(GTK_BOX(scatola), la_r(22), FALSE, FALSE, 0);
	if (!web) {
		/* sembra un campo di ricerca, ma la barra non prende la tastiera: apre il menu con la ricerca */
		GtkWidget *cerca = gtk_button_new(), *dentro = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_box_pack_start(GTK_BOX(dentro), gtk_image_new_from_icon_name("system-search-symbolic", GTK_ICON_SIZE_BUTTON), FALSE, FALSE, 0);
		GtkWidget *t = gtk_label_new("Cerca");
		gtk_label_set_xalign(GTK_LABEL(t), 0);
		gtk_box_pack_start(GTK_BOX(dentro), t, TRUE, TRUE, 0);
		gtk_container_add(GTK_CONTAINER(cerca), dentro);
		gtk_widget_set_size_request(cerca, 200, -1);
		gtk_style_context_add_class(gtk_widget_get_style_context(cerca), "cerca");
		g_signal_connect_swapped(cerca, "clicked", G_CALLBACK(alterna_menu), NULL);
		gtk_box_pack_start(GTK_BOX(scatola), cerca, FALSE, FALSE, 4);
		for (guint k = 0; k < G_N_ELEMENTS(fissati); k++)
			gtk_box_pack_start(GTK_BOX(scatola), pulsante_app(fissati[k].app, 26, FALSE), FALSE, FALSE, 0);
		compiti = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
		gtk_box_pack_start(GTK_BOX(scatola), compiti, TRUE, TRUE, 8);
	}
	stato(scatola);
	gtk_container_add(GTK_CONTAINER(barra), scatola);
	gtk_widget_show_all(barra);
}

static void barra_mac(void) {
	GtkWidget *barra = finestra_shell(TRUE, 26);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_box_pack_start(GTK_BOX(scatola), la_r(16), FALSE, FALSE, 4);
	attivo = gtk_label_new("");
	gtk_style_context_add_class(gtk_widget_get_style_context(attivo), "programma");
	gtk_label_set_ellipsize(GTK_LABEL(attivo), PANGO_ELLIPSIZE_END);
	gtk_box_pack_start(GTK_BOX(scatola), attivo, FALSE, FALSE, 6);
	stato(scatola);
	gtk_container_add(GTK_CONTAINER(barra), scatola);
	gtk_widget_show_all(barra);
	if (web) return;

	/* il dock: una finestra a parte, in basso al centro, con gli angoli tondi (serve la trasparenza) */
	GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_layer_init_for_window(GTK_WINDOW(w));
	gtk_layer_set_layer(GTK_WINDOW(w), GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_set_anchor(GTK_WINDOW(w), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_layer_set_margin(GTK_WINDOW(w), GTK_LAYER_SHELL_EDGE_BOTTOM, 6);
	gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(w));
	GdkVisual *v = gdk_screen_get_rgba_visual(gtk_widget_get_screen(w));
	if (v) gtk_widget_set_visual(w, v);
	gtk_style_context_add_class(gtk_widget_get_style_context(w), "resurgo-dock");
	dock = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
	gtk_style_context_add_class(gtk_widget_get_style_context(dock), "dock");
	gtk_container_add(GTK_CONTAINER(w), dock);
	ridisegna();
	gtk_widget_show_all(w);
}

int main(int argc, char **argv) {
	argomenti = argv;
	gtk_init(&argc, &argv);
	aspetto_leggi(&mac, &web);

	if (mac) barra_mac(); else barra_windows();
	crea_menu();
	ascolta_finestre();
	aggiorna(NULL);
	g_timeout_add_seconds(10, aggiorna, NULL);
	g_unix_signal_add(SIGUSR1, alterna_menu, NULL);
	g_unix_signal_add(SIGHUP, riparti, NULL);
	gtk_main();
	return 0;
}
