/*
 * resurgo-pannello: la barra, il menu dei programmi e, nello stile mac, il dock.
 * lo stile lo legge da ~/.config/resurgo/aspetto (vedi aspetto.h e resurgo-aspetto):
 *   windows: barra in basso alta 42: la r (menu), "Cerca" (menu con la ricerca), i programmi fissati,
 *            le finestre aperte; a destra rete, volume, batteria se c'e', ora e data su due righe.
 *   mac: barra in alto alta 26 con la r, il programma attivo, rete, volume, batteria, orologio;
 *        dock in basso al centro coi programmi fissati e quelli aperti (puntino sotto quelli aperti).
 *   solo internet (modo=web): la r apre il lanciatore, con una ricerca (app, file della casa, web) e le app
 *        in griglia; nella barra (windows) o nel dock (mac) le app fissate e quelle aperte, col puntino.
 * le app fissate si scelgono col tasto destro e stanno in ~/.config/resurgo/fissati (fissati-web nel modo web).
 * le finestre aperte arrivano da labwc col protocollo wlr-foreign-toplevel-management.
 * il menu si apre col tasto Super (labwc manda SIGUSR1, vedi labwc/rc.xml); SIGHUP fa ripartire il pannello
 * da capo (lo manda resurgo-aspetto quando cambia lo stile).
 * il volume e' quello dell'uscita in uso di pipewire, con wpctl; SIGUSR2 lo fa rileggere (i tasti del volume).
 * a batteria, dopo i minuti scelti senza usarlo, sospende (resurgo-sospendi via doas); Sospendi anche nel menu.
 * il blocco dello schermo (swaylock), se c'e' una password e lo si sceglie nelle impostazioni: dopo i minuti senza
 * usarlo (blocca_dopo= in ~/.config/resurgo/energia) e prima di sospendere (resurgo-sospendi manda SIGRTMIN).
 * chiavette e dischi esterni: li monta resurgo-dispositivi (da udev) e li scrive in /run/resurgo-dispositivi;
 * qui l'icona del disco con Apri e Togli in sicurezza, e un disco nuovo si apre da solo in File.
 * se e' il disco della copia di sicurezza (Impostazioni), la copia parte da sola (resurgo-copia).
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
#include <glob.h>
#include <signal.h>
#include <sys/statvfs.h>
#include "finestre-protocollo.h"
#include "inattivo-protocollo.h"
#include "dal-vivo.h"
#include "lingua.h"
#include "aspetto.h"

static gboolean mac, web;
static char **argomenti;
static GtkWidget *menu, *ricerca, *elenco, *orologio, *rete, *batteria, *batteria_icona, *batteria_testo, *programmi, *portale, *disco;
static gboolean portale_visto;
static GtkWidget *dischi;
/* windows: i fissati e le finestre (fissi, compiti); mac: il dock e il nome del programma attivo.
 * nel modo web anche la barra windows ha un dock, coi puntini */
static GtkWidget *fissi, *compiti, *dock, *attivo;
static int lato_dock = 40;
static GtkWidget *griglia, *risultati; /* il lanciatore del modo web */
static GtkWidget *volume, *volume_finestra, *volume_scala, *volume_muto;

/* i programmi che non vanno nel menu: le varianti di foot (c'e' gia' "Terminale"), pcmanfm col suo nome
 * (c'e' "File") e le sue preferenze, gli strumenti che arrivano con webkit e labwc */
static const char *nascosti[] = {"foot.desktop", "footclient.desktop", "foot-server.desktop",
	"pcmanfm.desktop", "pcmanfm-desktop-pref.desktop", "libfm-pref-apps.desktop", "lxshortcut.desktop",
	"gcr-viewer.desktop", "gcr-prompter.desktop", "org.freedesktop.Xwayland.desktop", NULL};

/* i programmi col nome della finestra (app_id) diverso dal .desktop. per gli altri, app web comprese
 * (resurgo-web-ID), l'app_id e' il nome del .desktop */
static const struct { const char *desktop, *app; } noti[] = {
	{"favilla.desktop", "favilla"},
	{"resurgo-file.desktop", "pcmanfm"},
	{"resurgo-terminale.desktop", "foot"},
};
#define PREFISSO_WEB "resurgo-web-"

/* i fissati nella barra e nel dock, per app_id, in ordine. senza il file, quelli di partenza */
static GPtrArray *fissati;
static const char *fissati_completo[] = {"favilla", "pcmanfm", "foot", NULL};
static const char *fissati_web[] = {"favilla", PREFISSO_WEB "documenti", PREFISSO_WEB "mappe", "pcmanfm", NULL};

/* i giorni e i mesi corti dell'orologio (stile mac), una frase sola per lingua: si dividono agli spazi */
static char **giorni, **mesi;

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
	for (guint k = 0; k < G_N_ELEMENTS(noti); k++)
		if (!strcmp(app, noti[k].app)) return g_desktop_app_info_new(noti[k].desktop);
	char *id = g_strconcat(app, ".desktop", NULL);
	GDesktopAppInfo *i = g_desktop_app_info_new(id);
	/* un'app web appena aggiunta da favilla: gio puo' non averla ancora vista */
	if (!i && g_str_has_prefix(app, PREFISSO_WEB)) {
		char *f = g_build_filename(g_get_user_data_dir(), "applications", id, NULL);
		i = g_desktop_app_info_new_from_filename(f);
		g_free(f);
	}
	g_free(id);
	return i;
}

/* da un .desktop all'app_id delle sue finestre */
static char *app_di(GAppInfo *info) {
	const char *id = g_app_info_get_id(info);
	if (!id) return g_strdup("");
	for (guint k = 0; k < G_N_ELEMENTS(noti); k++) if (!strcmp(id, noti[k].desktop)) return g_strdup(noti[k].app);
	return g_str_has_suffix(id, ".desktop") ? g_strndup(id, strlen(id) - 8) : g_strdup(id);
}

static char *file_fissati(void) {
	return g_build_filename(g_get_user_config_dir(), "resurgo", web ? "fissati-web" : "fissati", NULL);
}

static void leggi_fissati(void) {
	char *f = file_fissati(), *testo = NULL;
	fissati = g_ptr_array_new_with_free_func(g_free);
	if (g_file_get_contents(f, &testo, NULL, NULL)) {
		char **righe = g_strsplit(testo, "\n", -1);
		for (int k = 0; righe[k]; k++)
			if (*righe[k] && !strchr(righe[k], '/')) g_ptr_array_add(fissati, g_strdup(righe[k]));
		g_strfreev(righe);
	} else {
		for (const char **a = web ? fissati_web : fissati_completo; *a; a++) g_ptr_array_add(fissati, g_strdup(*a));
	}
	g_free(testo);
	g_free(f);
}

static int posto_fissato(const char *app) {
	for (guint k = 0; k < fissati->len; k++) if (!strcmp(app, g_ptr_array_index(fissati, k))) return k;
	return -1;
}

static void ridisegna(void);

static void fissa(const char *app, gboolean si) {
	int k = posto_fissato(app);
	if (si && k < 0) g_ptr_array_add(fissati, g_strdup(app));
	if (!si && k >= 0) g_ptr_array_remove_index(fissati, k);
	GString *t = g_string_new(NULL);
	for (guint i = 0; i < fissati->len; i++) g_string_append_printf(t, "%s\n", (char *)g_ptr_array_index(fissati, i));
	char *f = file_fissati(), *dir = g_path_get_dirname(f);
	g_mkdir_with_parents(dir, 0700);
	g_file_set_contents(f, t->str, -1, NULL);
	g_free(dir); g_free(f);
	g_string_free(t, TRUE);
	ridisegna();
}

static char *nome_di(const char *app, const char *titolo) {
	GDesktopAppInfo *i = info_di(app);
	char *n = g_strdup(i ? g_app_info_get_display_name(G_APP_INFO(i)) : titolo ? titolo : "");
	if (i) g_object_unref(i);
	return n;
}

/* un programma come tessera colorata col suo simbolo bianco dentro, lato x lato.
 * le app web hanno un'icona loro (un file): quella, della stessa misura */
static GHashTable *icone_lette; /* "lato percorso" -> GdkPixbuf: la barra si ridisegna spesso, i file non si rileggono */

static GtkWidget *tessera(const char *app, int lato) {
	GDesktopAppInfo *i = info_di(app);
	GIcon *icona = i ? g_app_info_get_icon(G_APP_INFO(i)) : NULL;
	if (icona && G_IS_FILE_ICON(icona)) {
		char *f = g_file_get_path(g_file_icon_get_file(G_FILE_ICON(icona))), *chiave = g_strdup_printf("%d %s", lato, f);
		if (!icone_lette) icone_lette = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
		GdkPixbuf *p = g_hash_table_lookup(icone_lette, chiave);
		if (p) g_object_ref(p);
		else if (f && (p = gdk_pixbuf_new_from_file_at_size(f, lato, lato, NULL)))
			g_hash_table_insert(icone_lette, g_strdup(chiave), g_object_ref(p));
		g_free(chiave);
		g_free(f);
		g_object_unref(i);
		if (p) {
			GtkWidget *img = gtk_image_new_from_pixbuf(p);
			g_object_unref(p);
			gtk_widget_set_size_request(img, lato, lato);
			return img;
		}
		i = NULL;
		icona = NULL;
	}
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
	for (guint k = 0; k < G_N_ELEMENTS(noti); k++)
		if (app && !strcmp(app, noti[k].app)) gtk_style_context_add_class(s, noti[k].app);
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

/* ---- il menu col tasto destro su un'app: fissarla, toglierla dalla barra, rimuoverla (solo le app web) ---- */

static GtkWidget *menu_tasto;
static void griglia_riempi(void);

static void voce_fissa(GtkMenuItem *v, gpointer d) {
	(void)d;
	const char *app = g_object_get_data(G_OBJECT(v), "app");
	fissa(app, posto_fissato(app) < 0);
}

/* un'app web della persona si cancella (con la sua icona); una di partenza si nasconde con Hidden=true */
static void voce_rimuovi(GtkMenuItem *v, gpointer d) {
	(void)d;
	const char *app = g_object_get_data(G_OBJECT(v), "app"), *id = app + strlen(PREFISSO_WEB);
	for (const char *c = id; *c; c++) if (!g_ascii_islower(*c) && !g_ascii_isdigit(*c) && *c != '-') return;
	char *nome = g_strconcat(app, ".desktop", NULL);
	char *mio = g_build_filename(g_get_user_data_dir(), "applications", nome, NULL);
	char *sistema = g_build_filename("/usr/share/applications", nome, NULL);
	char *icona = g_strdup_printf("%s/resurgo/app/%s.png", g_get_user_data_dir(), id);
	if (g_file_test(sistema, G_FILE_TEST_EXISTS)) {
		char *dir = g_path_get_dirname(mio);
		g_mkdir_with_parents(dir, 0700);
		g_file_set_contents(mio, "[Desktop Entry]\nType=Application\nName=App tolta\nHidden=true\n", -1, NULL);
		g_free(dir);
	} else {
		g_unlink(mio);
		g_unlink(icona);
	}
	g_free(nome); g_free(mio); g_free(sistema); g_free(icona);
	if (posto_fissato(app) >= 0) fissa(app, FALSE);
	griglia_riempi();
}

static void voce(GtkWidget *m, const char *testo, const char *app, GCallback cosa) {
	GtkWidget *v = gtk_menu_item_new_with_label(testo);
	g_object_set_data_full(G_OBJECT(v), "app", g_strdup(app), g_free);
	g_signal_connect(v, "activate", cosa, NULL);
	gtk_menu_shell_append(GTK_MENU_SHELL(m), v);
}

static void menu_app(GtkWidget *w, GdkEvent *ev) {
	const char *app = g_object_get_data(G_OBJECT(w), "app");
	if (!app || !*app) return;
	if (menu_tasto) gtk_widget_destroy(menu_tasto);
	menu_tasto = gtk_menu_new();
	voce(menu_tasto, posto_fissato(app) < 0 ? _("Fissa nella barra") : _("Togli dalla barra"), app, G_CALLBACK(voce_fissa));
	if (g_str_has_prefix(app, PREFISSO_WEB)) voce(menu_tasto, _("Rimuovi app"), app, G_CALLBACK(voce_rimuovi));
	gtk_widget_show_all(menu_tasto);
	if (ev) gtk_menu_popup_at_pointer(GTK_MENU(menu_tasto), ev);
	else gtk_menu_popup_at_widget(GTK_MENU(menu_tasto), w, GDK_GRAVITY_CENTER, GDK_GRAVITY_NORTH_WEST, NULL);
}

static gboolean clic_destro(GtkWidget *w, GdkEventButton *ev, gpointer d) {
	(void)d;
	if (ev->type != GDK_BUTTON_PRESS || ev->button != GDK_BUTTON_SECONDARY) return FALSE;
	menu_app(w, (GdkEvent *)ev);
	return TRUE;
}

/* il tasto Menu o Maiusc+F10 sul pulsante a fuoco */
static gboolean tasto_menu_app(GtkWidget *w, gpointer d) {
	(void)d;
	menu_app(w, NULL);
	return TRUE;
}

static void col_tasto_destro(GtkWidget *b, const char *app) {
	g_object_set_data_full(G_OBJECT(b), "app", g_strdup(app), g_free);
	g_signal_connect(b, "button-press-event", G_CALLBACK(clic_destro), NULL);
	g_signal_connect(b, "popup-menu", G_CALLBACK(tasto_menu_app), NULL);
}

/* puntino: -1 nessuno (barra windows), 0 chiuso, 1 aperto */
static GtkWidget *pulsante_app(const char *app, int lato, int puntino) {
	GtkWidget *b = gtk_button_new();
	col_tasto_destro(b, app);
	char *n = nome_di(app, NULL);
	gtk_widget_set_tooltip_text(b, n);
	g_free(n);
	GtkWidget *dentro = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
	gtk_box_pack_start(GTK_BOX(dentro), tessera(app, lato), FALSE, FALSE, 0);
	if (puntino >= 0) {
		GtkWidget *p = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_set_halign(p, GTK_ALIGN_CENTER);
		gtk_style_context_add_class(gtk_widget_get_style_context(p), puntino ? "puntino" : "senza-puntino");
		gtk_box_pack_start(GTK_BOX(dentro), p, FALSE, FALSE, 0);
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
	if (fissi) {
		gtk_container_foreach(GTK_CONTAINER(fissi), (GtkCallback)gtk_widget_destroy, NULL);
		for (guint k = 0; k < fissati->len; k++)
			gtk_box_pack_start(GTK_BOX(fissi), pulsante_app(g_ptr_array_index(fissati, k), 26, -1), FALSE, FALSE, 0);
		gtk_widget_show_all(fissi);
	}
	if (dock) {
		gtk_container_foreach(GTK_CONTAINER(dock), (GtkCallback)gtk_widget_destroy, NULL);
		GPtrArray *visti = g_ptr_array_new();
		for (guint k = 0; k < fissati->len; k++) {
			const char *app = g_ptr_array_index(fissati, k);
			gtk_box_pack_start(GTK_BOX(dock), pulsante_app(app, lato_dock, aperto(app)), FALSE, FALSE, 0);
			g_ptr_array_add(visti, (gpointer)app);
		}
		/* poi gli altri programmi aperti, una volta sola ciascuno */
		for (GList *l = finestre; l; l = l->next) {
			Finestra *f = l->data;
			gboolean gia = !f->app || !*f->app;
			for (guint k = 0; k < visti->len && !gia; k++) gia = !strcmp(f->app, g_ptr_array_index(visti, k));
			if (gia) continue;
			gtk_box_pack_start(GTK_BOX(dock), pulsante_app(f->app, lato_dock, 1), FALSE, FALSE, 0);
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

static struct ext_idle_notifier_v1 *inattivita;

static void globale(void *d, struct wl_registry *r, uint32_t nome, const char *interfaccia, uint32_t versione) {
	(void)d;
	if (!strcmp(interfaccia, ext_idle_notifier_v1_interface.name)) {
		inattivita = wl_registry_bind(r, nome, &ext_idle_notifier_v1_interface, 1);
		return;
	}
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

/* ---- sospendere quando nessuno lo usa, solo a batteria ----
 * labwc dice quando nessuno tocca tastiera e mouse da N minuti (ext-idle-notify, che rispetta i programmi che
 * chiedono di restare svegli). i minuti stanno in ~/.config/resurgo/energia (inattivo=, 0 mai, senza la riga 15),
 * scelti nelle impostazioni: li rilegge l'orologio ogni 10 s. se in quel momento si e' attaccati alla corrente o
 * sta suonando qualcosa, si riprova ogni minuto finche' nessuno lo tocca */
static struct ext_idle_notification_v1 *notifica;
static int minuti_inattivo = -1;
static guint riprova;

/* a batteria: una batteria del computer che si scarica (non quella del mouse senza fili, scope Device) */
static gboolean a_batteria(void) {
	GDir *d = g_dir_open("/sys/class/power_supply", 0, NULL);
	const char *nome;
	gboolean si = FALSE;
	while (d && !si && (nome = g_dir_read_name(d))) {
		char *p = g_strdup_printf("/sys/class/power_supply/%s/status", nome), *stato = leggi(p);
		g_free(p);
		p = g_strdup_printf("/sys/class/power_supply/%s/scope", nome);
		char *scope = leggi(p);
		si = stato && !strcmp(stato, "Discharging") && !(scope && !strcmp(scope, "Device"));
		g_free(p); g_free(stato); g_free(scope);
	}
	if (d) g_dir_close(d);
	return si;
}

/* qualcosa che suona: pipewire tiene la scheda aperta (RUNNING) solo mentre suona, musica o video */
/* ponytail: le cuffie bluetooth non aprono la scheda alsa, con quelle si sospende anche mentre suona; per
 * contarle servirebbe chiedere a pipewire (wpctl status) ogni minuto */
static gboolean suona(void) {
	glob_t g;
	gboolean si = FALSE;
	if (glob("/proc/asound/card*/pcm*p/sub*/status", 0, NULL, &g) == 0) {
		for (size_t k = 0; k < g.gl_pathc && !si; k++) {
			char *s = leggi(g.gl_pathv[k]);
			si = s && strstr(s, "RUNNING");
			g_free(s);
		}
		globfree(&g);
	}
	return si;
}

static gboolean prova_a_sospendere(gpointer dati) {
	(void)dati;
	if (!a_batteria() || suona()) return G_SOURCE_CONTINUE;
	g_spawn_command_line_async("doas -n /usr/sbin/resurgo-sospendi", NULL);
	riprova = 0;
	return G_SOURCE_REMOVE;
}

static void inattivo(void *d, struct ext_idle_notification_v1 *n) {
	(void)d; (void)n;
	if (!riprova && prova_a_sospendere(NULL)) riprova = g_timeout_add_seconds(60, prova_a_sospendere, NULL);
}

static void di_nuovo_attivo(void *d, struct ext_idle_notification_v1 *n) {
	(void)d; (void)n;
	if (riprova) g_source_remove(riprova);
	riprova = 0;
}

static const struct ext_idle_notification_v1_listener ascolta_inattivo = {inattivo, di_nuovo_attivo};

/* ---- bloccare lo schermo: swaylock (swaylock-shadow, senza pam: legge /etc/shadow col gruppo shadow) ----
 * solo se c'e' una password (la mette resurgo-password-utente), se no non si sbloccherebbe piu' */
static GPid blocco;
static struct ext_idle_notification_v1 *notifica_blocco;
static int minuti_blocco = -1;
static int segnale_blocco[2] = {-1, -1};

static void sbloccato(GPid pid, gint stato, gpointer d) {
	(void)stato; (void)d;
	g_spawn_close_pid(pid);
	blocco = 0;
}

static void blocca(void) {
	if (blocco || !g_file_test("/var/lib/resurgo/password-utente", G_FILE_TEST_EXISTS)) return;
	/* -e: Invio senza niente non conta come tentativo; il cerchio sempre visibile dice che si scrive la password */
	char *argv[] = {"swaylock", "-e", "--indicator-idle-visible", "-c", "2e3436", NULL};
	if (g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &blocco, NULL))
		g_child_watch_add(blocco, sbloccato, NULL);
	else blocco = 0;
}

/* SIGRTMIN (resurgo-sospendi): g_unix_signal_add non lo prende, passa da una pipe */
static void segnale_arrivato(int n) {
	(void)n;
	if (write(segnale_blocco[1], "b", 1) < 0) return;
}

static gboolean segnale_letto(gint fd, GIOCondition c, gpointer d) {
	(void)c; (void)d;
	char b[16];
	if (read(fd, b, sizeof b) > 0) blocca();
	return G_SOURCE_CONTINUE;
}

static void blocco_inattivo(void *d, struct ext_idle_notification_v1 *n) { (void)d; (void)n; blocca(); }
static void blocco_attivo(void *d, struct ext_idle_notification_v1 *n) { (void)d; (void)n; }
static const struct ext_idle_notification_v1_listener ascolta_blocco = {blocco_inattivo, blocco_attivo};

/* un numero dal file energia (riga "chiave=N"), o quello di partenza */
static int energia_numero(const char *t, const char *chiave, int partenza) {
	char *r = t ? strstr(t, chiave) : NULL;
	return r ? atoi(r + strlen(chiave)) : partenza;
}

static void inattivo_leggi(void) {
	if (!inattivita || !sedile) return;
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "energia", NULL), *t = leggi(f);
	int m = energia_numero(t, "inattivo=", 15), b = energia_numero(t, "blocca_dopo=", 0);
	g_free(f); g_free(t);
	if (b != minuti_blocco) {
		minuti_blocco = b;
		if (notifica_blocco) ext_idle_notification_v1_destroy(notifica_blocco);
		notifica_blocco = NULL;
		if (b > 0) {
			notifica_blocco = ext_idle_notifier_v1_get_idle_notification(inattivita, b * 60000, sedile);
			ext_idle_notification_v1_add_listener(notifica_blocco, &ascolta_blocco, NULL);
		}
	}
	if (m == minuti_inattivo) return;
	minuti_inattivo = m;
	di_nuovo_attivo(NULL, NULL);
	if (notifica) ext_idle_notification_v1_destroy(notifica);
	notifica = NULL;
	if (m <= 0) return;
	notifica = ext_idle_notifier_v1_get_idle_notification(inattivita, m * 60000, sedile);
	ext_idle_notification_v1_add_listener(notifica, &ascolta_inattivo, NULL);
}

/* ---- il volume: wpctl sull'uscita in uso di pipewire. l'altoparlante apre una finestrella col cursore e Muto ---- */

static gboolean volume_fermo; /* il cursore e Muto si spostano da qui: niente comandi */
static guint volume_attesa;

/* l'icona e il suggerimento, da cursore e Muto */
static void volume_icona(void) {
	int v = gtk_range_get_value(GTK_RANGE(volume_scala));
	gboolean muto = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(volume_muto));
	gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_image(GTK_BUTTON(volume))),
		muto || !v ? "audio-volume-muted-symbolic" : v < 34 ? "audio-volume-low-symbolic"
		: v < 67 ? "audio-volume-medium-symbolic" : "audio-volume-high-symbolic", GTK_ICON_SIZE_BUTTON);
	char *nota = muto ? g_strdup(_("Volume: muto")) : g_strdup_printf(_("Volume: %d%%"), v);
	gtk_widget_set_tooltip_text(volume, nota);
	g_free(nota);
}

/* "Volume: 0.40 [MUTED]". senza pipewire o senza uscite l'altoparlante sparisce */
static gboolean volume_mostra(gpointer dati) {
	(void)dati;
	char *uscita = NULL;
	int stato = 0;
	gboolean c = g_spawn_command_line_sync("wpctl get-volume @DEFAULT_AUDIO_SINK@", &uscita, NULL, &stato, NULL)
		&& g_spawn_check_wait_status(stato, NULL) && uscita && g_str_has_prefix(uscita, "Volume: ");
	gtk_widget_set_visible(volume, c);
	if (c) {
		volume_fermo = TRUE;
		gtk_range_set_value(GTK_RANGE(volume_scala), CLAMP((int)(g_ascii_strtod(uscita + 8, NULL) * 100 + 0.5), 0, 100));
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(volume_muto), strstr(uscita, "[MUTED]") != NULL);
		volume_fermo = FALSE;
		volume_icona();
	} else {
		gtk_widget_hide(volume_finestra);
	}
	g_free(uscita);
	return G_SOURCE_CONTINUE;
}

/* trascinando il cursore: un comando ogni decimo di secondo, col valore di quel momento */
static gboolean volume_manda(gpointer dati) {
	(void)dati;
	volume_attesa = 0;
	char *c = g_strdup_printf("wpctl set-volume @DEFAULT_AUDIO_SINK@ %d%%", (int)gtk_range_get_value(GTK_RANGE(volume_scala)));
	g_spawn_command_line_async(c, NULL);
	g_free(c);
	return G_SOURCE_REMOVE;
}

static void volume_cambiato(GtkRange *r, gpointer dati) {
	(void)r; (void)dati;
	if (volume_fermo) return;
	/* alzare o abbassare toglie il muto, come i tasti */
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(volume_muto), FALSE);
	volume_icona();
	if (!volume_attesa) volume_attesa = g_timeout_add(100, volume_manda, NULL);
}

static void muto_cambiato(GtkToggleButton *b, gpointer dati) {
	(void)dati;
	if (volume_fermo) return;
	g_spawn_command_line_async(gtk_toggle_button_get_active(b) ? "wpctl set-mute @DEFAULT_AUDIO_SINK@ 1"
		: "wpctl set-mute @DEFAULT_AUDIO_SINK@ 0", NULL);
	volume_icona();
}

static void volume_alterna(void) {
	if (gtk_widget_get_visible(volume_finestra)) { gtk_widget_hide(volume_finestra); return; }
	volume_mostra(NULL);
	if (gtk_widget_get_visible(volume)) gtk_widget_show_all(volume_finestra);
}

/* si chiude con Esc, quando il puntatore esce, o di nuovo dall'altoparlante */
static gboolean volume_tasto(GtkWidget *w, GdkEventKey *ev, gpointer dati) {
	(void)dati;
	if (ev->keyval != GDK_KEY_Escape) return FALSE;
	gtk_widget_hide(w);
	return TRUE;
}

static gboolean volume_uscito(GtkWidget *w, GdkEventCrossing *ev, gpointer dati) {
	(void)dati;
	if (ev->detail != GDK_NOTIFY_INFERIOR) gtk_widget_hide(w);
	return FALSE;
}

/* una finestra del pannello come il menu, nell'angolo vicino all'orologio */
static void crea_volume(void) {
	volume_finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_layer_init_for_window(GTK_WINDOW(volume_finestra));
	gtk_layer_set_layer(GTK_WINDOW(volume_finestra), GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_set_anchor(GTK_WINDOW(volume_finestra), mac ? GTK_LAYER_SHELL_EDGE_TOP : GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_layer_set_anchor(GTK_WINDOW(volume_finestra), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
	gtk_layer_set_margin(GTK_WINDOW(volume_finestra), GTK_LAYER_SHELL_EDGE_RIGHT, 8);
	gtk_layer_set_keyboard_mode(GTK_WINDOW(volume_finestra), GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
	gtk_style_context_add_class(gtk_widget_get_style_context(volume_finestra), "resurgo-menu");
	g_signal_connect(volume_finestra, "key-press-event", G_CALLBACK(volume_tasto), NULL);
	g_signal_connect(volume_finestra, "leave-notify-event", G_CALLBACK(volume_uscito), NULL);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 12);
	GtkWidget *t = gtk_label_new(_("Volume"));
	gtk_label_set_xalign(GTK_LABEL(t), 0);
	volume_scala = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5);
	gtk_scale_set_draw_value(GTK_SCALE(volume_scala), FALSE);
	gtk_widget_set_size_request(volume_scala, 220, -1);
	g_signal_connect(volume_scala, "value-changed", G_CALLBACK(volume_cambiato), NULL);
	volume_muto = gtk_check_button_new_with_label(_("Muto"));
	g_signal_connect(volume_muto, "toggled", G_CALLBACK(muto_cambiato), NULL);
	gtk_box_pack_start(GTK_BOX(scatola), t, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), volume_scala, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), volume_muto, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(volume_finestra), scatola);
}

/* ---- orologio, rete, batteria ---- */

static void apri_portale(void) {
	char *url = leggi("/run/resurgo-portale");
	if (url && (g_str_has_prefix(url, "http://") || g_str_has_prefix(url, "https://"))) {
		char *argv[] = {"favilla", url, NULL};
		g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	}
	g_free(url);
}

/* ---- chiavette e dischi esterni ---- */

#define DISCHI "/run/resurgo-dispositivi"
static GPtrArray *cartelle;  /* /run/media/NOME, nell'ordine in cui sono arrivati */
static GHashTable *visti;    /* quelli gia' visti: si apre da solo solo un disco nuovo */

static void apri_cartella(const char *c) {
	char *argv[] = {"pcmanfm", (char *)c, NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

/* copia di sicurezza (resurgo-copia): quando si collega il disco scelto, se nelle Impostazioni la copia da sola e'
 * accesa. una finestra dice di non staccarlo, e alla fine com'e' andata */
static GtkWidget *copia_finestra;

static void copia_dici(GtkMessageType tipo, const char *frase) {
	if (!copia_finestra) {
		copia_finestra = gtk_message_dialog_new(NULL, 0, tipo, GTK_BUTTONS_OK, "%s", frase);
		gtk_window_set_title(GTK_WINDOW(copia_finestra), _("Copia di sicurezza"));
		g_object_add_weak_pointer(G_OBJECT(copia_finestra), (gpointer *)&copia_finestra);
		g_signal_connect(copia_finestra, "response", G_CALLBACK(gtk_widget_destroy), NULL);
	} else {
		g_object_set(copia_finestra, "text", frase, "message-type", tipo, NULL);
	}
	gtk_widget_show(copia_finestra);
}

static void copia_finita(GObject *o, GAsyncResult *r, gpointer dati) {
	char *nome = dati;
	GSubprocess *p = G_SUBPROCESS(o);
	int stato = g_subprocess_wait_finish(p, r, NULL) && g_subprocess_get_if_exited(p) ? g_subprocess_get_exit_status(p) : 1;
	char *frase = stato == 0 ? g_strdup_printf(_("Copia di sicurezza fatta su %s."), nome)
		: stato == 5 ? g_strdup_printf(_("Copia fatta su %s, ma alcuni file non sono stati copiati. Guarda nelle Impostazioni."), nome)
		: stato == 6 ? g_strdup_printf(_("%s è pieno: la copia non è finita."), nome)
		: stato == 3 ? g_strdup(_("C'è già una copia in corso."))
		: g_strdup_printf(_("Non sono riuscito a fare la copia su %s."), nome);
	copia_dici(stato == 0 ? GTK_MESSAGE_INFO : GTK_MESSAGE_WARNING, frase);
	g_free(frase); g_free(nome);
	g_object_unref(p);
}

static void copia_collegato(const char *c) {
	char *argv[] = {"resurgo-copia", "collegato", (char *)c, NULL};
	int stato = 1;
	if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL, &stato, NULL) || !g_spawn_check_wait_status(stato, NULL)) return;
	const char *nome = c + strlen("/run/media/");
	GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, "resurgo-copia", "fai", NULL);
	if (!p) return;
	char *frase = g_strdup_printf(_("Copio i tuoi documenti su %s. Non staccarlo finché non ho finito."), nome);
	copia_dici(GTK_MESSAGE_INFO, frase);
	g_free(frase);
	g_subprocess_wait_async(p, NULL, copia_finita, g_strdup(nome));
}

static void dischi_leggi(void) {
	char *testo = leggi(DISCHI);
	char **righe = g_strsplit(testo ? testo : "", "\n", -1);
	gboolean primo = !visti;
	if (!visti) visti = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	if (cartelle) g_ptr_array_free(cartelle, TRUE);
	cartelle = g_ptr_array_new_with_free_func(g_free);
	GHashTable *ora = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	for (char **r = righe; *r; r++) {
		char *c = strchr(*r, '|');
		if (!c || !g_str_has_prefix(c + 1, "/run/media/")) continue;
		g_ptr_array_add(cartelle, g_strdup(c + 1));
		g_hash_table_add(ora, g_strdup(c + 1));
		/* all'avvio del pannello no: quelli gia' attaccati non si aprono da soli a ogni accesso */
		if (!primo && !g_hash_table_contains(visti, c + 1)) { apri_cartella(c + 1); copia_collegato(c + 1); }
	}
	g_hash_table_destroy(visti);
	visti = ora;
	g_strfreev(righe);
	g_free(testo);
	gtk_widget_set_visible(dischi, cartelle->len > 0);
}

static void dischi_cambiati(GFileMonitor *m, GFile *f, GFile *a, GFileMonitorEvent e, gpointer d) {
	(void)m; (void)f; (void)a; (void)e; (void)d;
	dischi_leggi();
}

static void tolto(GObject *o, GAsyncResult *r, gpointer dati) {
	char *nome = dati;
	GSubprocess *p = G_SUBPROCESS(o);
	int stato = g_subprocess_wait_finish(p, r, NULL) && g_subprocess_get_if_exited(p) ? g_subprocess_get_exit_status(p) : 1;
	char *frase = stato == 0 ? g_strdup_printf(_("Puoi staccare %s."), nome)
		: stato == 2 ? g_strdup_printf(_("%s è ancora in uso. Chiudi i file aperti da lì e riprova."), nome)
		: g_strdup_printf(_("Non sono riuscito a togliere %s. Riprova."), nome);
	GtkWidget *d = gtk_message_dialog_new(NULL, 0, stato == 0 ? GTK_MESSAGE_INFO : GTK_MESSAGE_WARNING, GTK_BUTTONS_OK, "%s", frase);
	gtk_window_set_title(GTK_WINDOW(d), _("Chiavette e dischi"));
	g_signal_connect(d, "response", G_CALLBACK(gtk_widget_destroy), NULL);
	gtk_widget_show(d);
	g_free(frase); g_free(nome);
	g_object_unref(p);
	dischi_leggi();
}

static void togli_disco(GtkMenuItem *v, gpointer d) {
	(void)d;
	const char *nome = g_object_get_data(G_OBJECT(v), "nome");
	GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, "doas", "-n", "/usr/sbin/resurgo-dispositivi", "togli", nome, NULL);
	if (p) g_subprocess_wait_async(p, NULL, tolto, g_strdup(nome));
}

static void apri_disco(GtkMenuItem *v, gpointer d) {
	(void)d;
	apri_cartella(g_object_get_data(G_OBJECT(v), "cartella"));
}

static void menu_dischi(GtkWidget *b, gpointer d) {
	(void)d;
	GtkWidget *m = gtk_menu_new();
	for (guint k = 0; k < cartelle->len; k++) {
		const char *c = cartelle->pdata[k], *nome = c + strlen("/run/media/");
		if (k) gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
		char *t = g_strdup_printf(_("Apri %s"), nome);
		GtkWidget *v = gtk_menu_item_new_with_label(t);
		g_free(t);
		g_object_set_data_full(G_OBJECT(v), "cartella", g_strdup(c), g_free);
		g_signal_connect(v, "activate", G_CALLBACK(apri_disco), NULL);
		gtk_menu_shell_append(GTK_MENU_SHELL(m), v);
		t = g_strdup_printf(_("Togli %s in sicurezza"), nome);
		v = gtk_menu_item_new_with_label(t);
		g_free(t);
		g_object_set_data_full(G_OBJECT(v), "nome", g_strdup(nome), g_free);
		g_signal_connect(v, "activate", G_CALLBACK(togli_disco), NULL);
		gtk_menu_shell_append(GTK_MENU_SHELL(m), v);
	}
	g_signal_connect(m, "deactivate", G_CALLBACK(gtk_widget_destroy), NULL);
	gtk_widget_show_all(m);
	gtk_menu_popup_at_widget(GTK_MENU(m), b, mac ? GDK_GRAVITY_SOUTH_WEST : GDK_GRAVITY_NORTH_WEST,
		mac ? GDK_GRAVITY_NORTH_WEST : GDK_GRAVITY_SOUTH_WEST, NULL);
}

/* il disco della casa quasi pieno: sotto il 5% (ma non oltre 2 GB liberi, sui dischi grandi) o sotto 500 MB
 * (se e' meno di un quarto: dal vivo la casa sta in memoria, piccola). sotto 100 MB in rosso */
static void disco_controlla(void) {
	struct statvfs v;
	if (statvfs(g_get_home_dir(), &v) || !v.f_blocks) return;
	guint64 libero = (guint64)v.f_bavail * v.f_frsize, totale = (guint64)v.f_blocks * v.f_frsize, mb = 1024 * 1024;
	gboolean pieno = (libero < totale / 20 && libero < 2048 * mb) || (libero < 500 * mb && libero < totale / 4);
	if (pieno) {
		char *quanto = g_format_size(libero), *frase = g_strdup_printf(_("Il disco è quasi pieno: %s liberi"), quanto);
		gtk_label_set_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(disco))), frase);
		g_free(quanto); g_free(frase);
		GtkStyleContext *c = gtk_widget_get_style_context(disco);
		if (libero < 100 * mb) gtk_style_context_add_class(c, "pieno");
		else gtk_style_context_remove_class(c, "pieno");
	}
	gtk_widget_set_visible(disco, pieno);
}

static void disco_apri(void) {
	apri_cartella(g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD) ? g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD)
		: g_get_home_dir());
}

static gboolean aggiorna(gpointer dati) {
	(void)dati;
	GDateTime *ora = g_date_time_new_now_local();
	if (!giorni) {
		/* traduttori: i sette giorni corti, da lunedi', separati da uno spazio */
		giorni = g_strsplit(_("lun mar mer gio ven sab dom"), " ", 7);
		/* traduttori: i dodici mesi corti, separati da uno spazio */
		mesi = g_strsplit(_("gen feb mar apr mag giu lug ago set ott nov dic"), " ", 12);
		if (g_strv_length(giorni) != 7 || g_strv_length(mesi) != 12) {
			g_strfreev(giorni); g_strfreev(mesi);
			giorni = g_strsplit("lun mar mer gio ven sab dom", " ", 7);
			mesi = g_strsplit("gen feb mar apr mag giu lug ago set ott nov dic", " ", 12);
		}
	}
	char *t = mac ? g_strdup_printf("%s %d %s %02d:%02d", giorni[g_date_time_get_day_of_week(ora) - 1],
			g_date_time_get_day_of_month(ora), mesi[g_date_time_get_month(ora) - 1],
			g_date_time_get_hour(ora), g_date_time_get_minute(ora))
		: g_date_time_format(ora, _("%H:%M\n%d/%m/%Y"));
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
	char *nota = *indirizzo ? g_strdup_printf(_("Rete collegata (%s)"), indirizzo) : g_strdup(_("Nessuna rete"));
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

	/* una rete con la pagina di accesso (resurgo-dns scrive l'indirizzo): il pulsante, e la prima volta si apre */
	char *indirizzo_portale = leggi("/run/resurgo-portale");
	gboolean c = indirizzo_portale && *indirizzo_portale;
	gtk_widget_set_visible(portale, c);
	/* da solo una volta per indirizzo e al massimo ogni 10 minuti: una rete che va e viene non riapre favilla di
	   continuo; dopo resta il pulsante */
	static char *aperto;
	static gint64 quando;
	if (c && !portale_visto && g_strcmp0(aperto, indirizzo_portale) != 0 &&
	    (!quando || g_get_monotonic_time() - quando > 10 * 60 * G_USEC_PER_SEC)) {
		quando = g_get_monotonic_time();
		g_free(aperto);
		aperto = g_strdup(indirizzo_portale);
		apri_portale();
	}
	portale_visto = c;
	g_free(indirizzo_portale);
	dischi_leggi();
	volume_mostra(NULL);
	inattivo_leggi();
	static int giri;
	if (giri++ % 6 == 0) disco_controlla(); /* una volta al minuto */
	return G_SOURCE_CONTINUE;
}

/* ---- il menu ---- */

static void chiudi_menu(void) {
	gtk_widget_hide(menu);
	if (ricerca) gtk_entry_set_text(GTK_ENTRY(ricerca), "");
}

static void rifai_indice(void);

static gboolean alterna_menu(gpointer dati) {
	(void)dati;
	if (gtk_widget_get_visible(menu)) {
		chiudi_menu();
	} else {
		if (web) rifai_indice();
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
		if (nascosto) continue;
		GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		GtkWidget *nome = gtk_label_new(g_app_info_get_display_name(app));
		gtk_label_set_xalign(GTK_LABEL(nome), 0);
		gtk_label_set_ellipsize(GTK_LABEL(nome), PANGO_ELLIPSIZE_END);
		char *app_id = app_di(app);
		gtk_box_pack_start(GTK_BOX(riga), tessera(app_id, 28), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(riga), nome, TRUE, TRUE, 0);
		g_free(app_id);
		GtkWidget *r = gtk_list_box_row_new();
		gtk_container_add(GTK_CONTAINER(r), riga);
		g_object_set_data_full(G_OBJECT(r), "app", g_object_ref(app), g_object_unref);
		gtk_list_box_insert(GTK_LIST_BOX(elenco), r, -1);
	}
	g_list_free_full(apps, g_object_unref);
	gtk_widget_show_all(elenco);
}

/* ---- solo internet: il lanciatore ----
 * una ricerca e, sotto, la griglia delle app: favilla, le app web, file, impostazioni e "Aggiungi un sito".
 * scrivendo, al posto della griglia i risultati: le app per nome, i file della casa per nome (un elenco letto in
 * un thread a ogni apertura del lanciatore, cosi' il disco lento non ferma la barra), poi la ricerca sul web col
 * motore scelto (favilla cerca:).
 * favilla non tiene una cronologia, quindi i siti visti non ci sono */

static GList *app_lanciatore; /* GAppInfo, nell'ordine della griglia */

static void lancia_app(GAppInfo *a) {
	g_app_info_launch(a, NULL, NULL, NULL);
	chiudi_menu();
}

static void clic_griglia(GtkButton *b, gpointer d) {
	(void)d;
	GAppInfo *a = g_object_get_data(G_OBJECT(b), "info");
	if (a) { lancia_app(a); return; }
	/* "Aggiungi un sito": la nuova scheda di favilla, con due righe su come si fa */
	char *argv[] = {"favilla", "favilla:nuova?aggiungi", NULL};
	g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	chiudi_menu();
}

static GtkWidget *casella(GtkWidget *icona, const char *nome) {
	GtkWidget *b = gtk_button_new(), *dentro = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_widget_set_halign(icona, GTK_ALIGN_CENTER);
	GtkWidget *n = gtk_label_new(nome);
	/* su due righe, non tagliato: "Favilla Browser" e "Aggiungi un sito" non ci stanno in una */
	gtk_label_set_line_wrap(GTK_LABEL(n), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(n), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_lines(GTK_LABEL(n), 2);
	gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
	gtk_label_set_justify(GTK_LABEL(n), GTK_JUSTIFY_CENTER);
	gtk_label_set_max_width_chars(GTK_LABEL(n), 11);
	gtk_label_set_width_chars(GTK_LABEL(n), 11);
	gtk_box_pack_start(GTK_BOX(dentro), icona, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(dentro), n, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(b), dentro);
	gtk_style_context_add_class(gtk_widget_get_style_context(b), "casella");
	g_signal_connect(b, "clicked", G_CALLBACK(clic_griglia), NULL);
	return b;
}

static GtkWidget *tessera_simbolo(const char *simbolo, int lato) {
	GtkWidget *t = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *img = gtk_image_new_from_icon_name(simbolo, GTK_ICON_SIZE_BUTTON);
	gtk_image_set_pixel_size(GTK_IMAGE(img), lato * 11 / 20);
	gtk_widget_set_size_request(t, lato, lato);
	gtk_box_pack_start(GTK_BOX(t), img, TRUE, TRUE, 0);
	gtk_style_context_add_class(gtk_widget_get_style_context(t), "tessera");
	return t;
}

static void griglia_riempi(void) {
	if (!griglia) return;
	gtk_container_foreach(GTK_CONTAINER(griglia), (GtkCallback)gtk_widget_destroy, NULL);
	g_list_free_full(app_lanciatore, g_object_unref);
	/* favilla, le app web per nome, file e impostazioni */
	GDesktopAppInfo *i = g_desktop_app_info_new("favilla.desktop");
	app_lanciatore = i ? g_list_append(NULL, i) : NULL;
	GList *tutte = g_list_sort(g_app_info_get_all(), per_nome);
	for (GList *a = tutte; a; a = a->next) {
		const char *id = g_app_info_get_id(a->data);
		if (id && g_str_has_prefix(id, PREFISSO_WEB) && g_app_info_should_show(a->data))
			app_lanciatore = g_list_append(app_lanciatore, g_object_ref(a->data));
	}
	g_list_free_full(tutte, g_object_unref);
	for (const char **d = (const char *[]){"resurgo-file.desktop", "resurgo-impostazioni.desktop", NULL}; *d; d++)
		if ((i = g_desktop_app_info_new(*d))) app_lanciatore = g_list_append(app_lanciatore, i);
	int n = 0;
	for (GList *a = app_lanciatore; a; a = a->next, n++) {
		char *app = app_di(a->data);
		GtkWidget *b = casella(tessera(app, 48), g_app_info_get_display_name(a->data));
		g_object_set_data_full(G_OBJECT(b), "info", g_object_ref(a->data), g_object_unref);
		col_tasto_destro(b, app);
		g_free(app);
		gtk_grid_attach(GTK_GRID(griglia), b, n % 4, n / 4, 1, 1);
	}
	gtk_grid_attach(GTK_GRID(griglia), casella(tessera_simbolo("list-add-symbolic", 48), _("Aggiungi un sito")), n % 4, n / 4, 1, 1);
	gtk_widget_show_all(griglia);
}

/* i file e le cartelle della casa: al massimo 5 livelli e 4000 voci, niente cartelle nascoste.
 * si leggono in un thread quando si apre il lanciatore; la ricerca guarda solo l'elenco, in memoria */
static GPtrArray *indice; /* percorsi; NULL finche' il primo giro non e' finito */
static gboolean indicizzando;

static void indicizza(const char *dir, int livello, GPtrArray *a) {
	GDir *d = livello <= 5 ? g_dir_open(dir, 0, NULL) : NULL;
	const char *n;
	while (d && a->len < 4000 && (n = g_dir_read_name(d))) {
		if (n[0] == '.') continue;
		char *p = g_build_filename(dir, n, NULL);
		g_ptr_array_add(a, p);
		if (g_file_test(p, G_FILE_TEST_IS_DIR) && !g_file_test(p, G_FILE_TEST_IS_SYMLINK)) indicizza(p, livello + 1, a);
	}
	if (d) g_dir_close(d);
}

static void indice_lavoro(GTask *t, gpointer o, gpointer d, GCancellable *c) {
	(void)o; (void)d; (void)c;
	GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
	indicizza(g_get_home_dir(), 1, a);
	g_task_return_pointer(t, a, (GDestroyNotify)g_ptr_array_unref);
}

static void cerca_cambiata(GtkSearchEntry *e, gpointer d);

static void indice_pronto(GObject *o, GAsyncResult *r, gpointer d) {
	(void)o; (void)d;
	indicizzando = FALSE;
	if (indice) g_ptr_array_unref(indice);
	indice = g_task_propagate_pointer(G_TASK(r), NULL);
	if (*gtk_entry_get_text(GTK_ENTRY(ricerca))) cerca_cambiata(GTK_SEARCH_ENTRY(ricerca), NULL);
}

static void rifai_indice(void) {
	if (indicizzando) return;
	indicizzando = TRUE;
	GTask *t = g_task_new(NULL, NULL, indice_pronto, NULL);
	g_task_run_in_thread(t, indice_lavoro);
	g_object_unref(t);
}

static void riga_risultato(GtkWidget *icona, const char *testo, const char *nota, const char *chiave, gpointer dato, GDestroyNotify libera) {
	GtkWidget *r = gtk_list_box_row_new(), *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *testi = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *t = gtk_label_new(testo);
	gtk_label_set_xalign(GTK_LABEL(t), 0);
	gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
	gtk_box_pack_start(GTK_BOX(testi), t, FALSE, FALSE, 0);
	if (nota) {
		GtkWidget *x = gtk_label_new(nota);
		gtk_label_set_xalign(GTK_LABEL(x), 0);
		gtk_label_set_ellipsize(GTK_LABEL(x), PANGO_ELLIPSIZE_START);
		gtk_style_context_add_class(gtk_widget_get_style_context(x), "nota");
		gtk_box_pack_start(GTK_BOX(testi), x, FALSE, FALSE, 0);
	}
	gtk_widget_set_valign(testi, GTK_ALIGN_CENTER);
	gtk_box_pack_start(GTK_BOX(riga), icona, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(riga), testi, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(r), riga);
	g_object_set_data_full(G_OBJECT(r), chiave, dato, libera);
	gtk_list_box_insert(GTK_LIST_BOX(risultati), r, -1);
}

static void cerca_cambiata(GtkSearchEntry *e, gpointer d) {
	(void)d;
	char *testo = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(e))));
	gtk_container_foreach(GTK_CONTAINER(risultati), (GtkCallback)gtk_widget_destroy, NULL);
	gtk_widget_set_visible(griglia, !*testo);
	gtk_widget_set_visible(gtk_widget_get_ancestor(risultati, GTK_TYPE_SCROLLED_WINDOW), *testo);
	if (*testo) {
		char *chiave = g_utf8_casefold(testo, -1);
		for (GList *a = app_lanciatore; a; a = a->next) {
			char *n = g_utf8_casefold(g_app_info_get_display_name(a->data), -1);
			if (strstr(n, chiave)) {
				char *app = app_di(a->data);
				riga_risultato(tessera(app, 28), g_app_info_get_display_name(a->data), NULL, "info", g_object_ref(a->data), g_object_unref);
				g_free(app);
			}
			g_free(n);
		}
		const char *casa = g_get_home_dir();
		for (guint k = 0, n = 0; indice && k < indice->len && n < 6; k++) {
			const char *p = g_ptr_array_index(indice, k);
			char *bn = g_path_get_basename(p), *dn = g_filename_display_name(bn), *cf = g_utf8_casefold(dn, -1);
			gboolean si = strstr(cf, chiave) != NULL;
			g_free(bn); g_free(dn); g_free(cf);
			if (!si) continue;
			n++;
			char *base = g_path_get_basename(p), *nome = g_filename_display_name(base), *dir = g_path_get_dirname(p);
			char *dove = g_filename_display_name(strcmp(dir, casa) ? dir + strlen(casa) + 1 : _("Casa"));
			riga_risultato(tessera_simbolo(g_file_test(p, G_FILE_TEST_IS_DIR) ? "folder-symbolic" : "text-x-generic-symbolic", 28),
				nome, dove, "file", g_strdup(p), g_free);
			g_free(base); g_free(nome); g_free(dir); g_free(dove);
		}
		char *t = g_strdup_printf(_("Cerca sul web: %s"), testo);
		riga_risultato(tessera_simbolo("system-search-symbolic", 28), t, NULL, "web", g_strdup(testo), g_free);
		g_free(t);
		g_free(chiave);
		gtk_widget_show_all(risultati);
	}
	g_free(testo);
}

static void risultato_scelto(GtkListBox *l, GtkListBoxRow *r, gpointer d) {
	(void)l; (void)d;
	GAppInfo *a = g_object_get_data(G_OBJECT(r), "info");
	const char *file = g_object_get_data(G_OBJECT(r), "file"), *testo = g_object_get_data(G_OBJECT(r), "web");
	if (a) { lancia_app(a); return; }
	if (file) {
		/* resurgo-apri: il programma di questo computer, o dice quale serve */
		char *argv[] = {"resurgo-apri", (char *)file, NULL};
		g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	} else if (testo) {
		char *e = g_uri_escape_string(testo, NULL, FALSE), *cerca = g_strconcat("cerca:", e, NULL);
		char *argv[] = {"favilla", cerca, NULL};
		g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
		g_free(e); g_free(cerca);
	}
	chiudi_menu();
}

/* invio: il primo risultato */
static void cerca_invio(GtkEntry *e, gpointer d) {
	(void)d;
	GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(risultati), 0);
	if (r && *gtk_entry_get_text(e)) risultato_scelto(NULL, r, NULL);
}

static GtkWidget *crea_lanciatore(void) {
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 12);
	/* la stessa larghezza con la griglia e coi risultati */
	gtk_widget_set_size_request(scatola, 420, -1);
	GtkWidget *etichetta = gtk_label_new(_("Cerca tra le app, i file o sul web"));
	gtk_label_set_xalign(GTK_LABEL(etichetta), 0);
	gtk_style_context_add_class(gtk_widget_get_style_context(etichetta), "nota");
	ricerca = gtk_search_entry_new();
	gtk_label_set_mnemonic_widget(GTK_LABEL(etichetta), ricerca);
	g_signal_connect(ricerca, "search-changed", G_CALLBACK(cerca_cambiata), NULL);
	g_signal_connect(ricerca, "activate", G_CALLBACK(cerca_invio), NULL);
	gtk_box_pack_start(GTK_BOX(scatola), etichetta, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), ricerca, FALSE, FALSE, 0);
	griglia = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(griglia), 4);
	gtk_grid_set_column_spacing(GTK_GRID(griglia), 4);
	gtk_widget_set_margin_top(griglia, 8);
	griglia_riempi();
	gtk_box_pack_start(GTK_BOX(scatola), griglia, FALSE, FALSE, 0);
	risultati = gtk_list_box_new();
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(risultati), TRUE);
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(risultati), GTK_SELECTION_NONE);
	g_signal_connect(risultati, "row-activated", G_CALLBACK(risultato_scelto), NULL);
	GtkWidget *scorri = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scorri), 300);
	gtk_container_add(GTK_CONTAINER(scorri), risultati);
	gtk_widget_set_no_show_all(scorri, TRUE);
	gtk_widget_show(risultati);
	gtk_widget_set_margin_top(scorri, 8);
	gtk_box_pack_start(GTK_BOX(scatola), scorri, TRUE, TRUE, 0);
	return scatola;
}

/* un programma aggiunto o tolto (anche un'app web da favilla): menu, lanciatore e barra si rifanno */
static void programmi_cambiati(GAppInfoMonitor *m, gpointer d) {
	(void)m; (void)d;
	if (icone_lette) g_hash_table_remove_all(icone_lette); /* un'app rifatta puo' avere un'icona nuova, collo stesso nome */
	if (elenco) {
		gtk_container_foreach(GTK_CONTAINER(elenco), (GtkCallback)gtk_widget_destroy, NULL);
		riempi_elenco();
	}
	griglia_riempi();
	ridisegna();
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

	GtkWidget *scatola = web ? crea_lanciatore() : gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	if (!web) {
		ricerca = gtk_search_entry_new();
		gtk_entry_set_placeholder_text(GTK_ENTRY(ricerca), _("Cerca un programma"));
		g_signal_connect(ricerca, "search-changed", G_CALLBACK(ricerca_cambiata), NULL);
		g_signal_connect(ricerca, "activate", G_CALLBACK(ricerca_invio), NULL);
		gtk_widget_set_margin_start(ricerca, 12);
		gtk_widget_set_margin_end(ricerca, 12);
		gtk_widget_set_margin_top(ricerca, 12);
		gtk_widget_set_margin_bottom(ricerca, 8);
		gtk_box_pack_start(GTK_BOX(scatola), ricerca, FALSE, FALSE, 0);
	}

	if (!web) {
		elenco = gtk_list_box_new();
		gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(elenco), TRUE);
		gtk_list_box_set_filter_func(GTK_LIST_BOX(elenco), filtra, NULL, NULL);
		g_signal_connect(elenco, "row-activated", G_CALLBACK(avvia_programma), NULL);
		gtk_list_box_set_selection_mode(GTK_LIST_BOX(elenco), GTK_SELECTION_NONE);
		riempi_elenco();
		/* le finestre del pannello prendono la misura naturale: l'elenco deve chiedere la sua altezza.
		 * 340 x 320 sta comodo anche a 1024x600 sopra la barra */
		GtkWidget *scorri = gtk_scrolled_window_new(NULL, NULL);
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scorri), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
		gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scorri), 320);
		gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(scorri), 340);
		gtk_container_add(GTK_CONTAINER(scorri), elenco);
		gtk_widget_set_margin_start(scorri, 6);
		gtk_widget_set_margin_end(scorri, 6);
		gtk_box_pack_start(GTK_BOX(scatola), scorri, TRUE, TRUE, 0);
	}

	GtkWidget *fondo = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_style_context_add_class(gtk_widget_get_style_context(fondo), "fondo");
	if (!web) gtk_box_pack_start(GTK_BOX(fondo), pulsante(_("Impostazioni"), "resurgo-impostazioni"), FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(fondo), pulsante(_("Spegni"), "doas -n /sbin/poweroff"), FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(fondo), pulsante(_("Riavvia"), "doas -n /sbin/reboot"), FALSE, FALSE, 0);
	/* Sospendi solo se il kernel sa sospendere questo computer (resurgo-sospendi sceglie mem o freeze) */
	char *sospensioni = leggi("/sys/power/state");
	if (sospensioni && (strstr(sospensioni, "mem") || strstr(sospensioni, "freeze")))
		gtk_box_pack_end(GTK_BOX(fondo), pulsante(_("Sospendi"), "doas -n /usr/sbin/resurgo-sospendi"), FALSE, FALSE, 0);
	g_free(sospensioni);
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
	gtk_widget_set_tooltip_text(r, _("Programmi (tasto Super)"));
	gtk_style_context_add_class(gtk_widget_get_style_context(r), "la-r");
	g_signal_connect_swapped(r, "clicked", G_CALLBACK(alterna_menu), NULL);
	return r;
}

/* a destra: rete, volume, batteria, orologio */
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
	/* nascosto finche' wpctl non risponde: l'icona va accesa a mano, show_all non entra */
	volume = gtk_button_new();
	GtkWidget *altoparlante = gtk_image_new();
	gtk_widget_show(altoparlante);
	gtk_button_set_image(GTK_BUTTON(volume), altoparlante);
	gtk_widget_set_no_show_all(volume, TRUE);
	g_signal_connect_swapped(volume, "clicked", G_CALLBACK(volume_alterna), NULL);
	crea_volume();
	programmi = gtk_button_new_with_label("");
	gtk_widget_set_no_show_all(programmi, TRUE);
	g_signal_connect_swapped(programmi, "clicked", G_CALLBACK(lancia), (gpointer)"resurgo-impostazioni programmi");
	gtk_box_pack_end(GTK_BOX(scatola), orologio, FALSE, FALSE, 8);
	gtk_box_pack_end(GTK_BOX(scatola), batteria, FALSE, FALSE, 6);
	gtk_box_pack_end(GTK_BOX(scatola), volume, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(scatola), rete, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(scatola), programmi, FALSE, FALSE, 4);
	disco = gtk_button_new_with_label("");
	gtk_widget_set_tooltip_text(disco, _("Apri Scaricati per togliere i file che non servono più"));
	gtk_widget_set_no_show_all(disco, TRUE);
	g_signal_connect(disco, "clicked", G_CALLBACK(disco_apri), NULL);
	gtk_box_pack_end(GTK_BOX(scatola), disco, FALSE, FALSE, 4);
	portale = gtk_button_new_with_label(_("Accedi alla rete"));
	gtk_widget_set_tooltip_text(portale, _("Questa rete chiede di entrare da una sua pagina prima di usare internet"));
	gtk_widget_set_no_show_all(portale, TRUE);
	g_signal_connect(portale, "clicked", G_CALLBACK(apri_portale), NULL);
	gtk_box_pack_end(GTK_BOX(scatola), portale, FALSE, FALSE, 4);
	dischi = gtk_button_new_from_icon_name("drive-removable-media-symbolic", GTK_ICON_SIZE_BUTTON);
	gtk_widget_set_tooltip_text(dischi, _("Chiavette e dischi"));
	gtk_widget_set_no_show_all(dischi, TRUE);
	g_signal_connect(dischi, "clicked", G_CALLBACK(menu_dischi), NULL);
	gtk_box_pack_end(GTK_BOX(scatola), dischi, FALSE, FALSE, 0);
}

static void barra_windows(void) {
	GtkWidget *barra = finestra_shell(FALSE, 42);
	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_container_set_border_width(GTK_CONTAINER(scatola), 3);
	/* niente attaccato ai bordi dello schermo */
	gtk_widget_set_margin_start(scatola, 6);
	gtk_widget_set_margin_end(scatola, 4);
	gtk_box_pack_start(GTK_BOX(scatola), la_r(22), FALSE, FALSE, 0);
	if (web) {
		/* solo internet: le app fissate e quelle aperte, col puntino, come nel dock */
		lato_dock = 26;
		dock = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
		gtk_box_pack_start(GTK_BOX(scatola), dock, TRUE, TRUE, 8);
		ridisegna();
	} else {
		/* sembra un campo di ricerca, ma la barra non prende la tastiera: apre il menu con la ricerca */
		GtkWidget *cerca = gtk_button_new(), *dentro = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_box_pack_start(GTK_BOX(dentro), gtk_image_new_from_icon_name("system-search-symbolic", GTK_ICON_SIZE_BUTTON), FALSE, FALSE, 0);
		GtkWidget *t = gtk_label_new(_("Cerca"));
		gtk_label_set_xalign(GTK_LABEL(t), 0);
		gtk_box_pack_start(GTK_BOX(dentro), t, TRUE, TRUE, 0);
		gtk_container_add(GTK_CONTAINER(cerca), dentro);
		gtk_widget_set_size_request(cerca, 200, -1);
		gtk_style_context_add_class(gtk_widget_get_style_context(cerca), "cerca");
		g_signal_connect_swapped(cerca, "clicked", G_CALLBACK(alterna_menu), NULL);
		gtk_box_pack_start(GTK_BOX(scatola), cerca, FALSE, FALSE, 4);
		fissi = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_box_pack_start(GTK_BOX(scatola), fissi, FALSE, FALSE, 0);
		ridisegna();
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
	gtk_widget_set_margin_start(scatola, 6);
	gtk_widget_set_margin_end(scatola, 4);
	gtk_box_pack_start(GTK_BOX(scatola), la_r(16), FALSE, FALSE, 4);
	attivo = gtk_label_new("");
	gtk_style_context_add_class(gtk_widget_get_style_context(attivo), "programma");
	gtk_label_set_ellipsize(GTK_LABEL(attivo), PANGO_ELLIPSIZE_END);
	gtk_box_pack_start(GTK_BOX(scatola), attivo, FALSE, FALSE, 6);
	stato(scatola);
	gtk_container_add(GTK_CONTAINER(barra), scatola);
	gtk_widget_show_all(barra);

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
	/* finche' non ci sono i gestori (sotto, dopo gtk_init; anche dopo riparti) questi segnali chiuderebbero il pannello */
	signal(SIGRTMIN, SIG_IGN);
	signal(SIGUSR1, SIG_IGN);
	signal(SIGUSR2, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	argomenti = argv;
	lingua_inizia();
	gtk_init(&argc, &argv);
	aspetto_leggi(&mac, &web);
	leggi_fissati();

	if (mac) barra_mac(); else barra_windows();
	crea_menu();
	ascolta_finestre();
	aggiorna(NULL);
	g_timeout_add_seconds(10, aggiorna, NULL);
	/* un disco attaccato si vede subito, non al giro dopo */
	GFile *f = g_file_new_for_path(DISCHI);
	GFileMonitor *mon = g_file_monitor_file(f, G_FILE_MONITOR_NONE, NULL, NULL);
	if (mon) g_signal_connect(mon, "changed", G_CALLBACK(dischi_cambiati), NULL);
	g_object_unref(f);
	/* i servizi di un programma appena installato (gvfs di Telefoni): il pannello riparte dopo ogni installazione */
	GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	if (bus) g_dbus_connection_call(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
		"org.freedesktop.DBus", "ReloadConfig", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
	g_unix_signal_add(SIGUSR1, alterna_menu, NULL);
	g_unix_signal_add(SIGHUP, riparti, NULL);
	g_unix_signal_add(SIGUSR2, volume_mostra, NULL);
	if (g_unix_open_pipe(segnale_blocco, FD_CLOEXEC, NULL)) {
		g_unix_set_fd_nonblocking(segnale_blocco[1], TRUE, NULL);
		g_unix_fd_add(segnale_blocco[0], G_IO_IN, segnale_letto, NULL);
		struct sigaction sa = {.sa_handler = segnale_arrivato, .sa_flags = SA_RESTART};
		sigaction(SIGRTMIN, &sa, NULL);
	}
	g_signal_connect(g_app_info_monitor_get(), "changed", G_CALLBACK(programmi_cambiati), NULL);
	gtk_main();
	return 0;
}
