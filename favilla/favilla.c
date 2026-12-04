/*
 * favilla: il browser di resurgo, e le sue app web.
 * gtk 3 + webkitgtk 4.1, blocco dei contenuti con il filtro nativo di webkit.
 *
 * uso:
 *   favilla [url...]                       apre le pagine in schede
 *   favilla --app ID                       apre l'app web ID nella sua finestra (resurgo-web-ID.desktop)
 *   favilla --misura 60 url1 url2 ...      apre le pagine, aspetta che finiscano di caricare
 *                                          (al massimo 60 s) e scrive i risultati su stdout
 *   favilla --senza-blocco ...             senza filtro dei contenuti
 *   favilla --con-media ...                con il video dentro la pagina (spento di default: i video si
 *                                          guardano in mpv, vedi "i video" piu' sotto)
 *   favilla --grande ...                   finestra a tutto schermo (modo "solo internet" di resurgo)
 *
 * un processo solo: la prima favilla tiene tutte le finestre, del browser e delle app. le altre passano la riga di
 * comando alla prima su d-bus (org.resurgo.Favilla) ed escono. cosi' c'e' un solo processo di rete di webkit e i
 * cookie sono gli stessi ovunque: entri in un sito una volta e vale anche nella sua app. --misura va da sola.
 *
 * le app web sono file .desktop resurgo-web-ID.desktop, quelle di partenza in /usr/share/applications, le altre in
 * ~/.local/share/applications, con l'indirizzo d'inizio in X-Resurgo-Url. la finestra di un'app non ha la barra
 * degli indirizzi: in alto ci sono l'icona, il nome, il lucchetto e l'origine vera della pagina (la pagina non puo'
 * cambiarla, quindi non puo' fingersi un altro sito), Indietro, Ricarica e un menu con "Apri in Favilla Browser".
 * un link verso un altro sito, cliccato nell'app, si apre in Favilla Browser. su wayland ogni finestra ha il suo
 * app_id: favilla per il browser, resurgo-web-ID per le app, cosi' il pannello sa di chi e' ogni finestra.
 *
 * in un sito Favilla Browser chiede una volta sola se lo si vuole come app (anche dal menu): nome e icona dal
 * manifest del sito se c'e', se no dal titolo e dall'icona della pagina, se no un cerchio con l'iniziale.
 *
 * senza indirizzi la scheda nuova apre favilla:nuova (da /usr/share/favilla/nuova.html): ricerca, le app web e i
 * preferiti (~/.local/share/favilla/preferiti: quelli messi dal menu e quelli presi da windows dall'installatore).
 * i file scaricati vanno nella cartella Scaricati (quella di xdg); "Apri" solo per documenti, immagini e simili,
 * mai per i programmi. si scarica solo dalla pagina davanti, al massimo 5 file per pagina, e non sotto 300 MB liberi. una pagina che non si carica mostra "Non c'e' connessione" con Riprova.
 *
 * il motore di ricerca: quello scelto nelle impostazioni (~/.config/resurgo/ricerca); se non c'e', searxng
 * se e' installato; se no quello del sistema (/etc/resurgo/ricerca, mwmbl). searxng gira su questo computer:
 * se non risponde, si cerca con mwmbl e lo si accende per la prossima volta. la nuova scheda cerca aprendo
 * cerca:testo, che favilla gira al motore.
 *
 * schede addormentate: oltre il limite scritto da mantice in /run/mantice/favilla (schede_attive=N,
 * 0 = nessun limite) la scheda usata meno di recente si chiude, ricordando l'indirizzo, e si
 * riapre quando ci torni. le finestre delle app contano come schede. la variabile FAVILLA_SCHEDE scavalca il file.
 *
 * testo piu' grande: con testo=grande o molto-grande in ~/.config/resurgo/aspetto (dalle impostazioni) tutte le
 * pagine sono ingrandite del 25 o del 50 per cento, anche quelle gia' aperte (favilla guarda il file).
 *
 * le password: nelle pagine con un modulo di accesso favilla chiede se salvarla e la rimette la volta dopo. stanno nel
 * portachiavi del sistema (secret service, con libsecret): gnome-keyring, oppure keepassxc se lo si sceglie nelle
 * impostazioni (resurgo-password). la parte nella pagina e' password.js, in un mondo javascript separato.
 *
 * la lingua: quella di LANG (scelta nelle impostazioni di resurgo, vedi shell/lingua.h). i testi nel codice sono in
 * italiano, le traduzioni nel dominio "favilla" (favilla/po); la nuova scheda si traduce quando la si serve. ai siti
 * si chiede la stessa lingua (Accept-Language), e anche ai motori di ricerca che la capiscono.
 *
 * per la misura il titolo della pagina finisce nell'output: le pagine di prova ci scrivono
 * i loro risultati (per esempio il tempo del calcolo javascript).
 */
#include <gtk/gtk.h>
/* gi18n-lib: _() e' g_dgettext col dominio GETTEXT_PACKAGE. niente textdomain(): senza un .mo italiano glib
 * smetterebbe di tradurre anche le parole di gtk (_g_dgettext_should_translate) */
#include <glib/gi18n-lib.h>
#include <locale.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#include <gio/gdesktopappinfo.h>
#include <webkit2/webkit2.h>
#include <libsoup/soup.h>
#include <libsecret/secret.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/statvfs.h>
#include <glib/gstdio.h>

#define FILTRO_JSON "/usr/share/favilla/blocco.json"
#define FILTRO_PRONTO "/usr/share/favilla/filtri" /* compilato gia' nel pacchetto */
#define FILTRO_ID "resurgo"
/* la pagina della nuova scheda: ricerca e le app web. favilla la fa da nuova.html, con le app dentro */
#define NUOVA_SCHEDA "favilla:nuova"
/* la nuova scheda, anche con ?aggiungi (dal pannello: "Aggiungi un sito", con due righe su come si fa) */
static gboolean nuova_scheda_uri(const char *uri) {
	return uri && g_str_has_prefix(uri, NUOVA_SCHEDA) && (!uri[strlen(NUOVA_SCHEDA)] || uri[strlen(NUOVA_SCHEDA)] == '?');
}
#define NUOVA_HTML "/usr/share/favilla/nuova.html"
#define CERCA_SISTEMA "/etc/resurgo/ricerca"
#define SEARXNG_PORTA 8888
#define PASSWORD_JS "/usr/share/favilla/password.js"
#define MONDO "favilla" /* il mondo javascript di password.js, separato da quello della pagina */
#define PREFISSO_APP "resurgo-web-"
#define LIMITE_MANIFEST (64 * 1024)
#define LIMITE_ICONA (1024 * 1024)
#define LATO_ICONA 128

/* lingua: come chiedere i risultati in una lingua (%s e' it, en...), dopo la ricerca; mwmbl non lo sa fare */
static const struct { const char *id, *indirizzo, *lingua; } motori[] = {
	{"searxng", "http://127.0.0.1:8888/search?q=", "&language=%s"},
	{"mwmbl", "https://mwmbl.org/search?q=", NULL},
	{"duckduckgo", "https://duckduckgo.com/?q=", "&kl=%s"},
};
/* la lingua di LANG in due lettere ("it" senza LANG o con C): pagine nostre, siti e ricerca */
static char lingua[3] = "it";

typedef struct {
	char *id, *nome, *url;
	char *icona; /* percorso assoluto, o NULL */
} App;

typedef struct {
	GtkWidget *finestra, *quaderno;
	GtkWidget *indirizzo;          /* solo nel browser */
	GtkWidget *origine, *lucchetto; /* solo nelle app */
	GtkWidget *barra, *barra_testo, *barra_pulsanti;
	App *app;                      /* NULL: e' Favilla Browser */
} Finestra;

typedef struct {
	WebKitWebView *vista;      /* NULL quando la scheda dorme */
	GtkWidget *contenitore;    /* la pagina del quaderno: dentro c'e' la vista o la scritta */
	GtkWidget *etichetta;
	Finestra *fin;
	char *titolo;              /* tenuto da parte per quando la scheda dorme */
	gint64 uso;                /* ultima volta in primo piano */
	int addormentata;
	char *url;
	gint64 inizio;
	double secondi;
	int finito;
	const char *fine_processo;
	char *riempito;            /* origine, utente e impronta della password messa da favilla: inviata uguale, non si chiede */
	int provvisorio;           /* una pagina nuova sta arrivando, ma si vede ancora quella di prima */
	char *fuori;               /* nell'app: l'indirizzo d'un altro sito chiesto con un gesto, da aprire nel browser */
	int scaricati;             /* i file scaricati da questa pagina */
	char *video;               /* la pagina per cui la barra ha gia' proposto il video */
} Scheda;

static GApplication *applicazione;
static GPtrArray *schede, *finestre;
static Finestra *ultima, *ultimo_browser; /* le finestre usate per ultime */
static WebKitUserContentFilter *filtro;
static int filtro_fatto, senza_filtro;
static GPtrArray *in_attesa; /* le righe di comando arrivate prima del filtro */
/* il video dentro la pagina e' spento di default: fa cadere webkit su siti come repubblica.it e sulle
 * macchine vecchie costa troppo. i video si aprono in mpv con la decodifica hardware (proponi_video). */
static int misura, scadenza, senza_blocco, senza_media = 1;
static int schede_attive; /* 0 = nessun limite */
static char *password_js;
static gint64 avvio;
static SoupSession *sessione; /* per manifest e icone delle app: senza cookie */
static double zoom = 1; /* "Testo" nelle impostazioni di resurgo: testo=grande o molto-grande in ~/.config/resurgo/aspetto */

static Scheda *nuova_scheda(Finestra *f, const char *url);
static Finestra *nuova_finestra(App *app, int grande);
static void apri_nel_browser(const char *url);
static gboolean sito_di_chiamata(const char *url);
static void chiamata_barra(Finestra *f, WebKitWebView *v, const char *url);
static void apri_app(const char *id, int grande);
static void controlla_sonno(void);
static void proponi_app(Scheda *s, gboolean dal_menu);
static void proponi_video(Scheda *s, gboolean con_pagina);
static void video_cambiato(Scheda *s);
static gboolean decidi(WebKitWebView *v, WebKitPolicyDecision *d, WebKitPolicyDecisionType tipo, gpointer dati);

static Scheda *scheda_corrente(Finestra *f) {
	int n = f ? gtk_notebook_get_current_page(GTK_NOTEBOOK(f->quaderno)) : -1;
	return n < 0 ? NULL : g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(f->quaderno), n)), "scheda");
}

static Finestra *fin_di(WebKitWebView *v) {
	Scheda *s = v ? g_object_get_data(G_OBJECT(v), "scheda") : NULL;
	return s ? s->fin : NULL;
}

/* ---- indirizzi ---- */

/* schema://host[:porta] di un indirizzo http o https, in minuscolo e senza la porta di default; se no NULL */
static char *origine_di(const char *url) {
	GUri *u = url ? g_uri_parse(url, G_URI_FLAGS_NONE, NULL) : NULL;
	char *o = NULL, *schema = u && g_uri_get_scheme(u) ? g_ascii_strdown(g_uri_get_scheme(u), -1) : NULL;
	const char *host = u ? g_uri_get_host(u) : NULL;
	if (host && *host && (!g_strcmp0(schema, "http") || !g_strcmp0(schema, "https"))) {
		char *h = g_ascii_strdown(host, -1);
		int ipv6 = strchr(h, ':') != NULL, porta = g_uri_get_port(u);
		if (porta == (strcmp(schema, "http") ? 443 : 80)) porta = -1;
		o = porta > 0 ? g_strdup_printf("%s://%s%s%s:%d", schema, ipv6 ? "[" : "", h, ipv6 ? "]" : "", porta)
			: g_strdup_printf("%s://%s%s%s", schema, ipv6 ? "[" : "", h, ipv6 ? "]" : "");
		g_free(h);
	}
	g_free(schema);
	if (u) g_uri_unref(u);
	return o;
}

/* il sito: il dominio che si registra (posta.esempio.it -> esempio.it), con la lista dei suffissi di libsoup.
 * per localhost e gli indirizzi ip, l'host intero */
static char *sito_di(const char *url) {
	char *o = origine_di(url);
	if (!o) return NULL;
	GUri *u = g_uri_parse(o, G_URI_FLAGS_NONE, NULL);
	char *host = g_ascii_strdown(g_uri_get_host(u), -1);
	const char *base = soup_tld_get_base_domain(host, NULL);
	char *sito = g_strdup(base ? base : host);
	g_free(host);
	g_uri_unref(u);
	g_free(o);
	return sito;
}

static gboolean stesso(char *a, char *b) { /* li libera */
	gboolean si = a && b && !strcmp(a, b);
	g_free(a);
	g_free(b);
	return si;
}

/* l'id di un'app: lettere minuscole, cifre e trattini. finisce nel nome di un file e nella riga Exec */
static gboolean id_buono(const char *id) {
	if (!id || !*id || *id == '-' || strlen(id) > 40) return FALSE;
	for (const char *c = id; *c; c++) if (!g_ascii_islower(*c) && !g_ascii_isdigit(*c) && *c != '-') return FALSE;
	return TRUE;
}

/* elenchi di siti in ~/.config/favilla, uno per riga */
static char *file_config(const char *nome) { return g_build_filename(g_get_user_config_dir(), "favilla", nome, NULL); }

static gboolean in_elenco(const char *nome, const char *riga) {
	char *f = file_config(nome), *testo = NULL;
	gboolean trovato = FALSE;
	if (g_file_get_contents(f, &testo, NULL, NULL)) {
		char **righe = g_strsplit(testo, "\n", -1);
		trovato = g_strv_contains((const char *const *)righe, riga);
		g_strfreev(righe);
		g_free(testo);
	}
	g_free(f);
	return trovato;
}

static void aggiungi_a_elenco(const char *nome, const char *riga) {
	char *f = file_config(nome), *d = g_path_get_dirname(f);
	g_mkdir_with_parents(d, 0700);
	FILE *o = fopen(f, "a");
	if (o) { fprintf(o, "%s\n", riga); fclose(o); }
	g_free(d);
	g_free(f);
}

/* ---- le misure ---- */

/* memoria vera (pss, in kB) di favilla e dei processi di webkit, sommata */
static long memoria_kb(int *processi) {
	long totale = 0;
	*processi = 0;
	GDir *d = g_dir_open("/proc", 0, NULL);
	if (!d) return -1;
	const char *nome;
	while ((nome = g_dir_read_name(d))) {
		if (!g_ascii_isdigit(nome[0])) continue;
		char *percorso = g_strdup_printf("/proc/%s/comm", nome), *comm = NULL;
		g_file_get_contents(percorso, &comm, NULL, NULL);
		g_free(percorso);
		if (comm && (g_str_has_prefix(comm, "favilla") || g_str_has_prefix(comm, "WebKit"))) {
			char *rollup = NULL;
			percorso = g_strdup_printf("/proc/%s/smaps_rollup", nome);
			if (g_file_get_contents(percorso, &rollup, NULL, NULL)) {
				char *pss = strstr(rollup, "\nPss:");
				if (pss) { totale += atol(pss + 5); (*processi)++; }
				g_free(rollup);
			}
			g_free(percorso);
		}
		g_free(comm);
	}
	g_dir_close(d);
	return totale;
}

static void scrivi_risultati(void) {
	int processi;
	long kb = memoria_kb(&processi);
	printf("{\"avvio_s\": %.2f, \"memoria_mb\": %.1f, \"processi\": %d, \"schede\": [\n",
	       (g_get_monotonic_time() - avvio) / 1e6, kb / 1024.0, processi);
	for (guint i = 0; i < schede->len; i++) {
		Scheda *s = g_ptr_array_index(schede, i);
		const char *titolo = s->vista ? webkit_web_view_get_title(s->vista) : s->titolo;
		char *t = g_strescape(titolo ? titolo : "", NULL);
		/* l'indirizzo dove la pagina e' arrivata (dopo i rimandi, e cerca:testo diventato ricerca) */
		const char *dove = s->vista && webkit_web_view_get_uri(s->vista) ? webkit_web_view_get_uri(s->vista) : s->url;
		char *u = g_strescape(dove ? dove : "", NULL);
		printf("  {\"url\": \"%s\", \"caricata\": %s, \"secondi\": %.2f, \"titolo\": \"%s\", \"processo\": \"%s\", \"addormentata\": %s}%s\n",
		       u, s->finito ? "true" : "false", s->secondi, t, s->fine_processo ? s->fine_processo : "vivo",
		       s->addormentata ? "true" : "false", i + 1 < schede->len ? "," : "");
		g_free(t);
		g_free(u);
	}
	printf("]}\n");
	fflush(stdout);
}

static gboolean fine_misura(gpointer forzata) {
	static int fatto;
	if (fatto) return G_SOURCE_REMOVE;
	/* le pagine di prova scrivono il risultato nel titolo: finche' calcolano, aspetto */
	for (guint i = 0; !forzata && i < schede->len; i++) {
		Scheda *s = g_ptr_array_index(schede, i);
		const char *t = s->vista ? webkit_web_view_get_title(s->vista) : NULL;
		if (t && g_str_has_suffix(t, "in corso")) return G_SOURCE_CONTINUE;
	}
	fatto = 1;
	scrivi_risultati();
	g_application_quit(applicazione);
	return G_SOURCE_REMOVE;
}

/* in misura: quando tutte le schede hanno finito, aspetto 5 s che i processi si assestino */
static void controlla_fine(void) {
	if (!misura) return;
	for (guint i = 0; i < schede->len; i++)
		if (!((Scheda *)g_ptr_array_index(schede, i))->finito) return;
	g_timeout_add_seconds(5, fine_misura, NULL); /* poi ricontrolla ogni 5 s */
}

/* ---- la barra in alto e le pagine ---- */

/* nell'app: il lucchetto e l'origine vera della pagina, che la pagina non puo' cambiare */
static void mostra_origine(Finestra *f, const char *uri) {
	char *o = origine_di(uri);
	gboolean protetto = o && g_str_has_prefix(o, "https://");
	gtk_label_set_text(GTK_LABEL(f->origine), o ? strstr(o, "//") + 2 : "");
	gtk_image_set_from_icon_name(GTK_IMAGE(f->lucchetto), protetto ? "channel-secure-symbolic" : "channel-insecure-symbolic",
		GTK_ICON_SIZE_MENU);
	gtk_widget_set_tooltip_text(f->lucchetto, protetto ? _("Collegamento protetto") : _("Collegamento non protetto"));
	gtk_widget_set_visible(f->lucchetto, o != NULL);
	g_free(o);
}

/* nella barra l'indirizzo della pagina; per la nuova scheda niente, si vede "Cerca o scrivi un indirizzo" */
static void mostra_indirizzo(Finestra *f, const char *uri) {
	if (f->app) mostra_origine(f, uri);
	else gtk_entry_set_text(GTK_ENTRY(f->indirizzo), uri && !nuova_scheda_uri(uri) ? uri : "");
}

static void caricamento(WebKitWebView *v, WebKitLoadEvent evento, gpointer dati) {
	Scheda *s = dati;
	if (evento == WEBKIT_LOAD_STARTED) {
		s->inizio = g_get_monotonic_time();
		g_clear_pointer(&s->video, g_free); /* ricaricata, la pagina puo' riproporre il video */
		s->provvisorio = 1;
		/* nell'app, un link o un modulo verso un altro sito (della pagina, non di un riquadro: solo la pagina fa
		 * partire questo evento) si ferma qui e va nel browser. la richiesta e' gia' partita: il browser la rifa' */
		gboolean via = s->fuori && !g_strcmp0(s->fuori, webkit_web_view_get_uri(v));
		char *uri = g_steal_pointer(&s->fuori);
		if (via) {
			webkit_web_view_stop_loading(v);
			apri_nel_browser(uri);
			g_free(uri);
			return;
		}
		g_free(uri);
	}
	if (evento == WEBKIT_LOAD_COMMITTED) {
		s->provvisorio = 0;
		s->scaricati = 0;
		const char *uri = webkit_web_view_get_uri(v);
		if (s == scheda_corrente(s->fin) && sito_di_chiamata(uri)) chiamata_barra(s->fin, v, uri);
	}
	if (evento == WEBKIT_LOAD_FINISHED && !s->finito) {
		s->finito = 1;
		s->secondi = (g_get_monotonic_time() - s->inizio) / 1e6;
		controlla_fine();
	}
	/* nell'app l'origine cambia solo quando la pagina nuova arriva davvero: prima si vede ancora la vecchia */
	if (s == scheda_corrente(s->fin) && (!s->fin->app || evento == WEBKIT_LOAD_COMMITTED))
		mostra_indirizzo(s->fin, webkit_web_view_get_uri(v));
	if (evento == WEBKIT_LOAD_FINISHED) {
		controlla_sonno();
		/* prima il video: se la barra lo propone, l'app aspetta un'altra volta */
		if (!misura && s == scheda_corrente(s->fin)) proponi_video(s, TRUE);
		if (!s->fin->app && !misura && s == scheda_corrente(s->fin)) proponi_app(s, FALSE);
	}
}

static void uri_cambiato(WebKitWebView *v, GParamSpec *p, Scheda *s) {
	(void)p;
	/* durante un caricamento l'indirizzo e' gia' quello nuovo: si aspetta. dopo, cambia nella stessa pagina (#, history) */
	if (s->fin->app && !s->provvisorio && s == scheda_corrente(s->fin)) mostra_origine(s->fin, webkit_web_view_get_uri(v));
	video_cambiato(s);
}

/* il processo che disegna la pagina e' morto: segno perche' e conto la scheda come finita */
static void processo_finito(WebKitWebView *v, WebKitWebProcessTerminationReason motivo, gpointer dati) {
	(void)v;
	Scheda *s = dati;
	s->fine_processo = motivo == WEBKIT_WEB_PROCESS_CRASHED ? "crash"
		: motivo == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "troppa memoria" : "chiuso";
	if (!s->finito) { s->finito = 1; controlla_fine(); }
}

static void titolo_cambiato(WebKitWebView *v, GParamSpec *p, Scheda *s) {
	(void)p;
	const char *t = webkit_web_view_get_title(v);
	g_free(s->titolo);
	s->titolo = g_strdup(t);
	gtk_label_set_text(GTK_LABEL(s->etichetta), t && *t ? t : _("Nuova scheda"));
}

/* senza rete: una pagina nostra, semplice, al posto di quella d'errore di webkit. Riprova e' un link
 * all'indirizzo che non si e' caricato (location.reload() qui ricarica una pagina vuota) */
static const char *pagina_offline =
	"<!doctype html><html lang=\"%s\"><head><meta charset=\"utf-8\"><title>%s</title><style>"
	"html,body{margin:0;background:#FFFFFF;color:#141414;font-family:\"Noto Sans\",sans-serif}"
	"main{max-width:520px;margin:0 auto;padding:18vh 24px 24px}h1{font-size:22px;font-weight:600;margin:0 0 8px}"
	"p{color:#5E5E5E;margin:0 0 24px;overflow-wrap:anywhere}a{display:inline-block;padding:8px 20px;color:#141414;"
	"text-decoration:none;border:1px solid #DCDCDC;border-radius:6px;outline:none}a:hover,a:focus{background:#F2F2F2;border-color:#5E5E5E}"
	"</style></head><body><main><h1>%s</h1><p>%s</p>"
	"<a href=\"%s\">%s</a></main><script>document.querySelector('a').focus()</script></body></html>";
#define TITOLO_OFFLINE _("Non c'è connessione")
#define TITOLO_CERTIFICATO _("Collegamento non sicuro")

/* la pagina nostra al posto di uri: titolo e frase, con %s per il nome del sito */
static void pagina_errore(WebKitWebView *v, const char *uri, const char *titolo, const char *frase) {
	char *o = origine_di(uri);
	char *host = g_markup_escape_text(strstr(o, "//") + 2, -1), *indirizzo = g_markup_escape_text(uri, -1);
	char *testo = g_strdup_printf(frase, host), *html = g_strdup_printf(pagina_offline, lingua, titolo, titolo, testo, indirizzo, _("Riprova"));
	webkit_web_view_load_alternate_html(v, html, uri, NULL);
	g_free(testo);
	g_free(indirizzo);
	g_free(html);
	g_free(host);
	g_free(o);
}

static gboolean caricamento_fallito(WebKitWebView *v, WebKitLoadEvent e, char *uri, GError *err, gpointer dati) {
	(void)e;
	((Scheda *)dati)->provvisorio = 0;
	/* fermate da favilla stessa, o diventate un file da scaricare: non sono errori */
	if (err->domain == WEBKIT_POLICY_ERROR || err->domain == WEBKIT_DOWNLOAD_ERROR
		|| g_error_matches(err, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED)) return FALSE;
	char *o = origine_di(uri);
	if (!o) return FALSE;
	fprintf(stderr, "favilla: %s non si carica: %s\n", o, err->message);
	g_free(o);
	pagina_errore(v, uri, TITOLO_OFFLINE, _("Non riesco a raggiungere %s. Controlla la rete e riprova."));
	return TRUE;
}

/* certificato non valido: non e' la rete che manca, lo si dice. la pagina vera non si apre */
static gboolean certificato_sbagliato(WebKitWebView *v, char *uri, GTlsCertificate *c, GTlsCertificateFlags errori, gpointer dati) {
	(void)c;
	((Scheda *)dati)->provvisorio = 0;
	char *o = origine_di(uri);
	if (!o) return FALSE;
	fprintf(stderr, "favilla: %s ha un certificato non valido (%u)\n", o, errori);
	g_free(o);
	pagina_errore(v, uri, TITOLO_CERTIFICATO, _("Il certificato di %s non è valido: questa rete potrebbe non portarti "
		"davvero a quel sito. Succede con le reti di bar e alberghi che chiedono di entrare prima, o se qualcuno si mette in mezzo."));
	return TRUE;
}

/* ---- la barra delle domande ----
 * una per volta: le password, l'app, i file scaricati. i pulsanti li aggiunge chi la apre */
static struct Proposta *proposta_attesa;
static void proposta_libera(struct Proposta *p);

/* quello che la barra sta chiedendo: dove, per quale vista e origine, la password da salvare o i conti tra cui
 * scegliere, il file scaricato o l'app aggiunta */
static struct { Finestra *fin; WebKitWebView *vista; char *origine, *utente, *password, *dato; GList *conti; int video; } attesa;

static void barra_chiudi(void) {
	if (attesa.fin) gtk_widget_hide(attesa.fin->barra);
	attesa.fin = NULL;
	if (attesa.vista) g_object_remove_weak_pointer(G_OBJECT(attesa.vista), (gpointer *)&attesa.vista);
	attesa.vista = NULL;
	g_clear_pointer(&attesa.origine, g_free);
	g_clear_pointer(&attesa.utente, g_free);
	g_clear_pointer(&attesa.password, secret_password_free); /* la cancella dalla memoria prima di liberarla */
	g_clear_pointer(&attesa.dato, g_free);
	g_list_free_full(attesa.conti, g_object_unref);
	attesa.conti = NULL;
	attesa.video = 0;
	if (proposta_attesa) { proposta_libera(proposta_attesa); proposta_attesa = NULL; }
}

/* la barra chiede una password da salvare o il conto da scegliere: un'altra domanda, anche da un'altra finestra,
 * non la butta via. aspetta che la persona risponda */
static gboolean barra_password(void) {
	return attesa.fin && (attesa.password || attesa.conti) && gtk_widget_get_visible(attesa.fin->barra);
}

static gboolean barra_apri(Finestra *f, WebKitWebView *v, const char *origine, const char *testo) {
	if (barra_password()) return FALSE;
	barra_chiudi();
	if (!f) return FALSE;
	attesa.fin = f;
	attesa.vista = v;
	if (v) g_object_add_weak_pointer(G_OBJECT(v), (gpointer *)&attesa.vista);
	attesa.origine = g_strdup(origine);
	gtk_label_set_text(GTK_LABEL(f->barra_testo), testo);
	GList *figli = gtk_container_get_children(GTK_CONTAINER(f->barra_pulsanti));
	for (GList *l = figli; l; l = l->next) gtk_widget_destroy(l->data);
	g_list_free(figli);
	return TRUE;
}

static GtkWidget *barra_pulsante(const char *etichetta, GCallback cb, gpointer dati) {
	if (!attesa.fin) return NULL;
	GtkWidget *b = gtk_button_new_with_mnemonic(etichetta);
	g_signal_connect(b, "clicked", cb, dati);
	gtk_box_pack_start(GTK_BOX(attesa.fin->barra_pulsanti), b, FALSE, FALSE, 0);
	return b;
}

static void barra_mostra(void) {
	if (attesa.fin) gtk_widget_show_all(attesa.fin->barra);
}

/* una frase sola, con Chiudi */
static void barra_avviso(Finestra *f, const char *testo) {
	if (!barra_apri(f, NULL, NULL, testo)) return;
	barra_pulsante(_("_Chiudi"), G_CALLBACK(barra_chiudi), NULL);
	barra_mostra();
}

/* ---- le password ----
 * stanno nel portachiavi del sistema, una per origine (https://sito.it) e nome utente. la pagina (password.js) dice
 * quando c'e' un modulo e quando lo si manda; favilla cerca, chiede nella barra, salva e riempie.
 * nessuna password va mai nei messaggi d'errore o nell'output. */
static const SecretSchema schema_password = {
	"org.resurgo.Favilla.Password", SECRET_SCHEMA_NONE,
	{{"origine", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"utente", SECRET_SCHEMA_ATTRIBUTE_STRING}, {NULL, 0}}
};

/* solo https, o http sul computer stesso. l'origine e' quella di location.origin: schema://host[:porta], niente percorso */
static gboolean origine_buona(const char *o) {
	if (!o) return FALSE;
	const char *host = g_str_has_prefix(o, "https://") ? o + 8 : g_str_has_prefix(o, "http://") ? o + 7 : NULL;
	if (!host || !*host || strchr(host, '/') || strchr(host, '?') || strchr(host, '#') || strchr(host, '@')) return FALSE;
	if (g_str_has_prefix(o, "https://")) return TRUE;
	for (const char **l = (const char *[]){"localhost", "127.0.0.1", "[::1]", NULL}; *l; l++) {
		size_t n = strlen(*l);
		if (!strncmp(host, *l, n) && (!host[n] || host[n] == ':')) return TRUE;
	}
	return FALSE;
}

/* keepassxc fa da portachiavi: lo ha scelto la persona (resurgo-password keepassxc) ed e' installato */
static gboolean con_keepassxc(void) {
	char *f = g_build_filename(g_get_user_data_dir(), "dbus-1", "services", "org.freedesktop.secrets.service", NULL);
	gboolean si = g_file_test(f, G_FILE_TEST_EXISTS) && g_file_test("/usr/bin/keepassxc", G_FILE_TEST_IS_EXECUTABLE);
	g_free(f);
	return si;
}

/* l'impronta di quello che favilla ha messo nella pagina: se la persona lo manda uguale non si chiede di salvarlo */
static char *impronta(const char *origine, const char *utente, const char *password) {
	char *tutto = g_strjoin("\n", origine, utente, password, NULL);
	char *h = g_compute_checksum_for_string(G_CHECKSUM_SHA256, tutto, -1);
	secret_password_free(tutto);
	return h;
}

static void apri_keepassxc(void) {
	g_spawn_command_line_async("keepassxc", NULL);
	barra_chiudi();
}

/* keepassxc chiuso o bloccato: lo si dice invece di fallire. con gnome-keyring solo una riga d'errore */
static void portachiavi_chiuso(WebKitWebView *v, const char *origine, const GError *err) {
	if (err) fprintf(stderr, "favilla: portachiavi: %s\n", err->message);
	if (!v || !con_keepassxc()) return;
	if (!barra_apri(fin_di(v), v, origine, _("Apri KeePassXC per usare le password salvate."))) return;
	barra_pulsante(_("_Apri KeePassXC"), G_CALLBACK(apri_keepassxc), NULL);
	barra_pulsante(_("_Non ora"), G_CALLBACK(barra_chiudi), NULL);
	barra_mostra();
}

/* --- riempire */
typedef struct { WebKitWebView *vista; char *origine; } Richiesta;

static Richiesta *richiesta(WebKitWebView *v, const char *origine) {
	Richiesta *r = g_new0(Richiesta, 1);
	r->vista = v;
	g_object_add_weak_pointer(G_OBJECT(v), (gpointer *)&r->vista);
	r->origine = g_strdup(origine);
	return r;
}

static void richiesta_libera(Richiesta *r) {
	if (r->vista) g_object_remove_weak_pointer(G_OBJECT(r->vista), (gpointer *)&r->vista);
	g_free(r->origine);
	g_free(r);
}

/* la password arrivata dal portachiavi va nella pagina, nel mondo di password.js, che ricontrolla l'origine */
static void segreto_caricato(GObject *o, GAsyncResult *ris, gpointer dati) {
	Richiesta *r = dati;
	SecretItem *item = SECRET_ITEM(o);
	GError *err = NULL;
	if (!secret_item_load_secret_finish(item, ris, &err)) {
		portachiavi_chiuso(r->vista, r->origine, err);
		g_error_free(err);
	} else {
		SecretValue *valore = secret_item_get_secret(item);
		GHashTable *attr = secret_item_get_attributes(item);
		const char *utente = g_hash_table_lookup(attr, "utente"), *password = valore ? secret_value_get_text(valore) : NULL;
		Scheda *s = r->vista ? g_object_get_data(G_OBJECT(r->vista), "scheda") : NULL;
		if (s && password && !g_strcmp0(g_hash_table_lookup(attr, "origine"), r->origine)) {
			GVariantDict d;
			g_variant_dict_init(&d, NULL);
			g_variant_dict_insert(&d, "origine", "s", r->origine);
			g_variant_dict_insert(&d, "utente", "s", utente ? utente : "");
			g_variant_dict_insert(&d, "password", "s", password);
			webkit_web_view_call_async_javascript_function(r->vista,
				"return window.favillaRiempi ? favillaRiempi(origine, utente, password) : false;", -1,
				g_variant_dict_end(&d), MONDO, NULL, NULL, NULL, NULL);
			g_free(s->riempito);
			s->riempito = impronta(r->origine, utente ? utente : "", password);
		}
		if (valore) secret_value_unref(valore);
		g_hash_table_unref(attr);
	}
	richiesta_libera(r);
}

static void riempi(WebKitWebView *v, const char *origine, SecretItem *item) {
	secret_item_load_secret(item, NULL, segreto_caricato, richiesta(v, origine));
}

static void conto_scelto(GtkButton *b, gpointer dati) {
	(void)b;
	if (attesa.vista) riempi(attesa.vista, attesa.origine, dati);
	barra_chiudi();
}

static void cercati(GObject *o, GAsyncResult *ris, gpointer dati) {
	Richiesta *r = dati;
	GError *err = NULL;
	/* niente filtro sui chiusi: dopo il permesso dato in keepassxc l'oggetto puo' dirsi ancora chiuso. se lo e'
	 * davvero, caricare la password non riesce e lo si dice */
	GList *trovati = secret_service_search_finish(SECRET_SERVICE(o), ris, &err);
	if (err) {
		portachiavi_chiuso(r->vista, r->origine, err);
		g_error_free(err);
	}
	if (r->vista && trovati && !trovati->next) {
		riempi(r->vista, r->origine, trovati->data);
	} else if (r->vista && trovati) {
		/* piu' conti: si riempie quando la persona sceglie quale */
		char *testo = g_strdup_printf(_("Con quale nome vuoi entrare in %s?"), strstr(r->origine, "//") + 2);
		gboolean aperta = barra_apri(fin_di(r->vista), r->vista, r->origine, testo);
		g_free(testo);
		for (GList *l = trovati; aperta && l; l = l->next) {
			GHashTable *attr = secret_item_get_attributes(l->data);
			const char *u = g_hash_table_lookup(attr, "utente");
			char **pezzi = g_strsplit(u && *u ? u : _("(senza nome)"), "_", -1);
			char *etichetta = g_strjoinv("__", pezzi), *conmnemonico = g_strconcat("_", etichetta, NULL);
			attesa.conti = g_list_append(attesa.conti, g_object_ref(l->data));
			barra_pulsante(conmnemonico, G_CALLBACK(conto_scelto), l->data);
			g_free(conmnemonico);
			g_free(etichetta);
			g_strfreev(pezzi);
			g_hash_table_unref(attr);
		}
		barra_pulsante(_("_Non ora"), G_CALLBACK(barra_chiudi), NULL);
		barra_mostra();
	}
	g_list_free_full(trovati, g_object_unref);
	richiesta_libera(r);
}

static void servizio_pronto(GObject *o, GAsyncResult *ris, gpointer dati) {
	(void)o;
	Richiesta *r = dati;
	GError *err = NULL;
	SecretService *servizio = secret_service_get_finish(ris, &err);
	if (!servizio) {
		portachiavi_chiuso(r->vista, r->origine, err);
		g_error_free(err);
		richiesta_libera(r);
		return;
	}
	/* keepassxc bloccato non trova niente e non da' errore: lo si vede dalle raccolte, tutte chiuse */
	gboolean aperta = FALSE;
	GList *raccolte = secret_service_get_collections(servizio);
	for (GList *l = raccolte; l; l = l->next) aperta |= !secret_collection_get_locked(l->data);
	g_list_free_full(raccolte, g_object_unref);
	if (!aperta) {
		portachiavi_chiuso(r->vista, r->origine, NULL);
		richiesta_libera(r);
	} else {
		/* con UNLOCK keepassxc chiede alla persona se dare a favilla le password di questo sito (se non l'ha gia' fatto) */
		GHashTable *attr = secret_attributes_build(&schema_password, "origine", r->origine, NULL);
		secret_service_search(servizio, &schema_password, attr, SECRET_SEARCH_ALL | SECRET_SEARCH_UNLOCK, NULL, cercati, r);
		g_hash_table_unref(attr);
	}
	g_object_unref(servizio);
}

/* il collegamento al portachiavi si rifa' ogni volta: keepassxc si apre e si chiude, e chi risponde cambia */
static void portachiavi(GAsyncReadyCallback cb, gpointer dati) {
	secret_service_disconnect();
	secret_service_get(SECRET_SERVICE_OPEN_SESSION | SECRET_SERVICE_LOAD_COLLECTIONS, NULL, cb, dati);
}

/* --- salvare */
static void salvata(GObject *o, GAsyncResult *ris, gpointer dati) {
	(void)o;
	Richiesta *r = dati;
	GError *err = NULL;
	if (!secret_password_store_finish(ris, &err)) {
		if (con_keepassxc()) {
			portachiavi_chiuso(r->vista, r->origine, err);
		} else {
			fprintf(stderr, "favilla: password non salvata: %s\n", err->message);
			barra_avviso(fin_di(r->vista), _("Non sono riuscito a salvare la password."));
		}
		g_error_free(err);
	}
	richiesta_libera(r);
}

static void salva(void) {
	if (attesa.vista && attesa.password) {
		char *etichetta = g_strdup_printf("%s (%s)", strstr(attesa.origine, "//") + 2, attesa.utente);
		secret_service_disconnect();
		secret_password_store(&schema_password, SECRET_COLLECTION_DEFAULT, etichetta, attesa.password, NULL, salvata,
			richiesta(attesa.vista, attesa.origine), "origine", attesa.origine, "utente", attesa.utente, NULL);
		g_free(etichetta);
	}
	barra_chiudi();
}

static void mai_per_questo_sito(void) {
	aggiungi_a_elenco("mai-password", attesa.origine);
	barra_chiudi();
}

/* la persona ha mandato un modulo con la password */
static void proponi(WebKitWebView *v, Scheda *s, const char *origine, const char *utente, const char *password) {
	if (!password || !*password || in_elenco("mai-password", origine)) return;
	char *h = impronta(origine, utente, password);
	gboolean uguale = !g_strcmp0(h, s->riempito);
	g_free(h);
	/* gia' chiesto (lo stesso invio arriva dal clic e dal modulo), o e' quella che favilla ha messo */
	if (uguale || (attesa.password && attesa.vista == v && !strcmp(attesa.origine, origine)
		&& !strcmp(attesa.utente, utente) && !strcmp(attesa.password, password))) return;
	char *testo = g_strdup_printf(_("Salvare la password per %s?"), strstr(origine, "//") + 2);
	if (attesa.fin == s->fin) barra_chiudi(); /* una password nuova nella stessa finestra prende il posto della vecchia */
	gboolean aperta = barra_apri(s->fin, v, origine, testo);
	g_free(testo);
	if (!aperta) return;
	attesa.utente = g_strdup(utente);
	attesa.password = g_strdup(password);
	barra_pulsante(_("_Salva"), G_CALLBACK(salva), NULL);
	barra_pulsante(_("_Non ora"), G_CALLBACK(barra_chiudi), NULL);
	barra_pulsante(_("_Mai per questo sito"), G_CALLBACK(mai_per_questo_sito), NULL);
	barra_mostra();
}

static char *campo(JSCValue *v, const char *nome) {
	JSCValue *c = jsc_value_object_get_property(v, nome);
	char *t = jsc_value_is_string(c) ? jsc_value_to_string(c) : NULL;
	g_object_unref(c);
	return t;
}

/* i messaggi di password.js: arrivano solo dal suo mondo, che la pagina non raggiunge */
static void messaggio_password(WebKitUserContentManager *m, WebKitJavascriptResult *js, gpointer dati) {
	(void)m;
	Scheda *s = dati;
	JSCValue *v = webkit_javascript_result_get_js_value(js);
	if (!s->vista || !jsc_value_is_object(v)) return;
	char *tipo = campo(v, "tipo"), *origine = campo(v, "origine");
	if (tipo && origine_buona(origine)) {
		if (!strcmp(tipo, "modulo")) {
			portachiavi(servizio_pronto, richiesta(s->vista, origine));
		} else if (!strcmp(tipo, "invio")) {
			char *utente = campo(v, "utente"), *password = campo(v, "password");
			proponi(s->vista, s, origine, utente ? utente : "", password);
			g_free(utente);
			secret_password_free(password);
		}
	}
	g_free(tipo);
	g_free(origine);
}

/* ---- prendere un file dalla rete, con un limite (manifest e icone delle app) ----
 * senza cookie e senza rimandi: un rimando potrebbe portare a un indirizzo della rete di casa */
typedef void (*Preso)(GBytes *b, gpointer dati); /* b NULL: non riuscito */
typedef struct { GByteArray *buf; gsize limite; Preso cb; gpointer dati; SoupMessage *m; } Presa;

static void presa_fine(Presa *p, gboolean ok) {
	GBytes *b = ok ? g_byte_array_free_to_bytes(p->buf) : NULL;
	if (!ok) g_byte_array_unref(p->buf);
	p->cb(b, p->dati);
	if (b) g_bytes_unref(b);
	g_object_unref(p->m);
	g_free(p);
}

static void letto(GObject *o, GAsyncResult *ris, gpointer dati) {
	Presa *p = dati;
	GBytes *b = g_input_stream_read_bytes_finish(G_INPUT_STREAM(o), ris, NULL);
	gsize n = b ? g_bytes_get_size(b) : 0;
	if (n && p->buf->len + n <= p->limite) {
		g_byte_array_append(p->buf, g_bytes_get_data(b, NULL), n);
		g_bytes_unref(b);
		g_input_stream_read_bytes_async(G_INPUT_STREAM(o), 16384, G_PRIORITY_DEFAULT, NULL, letto, p);
		return;
	}
	if (b) g_bytes_unref(b);
	g_input_stream_close(G_INPUT_STREAM(o), NULL, NULL);
	g_object_unref(o);
	presa_fine(p, b && !n); /* finito senza passare il limite */
}

static void inviato(GObject *o, GAsyncResult *ris, gpointer dati) {
	Presa *p = dati;
	GInputStream *in = soup_session_send_finish(SOUP_SESSION(o), ris, NULL);
	if (!in || soup_message_get_status(p->m) != SOUP_STATUS_OK) {
		if (in) g_object_unref(in);
		presa_fine(p, FALSE);
		return;
	}
	g_input_stream_read_bytes_async(in, 16384, G_PRIORITY_DEFAULT, NULL, letto, p);
}

static void prendi(const char *url, gsize limite, Preso cb, gpointer dati) {
	SoupMessage *m = url ? soup_message_new("GET", url) : NULL;
	if (!m) { cb(NULL, dati); return; }
	soup_message_add_flags(m, SOUP_MESSAGE_NO_REDIRECT);
	Presa *p = g_new0(Presa, 1);
	p->buf = g_byte_array_new();
	p->limite = limite;
	p->cb = cb;
	p->dati = dati;
	p->m = m;
	soup_session_send_async(sessione, m, G_PRIORITY_DEFAULT, NULL, inviato, p);
}

/* ---- le app web ---- */

static void app_libera(App *a) {
	if (!a) return;
	g_free(a->id);
	g_free(a->nome);
	g_free(a->url);
	g_free(a->icona);
	g_free(a);
}

static char *file_app(const char *id) {
	char *nome = g_strconcat(PREFISSO_APP, id, ".desktop", NULL);
	char *f = g_build_filename(g_get_user_data_dir(), "applications", nome, NULL);
	g_free(nome);
	return f;
}

/* l'app ID: prima quella della persona (che puo' anche nascondere una di partenza), poi quelle di sistema */
static GDesktopAppInfo *info_app(const char *id) {
	if (!id_buono(id)) return NULL;
	char *f = file_app(id);
	GDesktopAppInfo *i = g_file_test(f, G_FILE_TEST_EXISTS) ? g_desktop_app_info_new_from_filename(f) : NULL;
	if (!i && !g_file_test(f, G_FILE_TEST_EXISTS)) {
		char *nome = g_strconcat(PREFISSO_APP, id, ".desktop", NULL);
		i = g_desktop_app_info_new(nome);
		g_free(nome);
	}
	g_free(f);
	if (i && g_desktop_app_info_get_is_hidden(i)) g_clear_object(&i);
	return i;
}

static App *app_da_id(const char *id) {
	GDesktopAppInfo *i = info_app(id);
	if (!i) return NULL;
	App *a = g_new0(App, 1);
	a->id = g_strdup(id);
	a->nome = g_strdup(g_app_info_get_name(G_APP_INFO(i)));
	a->url = g_desktop_app_info_get_string(i, "X-Resurgo-Url");
	char *icona = g_desktop_app_info_get_string(i, "Icon");
	if (icona && g_path_is_absolute(icona) && g_file_test(icona, G_FILE_TEST_IS_REGULAR)) a->icona = icona;
	else g_free(icona);
	g_object_unref(i);
	char *o = origine_di(a->url);
	if (!o) { app_libera(a); a = NULL; } /* solo http e https */
	g_free(o);
	return a;
}

static char *id_di(GAppInfo *i) {
	const char *d = g_app_info_get_id(i);
	if (!d || !g_str_has_prefix(d, PREFISSO_APP) || !g_str_has_suffix(d, ".desktop")) return NULL;
	char *id = g_strndup(d + strlen(PREFISSO_APP), strlen(d) - strlen(PREFISSO_APP) - strlen(".desktop"));
	if (!id_buono(id)) g_clear_pointer(&id, g_free);
	return id;
}

static gint per_nome(gconstpointer a, gconstpointer b) {
	return g_utf8_collate(g_app_info_get_name((GAppInfo *)a), g_app_info_get_name((GAppInfo *)b));
}

/* tutte le app web, in ordine di nome */
static GList *app_tutte(void) {
	GList *tutte = g_app_info_get_all(), *nostre = NULL;
	for (GList *l = tutte; l; l = l->next) {
		char *id = id_di(l->data);
		if (id && G_IS_DESKTOP_APP_INFO(l->data) && !g_desktop_app_info_get_is_hidden(l->data))
			nostre = g_list_insert_sorted(nostre, g_object_ref(l->data), per_nome);
		g_free(id);
	}
	g_list_free_full(tutte, g_object_unref);
	return nostre;
}

/* il nome dell'app che ha gia' questa origine, se c'e' */
static char *app_con_origine(const char *origine) {
	char *nome = NULL;
	GList *tutte = app_tutte();
	for (GList *l = tutte; l && !nome; l = l->next) {
		char *u = g_desktop_app_info_get_string(l->data, "X-Resurgo-Url");
		if (stesso(origine_di(u), g_strdup(origine))) nome = g_strdup(g_app_info_get_name(l->data));
		g_free(u);
	}
	g_list_free_full(tutte, g_object_unref);
	return nome;
}

/* --- aggiungere un sito come app */
typedef struct Proposta {
	WebKitWebView *vista;
	char *origine, *sito, *url, *nome, *icona, *manifest;
	gboolean dal_menu;
} Proposta;

static void proposta_libera(Proposta *p) {
	if (p->vista) g_object_remove_weak_pointer(G_OBJECT(p->vista), (gpointer *)&p->vista);
	g_free(p->origine);
	g_free(p->sito);
	g_free(p->url);
	g_free(p->nome);
	g_free(p->icona);
	g_free(p->manifest);
	g_free(p);
}

/* un indirizzo che viene dal sito (manifest, icona): https, o della stessa origine della pagina */
static gboolean indirizzo_buono(const char *url, const char *origine) {
	char *o = origine_di(url);
	gboolean si = o && (g_str_has_prefix(o, "https://") || !strcmp(o, origine));
	g_free(o);
	return si;
}

/* il nome dal sito: niente caratteri di controllo, al massimo 30 caratteri */
static char *pulisci(const char *t) {
	if (!t) return NULL;
	char *v = g_utf8_make_valid(t, -1);
	for (char *c = v; *c; c++) if ((guchar)*c < 0x20 || *c == 0x7f) *c = ' ';
	if (g_utf8_strlen(v, -1) > 30) {
		char *c = g_utf8_substring(v, 0, 30);
		g_free(v);
		v = c;
	}
	g_strstrip(v);
	if (!*v) g_clear_pointer(&v, g_free);
	return v;
}

/* la pagina dice dov'e' il manifest e qual e' la sua icona migliore. gira nel mondo di favilla, ma il documento e'
 * della pagina: tutto quello che torna va controllato */
static const char *raccogli_js =
	"const m = document.querySelector('link[rel~=\"manifest\"]');"
	"let icona = '', meglio = -1;"
	"for (const e of document.querySelectorAll('link[rel~=\"icon\"], link[rel~=\"apple-touch-icon\"]')) {"
	"	if (!/\\.(png|jpe?g)($|\\?)/i.test(e.href) && !/png|jpe?g/i.test(e.type)) continue;"
	"	const n = parseInt(e.getAttribute('sizes')) || (/apple/.test(e.rel) ? 180 : 16);"
	"	const p = n >= 128 ? 10000 - n : n;"
	"	if (p > meglio) { meglio = p; icona = e.href; }"
	"}"
	"return {manifest: m ? m.href : '', titolo: document.title, url: location.href, icona: icona};";

static void aggiungi_app(void);

/* la barra: "Vuoi X come app?" */
static void chiedi(Proposta *p) {
	char *nome = pulisci(p->nome);
	g_free(p->nome);
	p->nome = nome ? nome : g_strdup(strstr(p->origine, "//") + 2);
	Finestra *f = fin_di(p->vista);
	/* intanto la barra ha cominciato a chiedere altro (una password): l'app aspetta un'altra volta */
	if (!f || (!p->dal_menu && gtk_widget_get_visible(f->barra))) { proposta_libera(p); return; }
	char *testo = g_strdup_printf(_("Vuoi %s come app? Si apre nella sua finestra e la trovi nella barra."), p->nome);
	gboolean aperta = barra_apri(f, p->vista, p->origine, testo);
	g_free(testo);
	if (!aperta) { proposta_libera(p); return; }
	proposta_attesa = p;
	barra_pulsante(_("_Aggiungi"), G_CALLBACK(aggiungi_app), NULL);
	barra_pulsante(_("_No"), G_CALLBACK(barra_chiudi), NULL);
	barra_mostra();
	/* una volta sola per sito: chi dice No, o lascia stare, non se lo sente richiedere */
	if (!p->dal_menu) aggiungi_a_elenco("app-chieste", p->sito);
}

/* l'icona migliore del manifest: png o jpeg, per tutti gli usi, la piu' piccola da 128 in su, se no la piu' grande */
static char *icona_dal_manifest(JSCValue *m, const char *base) {
	JSCValue *icone = jsc_value_object_get_property(m, "icons");
	char *meglio = NULL;
	int punti = -1;
	if (jsc_value_is_array(icone)) {
		JSCValue *lv = jsc_value_object_get_property(icone, "length");
		int n = MIN(jsc_value_to_int32(lv), 50);
		g_object_unref(lv);
		for (int k = 0; k < n; k++) {
			JSCValue *i = jsc_value_object_get_property_at_index(icone, k);
			char *src = jsc_value_is_object(i) ? campo(i, "src") : NULL;
			char *lati = src ? campo(i, "sizes") : NULL, *tipo = src ? campo(i, "type") : NULL, *uso = src ? campo(i, "purpose") : NULL;
			int lato = lati ? atoi(lati) : 0, p = lato >= 128 ? 10000 - lato : lato;
			gboolean buona = src && (!tipo || !strcmp(tipo, "image/png") || !strcmp(tipo, "image/jpeg"))
				&& (!uso || strstr(uso, "any")) && !g_str_has_suffix(src, ".svg") && !g_str_has_suffix(src, ".webp");
			if (buona && p > punti) {
				char *u = g_uri_resolve_relative(base, src, G_URI_FLAGS_NONE, NULL);
				if (u) { punti = p; g_free(meglio); meglio = u; }
			}
			g_free(src);
			g_free(lati);
			g_free(tipo);
			g_free(uso);
			g_object_unref(i);
		}
	}
	g_object_unref(icone);
	return meglio;
}

/* il manifest: nome, indirizzo d'inizio (della stessa origine) e icona. json letto da javascriptcore, niente eval */
static void manifest_preso(GBytes *b, gpointer dati) {
	Proposta *p = dati;
	static JSCContext *json;
	if (!json) json = jsc_context_new();
	char *testo = b ? g_strndup(g_bytes_get_data(b, NULL), g_bytes_get_size(b)) : NULL;
	JSCValue *m = testo ? jsc_value_new_from_json(json, testo) : NULL;
	jsc_context_clear_exception(json);
	if (m && jsc_value_is_object(m)) {
		char *n = campo(m, "short_name");
		if (!n || !*n || g_utf8_strlen(n, -1) > 20) { g_free(n); n = campo(m, "name"); }
		if (n && *n) { g_free(p->nome); p->nome = n; } else g_free(n);
		char *inizio = campo(m, "start_url");
		char *u = inizio ? g_uri_resolve_relative(p->manifest, inizio, G_URI_FLAGS_NONE, NULL) : NULL;
		if (u && stesso(origine_di(u), g_strdup(p->origine))) { g_free(p->url); p->url = u; u = NULL; }
		g_free(u);
		g_free(inizio);
		char *icona = icona_dal_manifest(m, p->manifest);
		if (icona) { g_free(p->icona); p->icona = icona; }
	}
	if (m) g_object_unref(m);
	g_free(testo);
	if (p->vista) chiedi(p); else proposta_libera(p);
}

static void raccolto(GObject *o, GAsyncResult *ris, gpointer dati) {
	Proposta *p = dati;
	JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(o), ris, NULL);
	char *url = v && jsc_value_is_object(v) ? campo(v, "url") : NULL;
	/* la pagina nel frattempo e' cambiata: niente */
	if (!p->vista || !stesso(origine_di(url), g_strdup(p->origine))) {
		g_free(url);
		if (v) g_object_unref(v);
		proposta_libera(p);
		return;
	}
	g_free(p->url);
	p->url = url;
	p->nome = campo(v, "titolo");
	p->icona = campo(v, "icona");
	p->manifest = campo(v, "manifest");
	g_object_unref(v);
	if (p->manifest && indirizzo_buono(p->manifest, p->origine)) prendi(p->manifest, LIMITE_MANIFEST, manifest_preso, p);
	else chiedi(p);
}

static gboolean motore(const char *origine) {
	for (guint i = 0; i < G_N_ELEMENTS(motori); i++)
		if (stesso(origine_di(motori[i].indirizzo), g_strdup(origine))) return TRUE;
	return FALSE;
}

/* un sito appena caricato nel browser (o la voce del menu): si chiede se lo si vuole come app */
static void proponi_app(Scheda *s, gboolean dal_menu) {
	const char *uri = s->vista ? webkit_web_view_get_uri(s->vista) : NULL;
	/* sulla pagina "Non c'e' connessione" il nome e l'icona del sito non ci sono */
	const char *titolo = s->vista ? webkit_web_view_get_title(s->vista) : NULL;
	gboolean offline = !g_strcmp0(titolo, TITOLO_OFFLINE) || !g_strcmp0(titolo, TITOLO_CERTIFICATO);
	char *o = offline ? NULL : origine_di(uri), *sito = o ? sito_di(uri) : NULL, *gia = o ? app_con_origine(o) : NULL;
	if (offline) {
		if (dal_menu) barra_avviso(s->fin, _("Prima la pagina deve caricarsi."));
	} else if (!o || !sito) {
		if (dal_menu) barra_avviso(s->fin, _("Come app si possono aggiungere solo i siti web."));
	} else if (gia) {
		if (dal_menu) {
			char *t = g_strdup_printf(_("%s è già tra le app."), gia);
			barra_avviso(s->fin, t);
			g_free(t);
		}
	} else if (dal_menu || (!motore(o) && !gtk_widget_get_visible(s->fin->barra) && !in_elenco("app-chieste", sito))) {
		Proposta *p = g_new0(Proposta, 1);
		p->vista = s->vista;
		g_object_add_weak_pointer(G_OBJECT(p->vista), (gpointer *)&p->vista);
		p->origine = g_strdup(o);
		p->sito = g_strdup(sito);
		p->dal_menu = dal_menu;
		soup_session_set_user_agent(sessione, webkit_settings_get_user_agent(webkit_web_view_get_settings(s->vista)));
		webkit_web_view_call_async_javascript_function(s->vista, raccogli_js, -1, NULL, MONDO, NULL, NULL, raccolto, p);
	}
	g_free(o);
	g_free(sito);
	g_free(gia);
}

/* ---- i video ----
 * il video dentro la pagina e' spento (senza_media): sulle pagine di video la barra propone di guardarlo in mpv,
 * che lo chiede a yt-dlp, con la decodifica della scheda video e l'altezza massima secondo la fascia di mantice.
 * mpv e yt-dlp (con python, circa 130 MB) non sono nel sistema: sono il programma "video" del catalogo, e se
 * mancano Guarda il video apre le impostazioni che lo installano.
 * le pagine di video, dall'indirizzo: youtube (watch?v=, shorts, live, youtu.be), peertube (/w/ID,
 * /videos/watch/ID, su qualunque sito), dailymotion (/video/ID). sulle altre solo un <video> col file vero
 * (src http o https): i lettori che danno il video a pezzi (blob:) non si vedono, perche' senza media webkit
 * non li fa partire. vimeo no: yt-dlp ora lo apre solo con un conto. */
#define MPV_CONF "/usr/share/favilla/mpv.conf"

/* il prefisso seguito da un id di almeno minimo caratteri (lettere, cifre, - e _), poi la fine o una / */
static gboolean con_id(const char *p, const char *prefisso, size_t minimo) {
	if (!g_str_has_prefix(p, prefisso)) return FALSE;
	p += strlen(prefisso);
	size_t n = strspn(p, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_");
	return n >= minimo && (!p[n] || p[n] == '/');
}

static gboolean pagina_video(const char *url) {
	char *o = origine_di(url);
	GUri *u = o ? g_uri_parse(url, G_URI_FLAGS_NONE, NULL) : NULL;
	gboolean si = FALSE;
	if (u) {
		const char *h = strstr(o, "//") + 2, *p = g_uri_get_path(u), *q = g_uri_get_query(u);
		if (g_str_has_prefix(h, "www.") || g_str_has_prefix(h, "m.")) h = strchr(h, '.') + 1;
		if (!strcmp(h, "youtube.com"))
			si = (!strcmp(p, "/watch") && q && (g_str_has_prefix(q, "v=") || strstr(q, "&v=")))
				|| con_id(p, "/shorts/", 11) || con_id(p, "/live/", 11);
		else if (!strcmp(h, "youtu.be")) si = con_id(p, "/", 11);
		else if (!strcmp(h, "dailymotion.com")) si = con_id(p, "/video/", 5);
		/* peertube: id di 22 (corto) o 36 caratteri. /w/ con un id cosi' lungo altrove non c'e' (wikipedia ha /w/index.php) */
		else si = con_id(p, "/w/", 20) || con_id(p, "/videos/watch/", 20);
		g_uri_unref(u);
	}
	g_free(o);
	return si;
}

/* il primo <video> col suo file, http o https. senza media webkit non sa che e' un video: si leggono gli attributi */
static const char *cerca_video_js =
	"for (const v of document.querySelectorAll('video'))"
	"  for (const e of [v, ...v.querySelectorAll('source')]) {"
	"    const a = e.getAttribute('src');"
	"    if (!a) continue;"
	"    try { const u = new URL(a, document.baseURI); if (u.protocol == 'https:' || u.protocol == 'http:') return u.href; } catch (x) {}"
	"  }"
	"return null;";

/* mpv esce con 2 quando non apre il video: yt-dlp non lo trova, il sito non lo da', manca la rete */
static void video_finito(GPid pid, gint stato, gpointer dati) {
	Finestra *f = dati;
	g_spawn_close_pid(pid);
	if (!g_spawn_check_wait_status(stato, NULL) && g_ptr_array_find(finestre, f, NULL))
		barra_avviso(f, _("Non sono riuscito ad aprire il video. Forse il sito non lo lascia guardare fuori dalla pagina, o manca la rete."));
}

/* l'altezza massima: 480 sui computer leggeri, 720 sui normali, 1080 sui completi. h264 prima degli altri: le
 * schede video di quegli anni decodificano quello, vp9 e av1 andrebbero sul processore */
static int altezza_video(void) {
	char *t = NULL;
	g_file_get_contents("/run/mantice/fascia", &t, NULL, NULL);
	int h = t && strstr(t, "fascia=leggero") ? 480 : t && strstr(t, "fascia=completo") ? 1080 : 720;
	g_free(t);
	return h;
}

static void video_barra(Finestra *f, WebKitWebView *v, const char *pagina, const char *url, const char *testo, const char *no);

static void installa_video(void) {
	Finestra *f = attesa.fin;
	WebKitWebView *v = attesa.vista;
	char *pagina = g_strdup(attesa.origine), *url = g_strdup(attesa.dato);
	/* le impostazioni aprono la pagina dei programmi e premono Installa su questo */
	char *argv[] = {"resurgo-impostazioni", "programmi", "video", NULL};
	if (g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL))
		video_barra(f, v, pagina, url, _("Lo sto installando nelle Impostazioni. Quando ha finito, premi Guarda il video."), _("_Chiudi"));
	else barra_avviso(f, _("Non riesco ad aprire le Impostazioni."));
	g_free(pagina);
	g_free(url);
}

static void guarda_video(void) {
	Finestra *f = attesa.fin;
	WebKitWebView *v = attesa.vista;
	char *pagina = g_strdup(attesa.origine), *url = g_strdup(attesa.dato);
	char *mpv = g_find_program_in_path("mpv"), *ytdlp = g_find_program_in_path("yt-dlp");
	if (!mpv || !ytdlp) {
		if (barra_apri(f, v, pagina, _("Per guardare i video serve il programma Video dai siti, da scaricare."))) {
			attesa.dato = g_strdup(url);
			attesa.video = 1;
			barra_pulsante(_("_Installa"), G_CALLBACK(installa_video), NULL);
			barra_pulsante(_("_Non ora"), G_CALLBACK(barra_chiudi), NULL);
			barra_mostra();
		}
	} else {
		barra_chiudi();
		int h = altezza_video();
		char *formato = g_strdup_printf("--ytdl-format=bestvideo[height<=?%d][vcodec^=avc1]+bestaudio/"
			"bestvideo[height<=?%d]+bestaudio/best[height<=?%d]/best", h, h, h);
		/* l'indirizzo dopo --: anche se comincia con un trattino non diventa un'opzione di mpv */
		char *argv[] = {mpv, "--include=" MPV_CONF, formato, "--", url, NULL};
		GPid pid;
		if (g_spawn_async(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &pid, NULL)) g_child_watch_add(pid, video_finito, f);
		else barra_avviso(f, _("Non riesco a far partire il programma dei video."));
		g_free(formato);
	}
	g_free(mpv);
	g_free(ytdlp);
	g_free(pagina);
	g_free(url);
}

/* ---- le videochiamate ----
 * il webkit di alpine e' compilato senza webrtc e senza getUserMedia (niente RTCPeerConnection ne' mediaDevices,
 * provato): in favilla le chiamate non vanno e nessuna pagina puo' chiedere webcam o microfono, quindi non c'e'
 * nessun permesso da chiedere. sui siti di chiamata la barra propone firefox o librewolf, che le fanno */
#ifdef __i386__
#define CHIAMATE_ID "firefox-esr"
#define CHIAMATE_NOME "Firefox"
#else
#define CHIAMATE_ID "librewolf"
#define CHIAMATE_NOME "LibreWolf"
#endif

static char *browser_chiamate(void) {
	const char *nomi[] = {"librewolf", "firefox-esr", "firefox", NULL};
	for (int i = 0; nomi[i]; i++) {
		char *p = g_find_program_in_path(nomi[i]);
		if (p) return p;
	}
	return NULL;
}

static gboolean sito_di_chiamata(const char *url) {
	char *o = origine_di(url), *sito = sito_di(url);
	const char *host = o ? strstr(o, "//") + 2 : "";
	gboolean si = !strcmp(host, "meet.google.com") || !strcmp(host, "meet.jit.si") || !strcmp(host, "8x8.vc")
		|| !strcmp(host, "teams.microsoft.com") || !strcmp(host, "teams.live.com") || !g_strcmp0(sito, "whereby.com")
		|| (!g_strcmp0(sito, "zoom.us") && strstr(url, "/wc/"));
	g_free(o);
	g_free(sito);
	return si;
}

static void chiamata_apri(void) {
	Finestra *f = attesa.fin;
	char *b = browser_chiamate(), *url = g_strdup(attesa.dato);
	/* l'indirizzo e' sempre http o https (chiamata_barra): non puo' diventare un'opzione */
	char *argv[] = {b, url, NULL};
	if (b && g_spawn_async(NULL, argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL))
		barra_chiudi();
	else barra_avviso(f, _("Non riesco a far partire il browser."));
	g_free(b);
	g_free(url);
}

static void chiamata_installa(void) {
	Finestra *f = attesa.fin;
	char *argv[] = {"resurgo-impostazioni", "programmi", CHIAMATE_ID, NULL};
	if (g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL))
		barra_avviso(f, _("Lo sto installando nelle Impostazioni. Quando ha finito, ricarica la pagina."));
	else barra_avviso(f, _("Non riesco ad aprire le Impostazioni."));
}

static void chiamata_barra(Finestra *f, WebKitWebView *v, const char *url) {
	char *o = origine_di(url);
	if (!o) return;
	/* la pagina richiede la webcam piu' volte: la barra gia' aperta per lei resta com'e' */
	if (attesa.fin == f && attesa.vista == v && !g_strcmp0(attesa.dato, url) && gtk_widget_get_visible(f->barra)) {
		g_free(o);
		return;
	}
	char *b = browser_chiamate();
	const char *nome = b && strstr(b, "librewolf") ? "LibreWolf" : b ? "Firefox" : CHIAMATE_NOME;
	char *testo = b ? g_strdup_printf(_("Favilla non sa fare le videochiamate: aprila con %s."), nome)
		: g_strdup_printf(_("Favilla non sa fare le videochiamate. %s le sa fare: lo trovi tra i programmi da scaricare."), nome);
	if (barra_apri(f, v, o, testo)) {
		attesa.dato = g_strdup(url);
		if (b) barra_pulsante(_("_Apri"), G_CALLBACK(chiamata_apri), NULL);
		else barra_pulsante(_("_Installa"), G_CALLBACK(chiamata_installa), NULL);
		barra_pulsante(_("_Non ora"), G_CALLBACK(barra_chiudi), NULL);
		barra_mostra();
	}
	g_free(testo);
	g_free(b);
	g_free(o);
}

/* la barra del video: pagina e' quella in cui si propone, url quello che apre mpv (la pagina o il file del <video>) */
static void video_barra(Finestra *f, WebKitWebView *v, const char *pagina, const char *url, const char *testo, const char *no) {
	if (!barra_apri(f, v, pagina, testo)) return;
	attesa.dato = g_strdup(url);
	attesa.video = 1;
	barra_pulsante(_("_Guarda il video"), G_CALLBACK(guarda_video), NULL);
	barra_pulsante(no, G_CALLBACK(barra_chiudi), NULL);
	barra_mostra();
}

/* una volta per pagina: dopo un No non si richiede finche' non la ricarichi. e non sopra un'altra domanda */
static void offri_video(Scheda *s, const char *pagina, const char *url) {
	if (!s->vista || s != scheda_corrente(s->fin) || !g_strcmp0(s->video, pagina)) return;
	if (gtk_widget_get_visible(s->fin->barra) && !attesa.video) return;
	g_free(s->video);
	s->video = g_strdup(pagina);
	video_barra(s->fin, s->vista, pagina, url, _("Qui c'è un video. In Favilla i video sono spenti, perché pesano: "
		"lo puoi guardare in una finestra a parte, più leggera."), _("_No"));
}

static void video_trovato(GObject *o, GAsyncResult *ris, gpointer dati) {
	(void)dati;
	JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(o), ris, NULL);
	char *url = v && jsc_value_is_string(v) ? jsc_value_to_string(v) : NULL;
	Scheda *s = g_object_get_data(o, "scheda");
	const char *pagina = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(o));
	if (s && url && pagina) offri_video(s, pagina, url);
	g_free(url);
	if (v) g_object_unref(v);
}

/* con_pagina: a pagina caricata si cerca anche il <video>; quando cambia solo l'indirizzo, solo l'indirizzo */
static void proponi_video(Scheda *s, gboolean con_pagina) {
	/* con --con-media il video si guarda nella pagina */
	char *o = s->vista && senza_media ? origine_di(webkit_web_view_get_uri(s->vista)) : NULL;
	if (!o) return;
	g_free(o);
	const char *uri = webkit_web_view_get_uri(s->vista);
	if (pagina_video(uri)) offri_video(s, uri, uri);
	else if (con_pagina) webkit_web_view_call_async_javascript_function(s->vista, cerca_video_js, -1, NULL, MONDO, NULL, NULL, video_trovato, NULL);
}

/* l'indirizzo e' cambiato nella stessa pagina (youtube cambia video cosi'): la barra del video di prima va via */
static void video_cambiato(Scheda *s) {
	const char *uri = s->vista ? webkit_web_view_get_uri(s->vista) : NULL;
	if (attesa.video && attesa.vista && attesa.vista == s->vista && g_strcmp0(attesa.origine, uri)) barra_chiudi();
	if (!s->provvisorio && !misura && s == scheda_corrente(s->fin)) proponi_video(s, FALSE);
}

/* dimensioni scritte nell'intestazione di un png o di un jpeg, senza decodificarlo: niente immagini enormi */
static gboolean dimensioni(const guchar *d, gsize n, int *w, int *h) {
	if (n > 24 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8)) {
		*w = d[16] << 24 | d[17] << 16 | d[18] << 8 | d[19];
		*h = d[20] << 24 | d[21] << 16 | d[22] << 8 | d[23];
		return TRUE;
	}
	if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return FALSE;
	for (gsize i = 2; i + 9 < n && d[i] == 0xFF;) {
		guchar m = d[i + 1];
		if (m == 0xFF) { i++; continue; }
		if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
			*h = d[i + 5] << 8 | d[i + 6];
			*w = d[i + 7] << 8 | d[i + 8];
			return TRUE;
		}
		i += 2 + (d[i + 2] << 8 | d[i + 3]);
	}
	return FALSE;
}

/* l'icona del sito, se e' un png o un jpeg tra 48 e 2048 punti, portata a 128 */
static GdkPixbuf *immagine(GBytes *b) {
	gsize n;
	const guchar *d = g_bytes_get_data(b, &n);
	int w = 0, h = 0;
	if (!dimensioni(d, n, &w, &h) || w < 48 || h < 48 || w > 2048 || h > 2048) return NULL;
	GdkPixbufLoader *l = gdk_pixbuf_loader_new();
	gboolean ok = gdk_pixbuf_loader_write(l, d, n, NULL);
	ok = gdk_pixbuf_loader_close(l, NULL) && ok;
	GdkPixbuf *p = ok ? gdk_pixbuf_loader_get_pixbuf(l) : NULL, *q = NULL;
	if (p) {
		int pw = gdk_pixbuf_get_width(p), ph = gdk_pixbuf_get_height(p), m = MAX(pw, ph);
		q = gdk_pixbuf_scale_simple(p, MAX(1, pw * LATO_ICONA / m), MAX(1, ph * LATO_ICONA / m), GDK_INTERP_BILINEAR);
	}
	g_object_unref(l);
	return q;
}

/* senza icona: un cerchio colorato con l'iniziale, come le app di partenza */
static GdkPixbuf *cerchio(const char *nome, const char *id) {
	static const guint colori[] = {0x2E8B57, 0x3F6FB5, 0x8E2414, 0xC4311B, 0x5A6B70};
	guint c = colori[g_str_hash(id) % G_N_ELEMENTS(colori)];
	cairo_surface_t *sup = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, LATO_ICONA, LATO_ICONA);
	cairo_t *cr = cairo_create(sup);
	cairo_set_source_rgb(cr, (c >> 16) / 255.0, (c >> 8 & 0xFF) / 255.0, (c & 0xFF) / 255.0);
	cairo_arc(cr, LATO_ICONA / 2.0, LATO_ICONA / 2.0, LATO_ICONA / 2.0, 0, 2 * G_PI);
	cairo_fill(cr);
	char lettera[8] = {0};
	g_unichar_to_utf8(g_unichar_toupper(g_utf8_get_char(nome)), lettera);
	PangoLayout *l = pango_cairo_create_layout(cr);
	PangoFontDescription *fd = pango_font_description_from_string("Noto Sans Semi-Bold");
	pango_font_description_set_absolute_size(fd, 56 * PANGO_SCALE);
	pango_layout_set_font_description(l, fd);
	pango_layout_set_text(l, lettera, -1);
	PangoRectangle r;
	pango_layout_get_pixel_extents(l, &r, NULL);
	cairo_move_to(cr, LATO_ICONA / 2.0 - r.x - r.width / 2.0, LATO_ICONA / 2.0 - r.y - r.height / 2.0);
	cairo_set_source_rgb(cr, 1, 1, 1);
	pango_cairo_show_layout(cr, l);
	pango_font_description_free(fd);
	g_object_unref(l);
	cairo_destroy(cr);
	GdkPixbuf *p = gdk_pixbuf_get_from_surface(sup, 0, 0, LATO_ICONA, LATO_ICONA);
	cairo_surface_destroy(sup);
	return p;
}

/* un id nuovo dal nome: "Posta di casa" -> posta-di-casa, e -2, -3... se c'e' gia' */
static char *nuovo_id(const char *nome) {
	char *a = g_str_to_ascii(nome, "C"), *base = g_malloc0(25);
	int n = 0;
	for (char *c = a; *c && n < 24; c++) {
		if (g_ascii_isalnum(*c)) base[n++] = g_ascii_tolower(*c);
		else if (n && base[n - 1] != '-') base[n++] = '-';
	}
	while (n && base[n - 1] == '-') base[--n] = 0;
	if (!n) strcpy(base, "sito");
	g_free(a);
	char *id = g_strdup(base);
	for (int k = 2; k < 100; k++) {
		char *f = file_app(id), *d = g_strconcat(PREFISSO_APP, id, ".desktop", NULL);
		GDesktopAppInfo *i = g_desktop_app_info_new(d);
		gboolean libero = !g_file_test(f, G_FILE_TEST_EXISTS) && !i;
		if (i) g_object_unref(i);
		g_free(f);
		g_free(d);
		if (libero) break;
		g_free(id);
		id = g_strdup_printf("%s-%d", base, k);
	}
	g_free(base);
	return id;
}

static void apri_aggiunta(void) {
	char *id = g_strdup(attesa.dato);
	barra_chiudi();
	if (id) apri_app(id, FALSE);
	g_free(id);
}

/* l'icona e' arrivata (o no): si salva l'app */
static void icona_presa(GBytes *b, gpointer dati) {
	Proposta *p = dati;
	char *id = nuovo_id(p->nome);
	GdkPixbuf *img = b ? immagine(b) : NULL;
	if (!img) img = cerchio(p->nome, id);
	char *cartella = g_build_filename(g_get_user_data_dir(), "resurgo", "app", NULL);
	char *png = g_strconcat(cartella, "/", id, ".png", NULL), *desktop = file_app(id), *dir = g_path_get_dirname(desktop);
	g_mkdir_with_parents(cartella, 0700);
	g_mkdir_with_parents(dir, 0700);
	GKeyFile *k = g_key_file_new();
	const char *g = G_KEY_FILE_DESKTOP_GROUP;
	char *exec = g_strconcat("favilla --app ", id, NULL), *classe = g_strconcat(PREFISSO_APP, id, NULL);
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_TYPE, "Application");
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_NAME, p->nome);
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_COMMENT, strstr(p->origine, "//") + 2);
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_EXEC, exec);
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_ICON, png);
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_CATEGORIES, "Network;");
	g_key_file_set_string(k, g, G_KEY_FILE_DESKTOP_KEY_STARTUP_WM_CLASS, classe);
	g_key_file_set_string(k, g, "X-Resurgo-Url", p->url);
	GError *err = NULL;
	gboolean ok = gdk_pixbuf_save(img, png, "png", &err, NULL) && g_key_file_save_to_file(k, desktop, &err);
	Finestra *f = p->vista ? fin_di(p->vista) : ultimo_browser;
	if (ok) {
		char *t = g_strdup_printf(_("Fatto: %s è tra le app."), p->nome);
		if (barra_apri(f, NULL, NULL, t)) {
			attesa.dato = g_strdup(id);
			barra_pulsante(_("_Apri"), G_CALLBACK(apri_aggiunta), NULL);
			barra_pulsante(_("_Chiudi"), G_CALLBACK(barra_chiudi), NULL);
			barra_mostra();
		}
		g_free(t);
	} else {
		fprintf(stderr, "favilla: app non salvata: %s\n", err->message);
		g_error_free(err);
		barra_avviso(f, _("Non sono riuscito ad aggiungere l'app."));
	}
	g_free(exec);
	g_free(classe);
	g_key_file_free(k);
	g_object_unref(img);
	g_free(cartella);
	g_free(png);
	g_free(desktop);
	g_free(dir);
	g_free(id);
	proposta_libera(p);
}

static void aggiungi_app(void) {
	Proposta *p = proposta_attesa;
	proposta_attesa = NULL;
	barra_chiudi();
	if (!p) return;
	if (p->icona && indirizzo_buono(p->icona, p->origine)) prendi(p->icona, LIMITE_ICONA, icona_presa, p);
	else icona_presa(NULL, p);
}

/* ---- i preferiti: ~/.local/share/favilla/preferiti, una riga l'uno con gruppo, titolo e indirizzo separati da tab.
 * il gruppo e' vuoto per quelli messi dal menu, e' il browser (Chrome, Firefox...) per quelli che l'installatore ha
 * preso da windows. si vedono nella nuova scheda, che li toglie con favilla:togli?gruppo%09indirizzo. niente cartelle */
static char *file_preferiti(void) {
	return g_build_filename(g_get_user_data_dir(), "favilla", "preferiti", NULL);
}

static char **preferiti_righe(void) {
	char *f = file_preferiti(), *testo = NULL;
	g_file_get_contents(f, &testo, NULL, NULL);
	char **r = g_strsplit(testo ? testo : "", "\n", -1);
	g_free(testo);
	g_free(f);
	return r;
}

/* riscrive il file senza le righe di quell'indirizzo, e con la riga nuova in fondo se c'e': cosi' non ci sono doppioni.
 * con un gruppo toglie solo la riga di quel gruppo: lo stesso sito puo' stare sotto Da Chrome e Da Firefox */
static gboolean preferiti_scrivi(const char *gruppo, const char *togli, const char *riga) {
	char **r = preferiti_righe();
	GString *s = g_string_new(NULL);
	for (char **l = r; *l; l++) {
		char **c = g_strsplit(*l, "\t", 3);
		if (g_strv_length(c) == 3 && (g_strcmp0(c[2], togli) || (gruppo && g_strcmp0(c[0], gruppo))))
			g_string_append_printf(s, "%s\n", *l);
		g_strfreev(c);
	}
	if (riga) g_string_append(s, riga);
	char *f = file_preferiti(), *dir = g_path_get_dirname(f);
	g_mkdir_with_parents(dir, 0700);
	gboolean ok = g_file_set_contents(f, s->str, -1, NULL);
	g_free(dir);
	g_free(f);
	g_string_free(s, TRUE);
	g_strfreev(r);
	return ok;
}

/* nella nuova scheda: prima quelli messi dal menu, poi quelli di windows chiusi sotto il nome del browser.
 * vengono anche da file d'altri (l'installatore), quindi solo http e https e tutto con l'escape */
static char *preferiti_html(void) {
	char **r = preferiti_righe(), *gruppo = NULL;
	GString *miei = g_string_new(NULL), *presi = g_string_new(NULL);
	for (char **l = r; *l; l++) {
		char **c = g_strsplit(*l, "\t", 3), *o = g_strv_length(c) == 3 ? origine_di(c[2]) : NULL;
		if (o) {
			char *t = g_markup_escape_text(*c[1] ? c[1] : c[2], -1), *u = g_markup_escape_text(c[2], -1);
			char *chi = g_strdup_printf("%s\t%s", c[0], c[2]), *togli = g_uri_escape_string(chi, NULL, FALSE);
			g_free(chi);
			if (*c[0] && g_strcmp0(c[0], gruppo)) {
				char *g = g_markup_escape_text(c[0], -1);
				g_string_append_printf(presi, "%s\t\t<details><summary>Da %s</summary><ul>\n", gruppo ? "\t\t</ul></details>\n" : "", g);
				g_free(g);
				g_free(gruppo);
				gruppo = g_strdup(c[0]);
			}
			g_string_append_printf(*c[0] ? presi : miei, "\t\t<li><a href=\"%s\">%s</a> <a class=\"togli\" href=\"favilla:togli?%s\">%s</a></li>\n",
				u, t, togli, _("Togli"));
			g_free(t);
			g_free(u);
			g_free(togli);
		}
		g_free(o);
		g_strfreev(c);
	}
	if (gruppo) g_string_append(presi, "\t\t</ul></details>\n");
	char *html = miei->len || presi->len ? g_strdup_printf("<section id=\"preferiti\">\n\t\t<h2>%s</h2>\n%s%s%s%s\t</section>", _("Preferiti"),
		miei->len ? "\t\t<ul>\n" : "", miei->str, miei->len ? "\t\t</ul>\n" : "", presi->str) : g_strdup("");
	g_free(gruppo);
	g_string_free(miei, TRUE);
	g_string_free(presi, TRUE);
	g_strfreev(r);
	return html;
}

/* dal menu: la pagina davanti tra i preferiti, col suo titolo */
static void menu_preferito(Finestra *f) {
	Scheda *s = scheda_corrente(f);
	const char *uri = s && s->vista ? webkit_web_view_get_uri(s->vista) : NULL, *t = uri ? webkit_web_view_get_title(s->vista) : NULL;
	char *o = origine_di(uri);
	if (!o) { barra_avviso(f, _("Tra i preferiti si possono mettere solo i siti web.")); return; }
	char *titolo = g_strdup(t && *t ? t : uri), *riga = g_strdup_printf("\t%s\t%s\n", g_strdelimit(titolo, "\t\r\n", ' '), uri);
	barra_avviso(f, preferiti_scrivi(NULL, uri, riga) ? _("Fatto: la pagina è tra i preferiti, li trovi nella nuova scheda.")
		: _("Non sono riuscito a salvare il preferito."));
	g_free(riga);
	g_free(titolo);
	g_free(o);
}

/* ---- la nuova scheda: nuova.html con le app al posto del segno <!-- app -->. le icone vanno dentro la pagina ---- */
static char *icona_in_pagina(GDesktopAppInfo *i) {
	char *f = g_desktop_app_info_get_string(i, "Icon"), *dati = NULL, *uri = NULL;
	gsize n = 0;
	if (f && g_path_is_absolute(f) && g_file_get_contents(f, &dati, &n, NULL) && n < 256 * 1024) {
		char *b64 = g_base64_encode((guchar *)dati, n);
		uri = g_strconcat("data:", g_str_has_suffix(f, ".svg") ? "image/svg+xml" : "image/png", ";base64,", b64, NULL);
		g_free(b64);
	}
	g_free(dati);
	g_free(f);
	return uri;
}

static void pagina_favilla(WebKitURISchemeRequest *r, gpointer d) {
	(void)d;
	char *pagina = NULL;
	if (g_strcmp0(webkit_uri_scheme_request_get_path(r), "nuova") || !g_file_get_contents(NUOVA_HTML, &pagina, NULL, NULL)) {
		GError *e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "pagina che non c'e'");
		webkit_uri_scheme_request_finish_error(r, e);
		g_error_free(e);
		return;
	}
	/* i testi di nuova.html sono in italiano: si mettono quelli della lingua scelta, uguali a quelli della pagina */
	static const char *testi[] = {"lang=\"it\"", N_("Nuova scheda"), N_("Cerca o scrivi un indirizzo"),
		N_("Apri il sito che vuoi: Favilla ti chiede se lo vuoi come app. Puoi farlo anche dal menu, con Aggiungi come app.")};
	for (guint k = 0; k < G_N_ELEMENTS(testi); k++) {
		char *nuovo = k ? g_markup_escape_text(_(testi[k]), -1) : g_strdup_printf("lang=\"%s\"", lingua);
		char **pezzi = g_strsplit(pagina, testi[k], -1);
		g_free(pagina);
		pagina = g_strjoinv(nuovo, pezzi);
		g_strfreev(pezzi);
		g_free(nuovo);
	}
	/* prima i preferiti al posto del loro segno, poi le app */
	char **pp = g_strsplit(pagina, "<!-- preferiti -->", 2), *pref = preferiti_html();
	char *modello = g_strconcat(pp[0], pref, pp[0] && pp[1] ? pp[1] : "", NULL);
	g_strfreev(pp);
	g_free(pref);
	g_free(pagina);
	GString *li = g_string_new(NULL);
	GList *tutte = app_tutte();
	for (GList *l = tutte; l; l = l->next) {
		char *id = id_di(l->data), *nome = g_markup_escape_text(g_app_info_get_name(l->data), -1), *icona = icona_in_pagina(l->data);
		g_string_append_printf(li, "\t\t<li><a href=\"favilla:app/%s\"><img src=\"%s\" alt=\"\">%s</a></li>\n", id,
			icona ? icona : "data:,", nome);
		g_free(id);
		g_free(nome);
		g_free(icona);
	}
	g_list_free_full(tutte, g_object_unref);
	char **pezzi = g_strsplit(modello, "<!-- app -->", 2);
	char *html = g_strconcat(pezzi[0], li->str, pezzi[0] && pezzi[1] ? pezzi[1] : "", NULL);
	gsize n = strlen(html);
	GInputStream *s = g_memory_input_stream_new_from_data(html, n, g_free);
	webkit_uri_scheme_request_finish(r, s, n, "text/html");
	g_object_unref(s);
	g_strfreev(pezzi);
	g_string_free(li, TRUE);
	g_free(modello);
}

/* ---- i file scaricati ----
 * vanno nella cartella Scaricati, col nome suggerito ripulito e senza mai sovrascrivere. "Apri" solo per i tipi
 * di file che non sono programmi; un file scaricato non e' mai eseguibile */
static const char *apribili[] = {"image/", "audio/", "video/", "text/plain", "text/csv", "application/pdf",
	"application/epub+zip", "application/rtf", "application/msword", "application/vnd.ms-excel",
	"application/vnd.ms-powerpoint", "application/vnd.oasis.opendocument.", "application/vnd.openxmlformats-officedocument.", NULL};

static gboolean tipo_apribile(const char *tipo) {
	for (const char **a = apribili; tipo && *a; a++) if (g_str_has_prefix(tipo, *a)) return TRUE;
	return FALSE;
}

/* il tipo dal nome e quello dal contenuto devono essere tutti e due apribili */
static gboolean apribile(const char *percorso) {
	char *dal_nome = g_content_type_guess(percorso, NULL, 0, NULL);
	GFile *f = g_file_new_for_path(percorso);
	GFileInfo *i = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE "," G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE,
		G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
	gboolean si = i && tipo_apribile(dal_nome) && tipo_apribile(g_file_info_get_content_type(i))
		&& !g_file_info_get_attribute_boolean(i, G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE);
	if (i) g_object_unref(i);
	g_object_unref(f);
	g_free(dal_nome);
	return si;
}

/* un'immagine che favilla puo' mostrare come file: png, jpeg, gif, webp, bmp, dal nome e dal contenuto.
 * niente svg: e' una pagina, con i suoi script, e da file:// girerebbe come una pagina di questo computer */
static gboolean immagine_semplice(const char *percorso) {
	static const char *semplici[] = {"image/png", "image/jpeg", "image/gif", "image/webp", "image/bmp", NULL};
	char *dal_nome = g_content_type_guess(percorso, NULL, 0, NULL);
	GFile *f = g_file_new_for_path(percorso);
	GFileInfo *i = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
	gboolean nome = FALSE, contenuto = FALSE;
	for (const char **t = semplici; *t; t++) {
		nome |= !g_strcmp0(dal_nome, *t);
		contenuto |= i && !g_strcmp0(g_file_info_get_content_type(i), *t);
	}
	if (i) g_object_unref(i);
	g_object_unref(f);
	g_free(dal_nome);
	return nome && contenuto;
}

static char *cartella_scaricati(void) {
	const char *d = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
	return d && strcmp(d, g_get_home_dir()) ? g_strdup(d) : g_build_filename(g_get_home_dir(), "Download", NULL);
}

/* il nome suggerito dal sito, senza cartelle, caratteri di controllo e punti all'inizio */
static char *nome_sicuro(const char *suggerito) {
	char *v = g_utf8_make_valid(suggerito ? suggerito : "", -1);
	char *b = strrchr(v, '/') ? strrchr(v, '/') + 1 : v;
	for (char *c = b; *c; c++) if ((guchar)*c < 0x20 || *c == 0x7f || *c == '\\') *c = '_';
	while (*b == '.' || *b == ' ') b++;
	/* al massimo 200 byte, tagliati tra un carattere e l'altro: col " (2)" resta sotto i 255 di un nome */
	if (strlen(b) > 200) *g_utf8_find_prev_char(b, b + 201) = 0;
	char *nome = *b ? g_strdup(b) : g_strdup("scaricato");
	g_free(v);
	return nome;
}

static char *percorso_libero(const char *dir, const char *nome) {
	char *p = g_build_filename(dir, nome, NULL);
	const char *punto = strrchr(nome, '.');
	int base = punto && punto != nome ? (int)(punto - nome) : (int)strlen(nome);
	for (int k = 2; g_file_test(p, G_FILE_TEST_EXISTS) && k < 1000; k++) {
		char *altro = g_strdup_printf("%.*s (%d)%s", base, nome, k, nome + base);
		g_free(p);
		p = g_build_filename(dir, altro, NULL);
		g_free(altro);
	}
	return p;
}

static Finestra *fin_di_scaricamento(WebKitDownload *d) {
	Finestra *f = fin_di(webkit_download_get_web_view(d));
	return f ? f : ultimo_browser ? ultimo_browser : ultima;
}

/* si scarica solo dalla pagina davanti, nella finestra in uso, e al massimo MAX_SCARICATI file per pagina:
 * una pagina dietro, o uno script che scarica a ripetizione, non riempiono il disco */
#define MAX_SCARICATI 5
#define DISCO_MINIMO (300 * 1024 * 1024) /* sotto, lo scaricamento si ferma */

static gboolean destinazione(WebKitDownload *d, char *suggerito, gpointer dati) {
	(void)dati;
	WebKitWebView *v = webkit_download_get_web_view(d);
	Scheda *s = v ? g_object_get_data(G_OBJECT(v), "scheda") : NULL;
	if (!s || s != scheda_corrente(s->fin) || !gtk_window_is_active(GTK_WINDOW(s->fin->finestra)) || ++s->scaricati > MAX_SCARICATI) {
		fprintf(stderr, "favilla: scaricamento fermato (%s)\n", s && s->scaricati > MAX_SCARICATI ? "troppi" : "pagina non davanti");
		if (s && s->scaricati == MAX_SCARICATI + 1) barra_avviso(s->fin, _("Questa pagina vuole scaricare altri file: li ho fermati."));
		webkit_download_cancel(d);
		return TRUE;
	}
	char *dir = cartella_scaricati(), *nome = nome_sicuro(suggerito), *p;
	g_mkdir_with_parents(dir, 0700);
	p = percorso_libero(dir, nome);
	char *uri = g_filename_to_uri(p, NULL, NULL);
	webkit_download_set_destination(d, uri);
	g_object_set_data_full(G_OBJECT(d), "percorso", p, g_free);
	char *nome_vero = g_path_get_basename(p), *t = g_strdup_printf(_("Sto scaricando %s."), nome_vero);
	if (barra_apri(fin_di_scaricamento(d), NULL, NULL, t)) barra_mostra();
	g_free(t);
	g_free(nome_vero);
	g_free(uri);
	g_free(nome);
	g_free(dir);
	return TRUE;
}

static void apri_file(void) {
	char *p = g_strdup(attesa.dato);
	Finestra *f = attesa.fin;
	barra_chiudi();
	if (!p || !apribile(p)) { g_free(p); return; }
	char *uri = g_filename_to_uri(p, NULL, NULL);
	if (!g_app_info_launch_default_for_uri(uri, NULL, NULL)) {
		/* niente programma per questo tipo: le immagini le mostra favilla, il resto lo si dice */
		if (immagine_semplice(p)) apri_nel_browser(uri);
		else barra_avviso(f, _("Su questo computer non c'è un programma per aprire questo file. Lo trovi nella cartella Scaricati."));
	}
	g_free(uri);
	g_free(p);
}

static void mostra_cartella(void) {
	char *dir = attesa.dato ? g_path_get_dirname(attesa.dato) : NULL, *uri = dir ? g_filename_to_uri(dir, NULL, NULL) : NULL;
	barra_chiudi();
	if (uri && !g_app_info_launch_default_for_uri(uri, NULL, NULL)) {
		char *argv[] = {"pcmanfm", dir, NULL};
		g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
	}
	g_free(uri);
	g_free(dir);
}

/* ogni 16 MB: se il disco e' quasi pieno lo scaricamento si ferma */
static void ricevuti(WebKitDownload *d, guint64 n, gpointer dati) {
	(void)n; (void)dati;
	guint blocco = webkit_download_get_received_data_length(d) >> 24;
	if (GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(d), "blocco")) == blocco + 1) return;
	g_object_set_data(G_OBJECT(d), "blocco", GUINT_TO_POINTER(blocco + 1));
	char *dir = cartella_scaricati();
	struct statvfs st;
	if (!statvfs(dir, &st) && (guint64)st.f_bavail * st.f_frsize < DISCO_MINIMO) {
		g_object_set_data(G_OBJECT(d), "pieno", GINT_TO_POINTER(1));
		webkit_download_cancel(d);
	}
	g_free(dir);
}

static void scaricamento_fallito(WebKitDownload *d, GError *err, gpointer dati) {
	(void)dati;
	g_object_set_data(G_OBJECT(d), "fallito", GINT_TO_POINTER(1));
	const char *p = g_object_get_data(G_OBJECT(d), "percorso");
	if (p) g_unlink(p); /* il pezzo scaricato non serve: il nome l'ha scelto favilla, il file e' nuovo */
	gboolean pieno = g_object_get_data(G_OBJECT(d), "pieno") != NULL;
	/* fermato da favilla prima di cominciare: lo si e' gia' detto */
	if (!p || (!pieno && g_error_matches(err, WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER))) return;
	char *nome = g_path_get_basename(p), *t = g_strdup_printf(pieno ? _("Il disco è quasi pieno: ho fermato %s.")
		: _("Non sono riuscito a scaricare %s."), nome);
	fprintf(stderr, "favilla: scaricamento non riuscito: %s\n", err->message);
	barra_avviso(fin_di_scaricamento(d), t);
	g_free(t);
	g_free(nome);
}

static void scaricato(WebKitDownload *d, gpointer dati) {
	(void)dati;
	const char *p = g_object_get_data(G_OBJECT(d), "percorso");
	if (g_object_get_data(G_OBJECT(d), "fallito") || !p) return;
	char *nome = g_path_get_basename(p), *t = g_strdup_printf(_("Scaricato: %s"), nome);
	if (barra_apri(fin_di_scaricamento(d), NULL, NULL, t)) {
		attesa.dato = g_strdup(p);
		if (apribile(p)) barra_pulsante(_("_Apri"), G_CALLBACK(apri_file), NULL);
		barra_pulsante(_("_Mostra nella cartella"), G_CALLBACK(mostra_cartella), NULL);
		barra_pulsante(_("_Chiudi"), G_CALLBACK(barra_chiudi), NULL);
		barra_mostra();
	}
	g_free(t);
	g_free(nome);
}

static void scaricamento_iniziato(WebKitWebContext *c, WebKitDownload *d, gpointer dati) {
	(void)c; (void)dati;
	g_signal_connect(d, "decide-destination", G_CALLBACK(destinazione), NULL);
	g_signal_connect(d, "failed", G_CALLBACK(scaricamento_fallito), NULL);
	g_signal_connect(d, "finished", G_CALLBACK(scaricato), NULL);
	g_signal_connect(d, "received-data", G_CALLBACK(ricevuti), NULL);
}

/* ---- le viste, le schede e il sonno ---- */

/* il testo piu' grande scelto nelle impostazioni: si rilegge quando il file cambia e vale per tutte le pagine aperte */
static void leggi_zoom(void) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "aspetto", NULL), *t = NULL;
	g_file_get_contents(f, &t, NULL, NULL);
	zoom = !t ? 1 : strstr(t, "testo=molto-grande") ? 1.5 : strstr(t, "testo=grande") ? 1.25 : 1;
	g_free(t);
	g_free(f);
}

static void aspetto_cambiato(GFileMonitor *m, GFile *f, GFile *altro, GFileMonitorEvent e, gpointer d) {
	(void)m; (void)f; (void)altro; (void)e; (void)d;
	leggi_zoom();
	for (guint k = 0; k < schede->len; k++) {
		Scheda *s = g_ptr_array_index(schede, k);
		if (s->vista) webkit_web_view_set_zoom_level(s->vista, zoom);
	}
}

static void crea_vista(Scheda *s) {
	WebKitWebView *v = WEBKIT_WEB_VIEW(webkit_web_view_new());
	webkit_web_view_set_zoom_level(v, zoom);
	WebKitSettings *imp = webkit_web_view_get_settings(v);
	/* disegno col processore: le schede grafiche vecchie non reggono l'accelerazione */
	webkit_settings_set_hardware_acceleration_policy(imp, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
	webkit_settings_set_enable_dns_prefetching(imp, FALSE);
	webkit_settings_set_enable_page_cache(imp, FALSE);
	if (senza_media) {
		webkit_settings_set_enable_media(imp, FALSE);
		webkit_settings_set_enable_webaudio(imp, FALSE);
		webkit_settings_set_enable_mediasource(imp, FALSE);
		webkit_settings_set_enable_media_stream(imp, FALSE);
	}
	WebKitUserContentManager *contenuti = webkit_web_view_get_user_content_manager(v);
	if (filtro) webkit_user_content_manager_add_filter(contenuti, filtro);
	if (password_js) {
		WebKitUserScript *js = webkit_user_script_new_for_world(password_js, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
			WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, MONDO, NULL, NULL);
		webkit_user_content_manager_add_script(contenuti, js);
		webkit_user_script_unref(js);
		webkit_user_content_manager_register_script_message_handler_in_world(contenuti, "favilla", MONDO);
		g_signal_connect(contenuti, "script-message-received::favilla", G_CALLBACK(messaggio_password), s);
	}

	s->vista = v;
	g_object_set_data(G_OBJECT(v), "scheda", s);
	/* quando la vista viene distrutta (anche chiudendo la finestra) s->vista torna NULL da solo */
	g_object_add_weak_pointer(G_OBJECT(v), (gpointer *)&s->vista);
	s->addormentata = 0;
	g_signal_connect(v, "load-changed", G_CALLBACK(caricamento), s);
	g_signal_connect(v, "load-failed", G_CALLBACK(caricamento_fallito), s);
	g_signal_connect(v, "load-failed-with-tls-errors", G_CALLBACK(certificato_sbagliato), s);
	g_signal_connect(v, "notify::title", G_CALLBACK(titolo_cambiato), s);
	g_signal_connect(v, "notify::uri", G_CALLBACK(uri_cambiato), s);
	g_signal_connect(v, "web-process-terminated", G_CALLBACK(processo_finito), s);
	g_signal_connect(v, "decide-policy", G_CALLBACK(decidi), s);
	GList *figli = gtk_container_get_children(GTK_CONTAINER(s->contenitore));
	for (GList *f = figli; f; f = f->next) gtk_widget_destroy(f->data);
	g_list_free(figli);
	gtk_box_pack_start(GTK_BOX(s->contenitore), GTK_WIDGET(v), TRUE, TRUE, 0);
	gtk_widget_show_all(s->contenitore);
	if (s->fin->app) gtk_widget_grab_focus(GTK_WIDGET(v)); /* nell'app non c'e' la barra degli indirizzi */
	webkit_web_view_load_uri(v, s->url ? s->url : NUOVA_SCHEDA);
}

/* chiude la vista (e il suo processo, con la memoria) e lascia una scritta al suo posto */
static void addormenta(Scheda *s) {
	const char *uri = webkit_web_view_get_uri(s->vista);
	if (uri) { g_free(s->url); s->url = g_strdup(uri); }
	/* prima si azzera il puntatore, poi si distrugge: destroy non libera subito se webkit tiene un riferimento */
	WebKitWebView *v = s->vista;
	g_object_remove_weak_pointer(G_OBJECT(v), (gpointer *)&s->vista);
	s->vista = NULL;
	gtk_widget_destroy(GTK_WIDGET(v));
	s->addormentata = 1;
	GtkWidget *scritta = gtk_label_new(s->fin->app ? _("Questa app dorme per lasciare memoria alle altre. Clicca qui e si riapre.")
		: _("Questa scheda dorme per lasciare memoria alle altre. Torna qui e si riapre."));
	gtk_box_pack_start(GTK_BOX(s->contenitore), scritta, TRUE, TRUE, 0);
	gtk_widget_show(scritta);
}

/* oltre il limite: dorme la scheda (o l'app) sveglia usata meno di recente, mai quella davanti nella finestra usata
 * per ultima. gira solo da g_idle_add: chiudere una vista mentre emette un suo segnale vorrebbe dire usarla dopo
 * averla liberata */
static gboolean sonno_in_attesa;

static gboolean esegui_sonno(gpointer dati) {
	(void)dati;
	sonno_in_attesa = FALSE;
	if (schede_attive <= 0) return G_SOURCE_REMOVE;
	Scheda *corrente = scheda_corrente(ultima);
	/* al massimo una scheda addormentata per giro e un giro per scheda: il ciclo finisce sempre */
	for (guint giro = 0; giro < schede->len; giro++) {
		guint sveglie = 0;
		Scheda *vecchia = NULL;
		for (guint i = 0; i < schede->len; i++) {
			Scheda *s = g_ptr_array_index(schede, i);
			if (!s->vista || s->addormentata) continue;
			sveglie++;
			if (s != corrente && s->finito && (!vecchia || s->uso < vecchia->uso)) vecchia = s;
		}
		if (sveglie <= (guint)schede_attive || !vecchia) return G_SOURCE_REMOVE;
		addormenta(vecchia);
	}
	return G_SOURCE_REMOVE;
}

static void controlla_sonno(void) {
	if (schede_attive <= 0 || sonno_in_attesa) return;
	sonno_in_attesa = TRUE;
	g_idle_add(esegui_sonno, NULL);
}

/* la scheda torna davanti: si sveglia */
static void usata(Scheda *s) {
	if (!s) return;
	s->uso = g_get_monotonic_time();
	if (!s->vista) crea_vista(s);
	controlla_sonno();
}

static void scheda_scelta(GtkNotebook *q, GtkWidget *pagina, guint n, gpointer dati) {
	(void)q; (void)n;
	Finestra *f = dati;
	Scheda *s = g_object_get_data(G_OBJECT(pagina), "scheda");
	if (!s) return;
	usata(s);
	mostra_indirizzo(f, s->vista && webkit_web_view_get_uri(s->vista) ? webkit_web_view_get_uri(s->vista) : s->url);
}

/* la scheda davanti nella sua finestra, con la pagina che riceve i tasti */
static void davanti(Scheda *s) {
	gtk_notebook_set_current_page(GTK_NOTEBOOK(s->fin->quaderno), gtk_notebook_page_num(GTK_NOTEBOOK(s->fin->quaderno), s->contenitore));
	if (s->vista && s->url) gtk_widget_grab_focus(GTK_WIDGET(s->vista));
}

static Scheda *nuova_scheda(Finestra *f, const char *url) {
	Scheda *s = g_new0(Scheda, 1);
	s->fin = f;
	s->url = g_strdup(url);
	s->uso = g_get_monotonic_time();
	s->contenitore = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	g_object_set_data(G_OBJECT(s->contenitore), "scheda", s);
	g_ptr_array_add(schede, s);

	s->etichetta = gtk_label_new(_("Nuova scheda"));
	gtk_label_set_max_width_chars(GTK_LABEL(s->etichetta), 24);
	gtk_label_set_width_chars(GTK_LABEL(s->etichetta), 12);
	gtk_label_set_ellipsize(GTK_LABEL(s->etichetta), PANGO_ELLIPSIZE_END);
	/* aggiungere la prima scheda la sceglie subito, e scheda_scelta crea gia' la vista: niente doppioni */
	gtk_notebook_append_page(GTK_NOTEBOOK(f->quaderno), s->contenitore, s->etichetta);
	if (!s->vista) crea_vista(s);
	return s;
}

static void scheda_libera(Scheda *s) {
	if (s->vista) {
		g_signal_handlers_disconnect_by_data(s->vista, s);
		g_signal_handlers_disconnect_by_data(webkit_web_view_get_user_content_manager(s->vista), s);
		g_object_remove_weak_pointer(G_OBJECT(s->vista), (gpointer *)&s->vista);
	}
	g_object_set_data(G_OBJECT(s->contenitore), "scheda", NULL);
	g_free(s->url);
	g_free(s->titolo);
	g_free(s->riempito);
	g_free(s->fuori);
	g_free(s->video);
	g_free(s);
}

/* ---- la ricerca ---- */

/* la prima riga che non e' un commento, se e' un motore che conosciamo */
static const char *motore_da(const char *percorso) {
	char *testo = NULL;
	const char *trovato = NULL;
	if (!g_file_get_contents(percorso, &testo, NULL, NULL)) return NULL;
	char **righe = g_strsplit(testo, "\n", -1);
	for (char **r = righe; *r && !trovato; r++) {
		g_strstrip(*r);
		if (!**r || **r == '#') continue;
		for (guint i = 0; i < G_N_ELEMENTS(motori); i++) if (!strcmp(*r, motori[i].id)) trovato = motori[i].id;
		break;
	}
	g_strfreev(righe);
	g_free(testo);
	return trovato;
}

static gboolean searxng_installato(void) { return g_file_test("/usr/bin/searxng", G_FILE_TEST_IS_EXECUTABLE); }

/* searxng e' acceso? deve essere il nostro: in ascolto su 127.0.0.1:8888 e di questo utente. lo dice il kernel
 * (/proc/net/tcp ha l'utente di ogni porta): un altro utente che prende la porta prima non vede le ricerche */
static gboolean searxng_acceso(void) {
	FILE *f = fopen("/proc/net/tcp", "r");
	if (!f) return FALSE;
	char riga[256];
	unsigned ip, porta, stato, uid;
	gboolean nostro = FALSE;
	while (fgets(riga, sizeof riga, f))
		/* sl  local_address rem_address st tx_queue:rx_queue tr:tm->when retrnsmt uid ... (0A: in ascolto) */
		if (sscanf(riga, " %*u: %X:%X %*X:%*X %X %*s %*s %*s %u", &ip, &porta, &stato, &uid) == 4 &&
			ip == htonl(INADDR_LOOPBACK) && porta == SEARXNG_PORTA && stato == 0x0A && uid == getuid()) nostro = TRUE;
	fclose(f);
	return nostro;
}

/* l'indirizzo per cercare testo, col motore scelto */
static char *indirizzo_ricerca(const char *testo) {
	char *utente = g_build_filename(g_get_user_config_dir(), "resurgo", "ricerca", NULL);
	const char *id = motore_da(utente);
	g_free(utente);
	if (id && !strcmp(id, "searxng") && !searxng_installato()) id = NULL;
	if (!id) id = searxng_installato() ? "searxng" : motore_da(CERCA_SISTEMA);
	if (!id) id = "mwmbl";
	if (!strcmp(id, "searxng") && !searxng_acceso()) {
		char *argv[] = {"/usr/bin/searxng", NULL};
		g_spawn_async(NULL, argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL);
		id = "mwmbl";
	}
	const char *base = motori[1].indirizzo, *come = NULL;
	for (guint i = 0; i < G_N_ELEMENTS(motori); i++) if (!strcmp(id, motori[i].id)) { base = motori[i].indirizzo; come = motori[i].lingua; }
	/* duckduckgo vuole la regione con la lingua: it-it, fr-fr, ma us-en per l'inglese */
	char *l = !come ? g_strdup("") : strcmp(id, "duckduckgo") ? g_strdup(lingua)
		: !strcmp(lingua, "en") ? g_strdup("us-en") : g_strdup_printf("%s-%s", lingua, lingua);
	char *chiave = g_uri_escape_string(testo, NULL, TRUE), *in_lingua = come ? g_strdup_printf(come, l) : g_strdup("");
	char *url = g_strconcat(base, chiave, in_lingua, NULL);
	g_free(chiave); g_free(in_lingua); g_free(l);
	return url;
}

/* ---- dove va una pagina ---- */

/* l'app esce dal suo sito con un gesto della persona (un link, un modulo): la pagina si apre in Favilla Browser.
 * i rimandi senza gesto (per esempio per entrare con un conto) restano nell'app, e in alto si vede l'origine vera */
static gboolean fuori_dal_sito(Finestra *f, const char *uri) {
	return f->app && !stesso(sito_di(f->app->url), sito_di(uri));
}

static gboolean decidi(WebKitWebView *v, WebKitPolicyDecision *d, WebKitPolicyDecisionType tipo, gpointer dati) {
	Scheda *s = dati;
	if (tipo == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
		/* quello che webkit non sa mostrare si scarica (prima lo ignorava) */
		WebKitResponsePolicyDecision *r = WEBKIT_RESPONSE_POLICY_DECISION(d);
		if (!webkit_response_policy_decision_is_main_frame_main_resource(r) || webkit_response_policy_decision_is_mime_type_supported(r))
			return FALSE;
		webkit_policy_decision_download(d);
		return TRUE;
	}
	WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(d));
	const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
	if (!uri) return FALSE;
	char *o = origine_di(uri);
	gboolean gesto = webkit_navigation_action_is_user_gesture(a);
	if (tipo == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
		/* target=_blank e window.open: solo con un gesto, solo http e https. nel browser una scheda nuova; nell'app
		 * nella stessa finestra se e' del suo sito, se no in Favilla Browser */
		webkit_policy_decision_ignore(d);
		if (o && gesto) {
			if (!s->fin->app) davanti(nuova_scheda(s->fin, uri));
			else if (fuori_dal_sito(s->fin, uri)) apri_nel_browser(uri);
			else webkit_web_view_load_uri(v, uri);
		}
		g_free(o);
		return TRUE;
	}
	if (tipo != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) { g_free(o); return FALSE; }
	/* qui non si sa se e' la pagina o un riquadro (un pagamento, una mappa): lo dice l'inizio del caricamento */
	if (o && gesto && fuori_dal_sito(s->fin, uri)) { g_free(s->fuori); s->fuori = g_strdup(uri); }
	g_free(o);
	/* la nuova scheda cerca aprendo cerca:testo, apre le app con favilla:app/ID e toglie i preferiti con favilla:togli? */
	gboolean cerca = g_str_has_prefix(uri, "cerca:"), app = g_str_has_prefix(uri, "favilla:app/");
	gboolean togli = g_str_has_prefix(uri, "favilla:togli?");
	if (!cerca && !app && !togli) return FALSE;
	webkit_policy_decision_ignore(d);
	/* solo dalla nuova scheda, che e' nostra e senza riquadri: un'altra pagina non puo' cercare ne' accendere searxng */
	if (!nuova_scheda_uri(webkit_web_view_get_uri(v))) return TRUE;
	if (app) {
		apri_app(uri + strlen("favilla:app/"), FALSE);
		return TRUE;
	}
	if (togli) {
		/* la riga nella pagina la toglie nuova.html: niente ricarica, i gruppi aperti restano aperti */
		char *u = g_uri_unescape_string(uri + strlen("favilla:togli?"), NULL), *tab = u ? strchr(u, '\t') : NULL;
		if (tab) { *tab = 0; if (tab[1]) preferiti_scrivi(u, tab + 1, NULL); }
		g_free(u);
		return TRUE;
	}
	char *testo = g_uri_unescape_string(uri + strlen("cerca:"), NULL);
	if (testo && *testo) {
		char *url = indirizzo_ricerca(testo);
		webkit_web_view_load_uri(v, url);
		g_free(url);
	}
	g_free(testo);
	return TRUE;
}

static void vai(GtkEntry *e, gpointer dati) {
	Finestra *f = dati;
	char *testo = g_strstrip(g_strdup(gtk_entry_get_text(e)));
	char *schema = g_uri_parse_scheme(testo);
	int noto = schema && (!g_ascii_strcasecmp(schema, "http") || !g_ascii_strcasecmp(schema, "https")
		|| !g_ascii_strcasecmp(schema, "file") || !g_ascii_strcasecmp(schema, "about"));
	/* senza punto o con spazi non e' un indirizzo: si cerca */
	char *url = noto ? g_strdup(testo) : !strchr(testo, '.') || strchr(testo, ' ') ? indirizzo_ricerca(testo)
		: g_strconcat("https://", testo, NULL);
	g_free(schema);
	g_free(testo);
	Scheda *s = scheda_corrente(f);
	if (s && s->vista) webkit_web_view_load_uri(s->vista, url);
	else if (s) { g_free(s->url); s->url = g_strdup(url); crea_vista(s); }
	else nuova_scheda(f, url);
	g_free(url);
}

/* ---- le finestre ---- */

/* "+" e ctrl+t: una scheda nuova, gia' davanti */
static void scheda_vuota(Finestra *f) {
	nuova_scheda(f, NULL);
	gtk_notebook_set_current_page(GTK_NOTEBOOK(f->quaderno), -1);
	gtk_widget_grab_focus(f->indirizzo);
}

static gboolean tasto(GtkWidget *w, GdkEventKey *ev, gpointer dati) {
	(void)w;
	Finestra *f = dati;
	if (!f->app && (ev->state & GDK_CONTROL_MASK) && (ev->keyval == GDK_KEY_t || ev->keyval == GDK_KEY_T)) {
		scheda_vuota(f);
		return TRUE;
	}
	return FALSE;
}

/* la finestra del browser usata per ultima, o una nuova */
static Finestra *un_browser(void) {
	if (ultimo_browser) return ultimo_browser;
	for (guint i = finestre->len; i-- > 0;) {
		Finestra *f = g_ptr_array_index(finestre, i);
		if (!f->app) return f;
	}
	Finestra *f = nuova_finestra(NULL, FALSE);
	return f;
}

static void apri_nel_browser(const char *url) {
	Finestra *f = un_browser();
	davanti(nuova_scheda(f, url));
	gtk_window_present(GTK_WINDOW(f->finestra));
}

static void apri_app(const char *id, int grande) {
	for (guint i = 0; i < finestre->len; i++) {
		Finestra *f = g_ptr_array_index(finestre, i);
		if (f->app && !strcmp(f->app->id, id)) { gtk_window_present(GTK_WINDOW(f->finestra)); return; }
	}
	App *a = app_da_id(id);
	if (!a) { fprintf(stderr, "favilla: non c'e' l'app %s\n", id); return; }
	nuova_scheda(nuova_finestra(a, grande), a->url);
}

/* su wayland l'app_id della finestra: resurgo-web-ID per le app (quella del browser resta favilla) */
static void mappata(GtkWidget *w, gpointer dati) {
	Finestra *f = dati;
#ifdef GDK_WINDOWING_WAYLAND
	GdkWindow *g = gtk_widget_get_window(w);
	if (f->app && GDK_IS_WAYLAND_WINDOW(g)) {
		char *id = g_strconcat(PREFISSO_APP, f->app->id, NULL);
		gdk_wayland_window_set_application_id(g, id);
		g_free(id);
	}
#else
	(void)w; (void)f;
#endif
}

static void attivata(GtkWidget *w, GParamSpec *p, gpointer dati) {
	(void)p;
	Finestra *f = dati;
	if (!gtk_window_is_active(GTK_WINDOW(w))) return;
	ultima = f;
	if (!f->app) ultimo_browser = f;
	usata(scheda_corrente(f));
}

static void chiusa(GtkWidget *w, gpointer dati) {
	(void)w;
	Finestra *f = dati;
	/* da qui la finestra si smonta: niente piu' segnali verso f */
	g_signal_handlers_disconnect_by_data(f->finestra, f);
	g_signal_handlers_disconnect_by_data(f->quaderno, f);
	for (guint i = schede->len; i-- > 0;) {
		Scheda *s = g_ptr_array_index(schede, i);
		if (s->fin == f) { g_ptr_array_remove_index(schede, i); scheda_libera(s); }
	}
	if (attesa.fin == f) { attesa.fin = NULL; barra_chiudi(); }
	g_ptr_array_remove(finestre, f);
	if (ultima == f) ultima = NULL;
	if (ultimo_browser == f) ultimo_browser = NULL;
	app_libera(f->app);
	g_free(f);
	g_application_release(applicazione);
}

static void indietro(Finestra *f) {
	Scheda *s = scheda_corrente(f);
	if (s && s->vista) webkit_web_view_go_back(s->vista);
}

static void ricarica(Finestra *f) {
	Scheda *s = scheda_corrente(f);
	if (s && s->vista) webkit_web_view_reload(s->vista);
}

static void nel_browser(Finestra *f) {
	Scheda *s = scheda_corrente(f);
	const char *uri = s && s->vista ? webkit_web_view_get_uri(s->vista) : s ? s->url : NULL;
	if (uri) apri_nel_browser(uri);
}

static void menu_aggiungi(Finestra *f) {
	Scheda *s = scheda_corrente(f);
	if (s && s->vista) proponi_app(s, TRUE);
}

static GtkWidget *pulsante_menu(const char *voce, GCallback cb, Finestra *f) {
	GtkWidget *menu = gtk_menu_new(), *v = gtk_menu_item_new_with_label(voce), *b = gtk_menu_button_new();
	g_signal_connect_swapped(v, "activate", cb, f);
	gtk_menu_shell_append(GTK_MENU_SHELL(menu), v);
	gtk_widget_show_all(menu);
	gtk_menu_button_set_popup(GTK_MENU_BUTTON(b), menu);
	gtk_button_set_image(GTK_BUTTON(b), gtk_image_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON));
	gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
	gtk_widget_set_tooltip_text(b, _("Menu"));
	return b;
}

static GtkWidget *pulsante(const char *icona, const char *aiuto, GCallback cb, Finestra *f) {
	GtkWidget *b = gtk_button_new_from_icon_name(icona, GTK_ICON_SIZE_BUTTON);
	gtk_widget_set_tooltip_text(b, aiuto);
	g_signal_connect_swapped(b, "clicked", cb, f);
	return b;
}

/* i pulsanti della finestra come quelli delle altre: a sinistra con lo stile mac */
static gboolean stile_mac(void) {
	char *f = g_build_filename(g_get_user_config_dir(), "resurgo", "aspetto", NULL), *testo = NULL;
	gboolean mac = g_file_get_contents(f, &testo, NULL, NULL) && strstr(testo, "stile=mac");
	g_free(testo);
	g_free(f);
	return mac;
}

/* la barra del titolo di un'app: icona, nome, lucchetto e origine vera; Indietro, Ricarica e il menu */
static GtkWidget *testata(Finestra *f) {
	GtkWidget *hb = gtk_header_bar_new();
	/* non si vede (c'e' il titolo nostro), ma gtk lo copia nel titolo della finestra, quello che legge il pannello */
	gtk_header_bar_set_title(GTK_HEADER_BAR(hb), f->app->nome);
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(hb), TRUE);
	gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(hb), stile_mac() ? "close,minimize,maximize:" : ":minimize,maximize,close");
	GtkWidget *titolo = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GdkPixbuf *p = f->app->icona ? gdk_pixbuf_new_from_file_at_size(f->app->icona, 20, 20, NULL) : NULL;
	if (p) {
		gtk_box_pack_start(GTK_BOX(titolo), gtk_image_new_from_pixbuf(p), FALSE, FALSE, 0);
		g_object_unref(p);
	}
	GtkWidget *nome = gtk_label_new(NULL);
	char *m = g_markup_printf_escaped("<b>%s</b>", f->app->nome);
	gtk_label_set_markup(GTK_LABEL(nome), m);
	g_free(m);
	gtk_box_pack_start(GTK_BOX(titolo), nome, FALSE, FALSE, 0);
	f->lucchetto = gtk_image_new();
	gtk_widget_set_margin_start(f->lucchetto, 8);
	f->origine = gtk_label_new("");
	/* un host lungo si accorcia all'inizio: la fine (il sito vero) si vede sempre */
	gtk_label_set_ellipsize(GTK_LABEL(f->origine), PANGO_ELLIPSIZE_START);
	gtk_label_set_max_width_chars(GTK_LABEL(f->origine), 40);
	gtk_style_context_add_class(gtk_widget_get_style_context(f->origine), "dim-label");
	gtk_box_pack_start(GTK_BOX(titolo), f->lucchetto, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(titolo), f->origine, FALSE, FALSE, 0);
	gtk_header_bar_set_custom_title(GTK_HEADER_BAR(hb), titolo);
	gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), pulsante("go-previous-symbolic", _("Indietro"), G_CALLBACK(indietro), f));
	gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), pulsante("view-refresh-symbolic", _("Ricarica"), G_CALLBACK(ricarica), f));
	gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), pulsante_menu(_("Apri in Favilla Browser"), G_CALLBACK(nel_browser), f));
	return hb;
}

static Finestra *nuova_finestra(App *app, int grande) {
	Finestra *f = g_new0(Finestra, 1);
	f->app = app;
	f->finestra = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	GtkWindow *w = GTK_WINDOW(f->finestra);
	/* il titolo e' il nome dell'app, mai quello della pagina */
	gtk_window_set_title(w, app ? app->nome : senza_filtro ? _("Favilla Browser (blocco della pubblicita' non attivo)") : "Favilla Browser");
	gtk_window_set_default_size(w, 1024, 700);
	if (app && app->icona) gtk_window_set_icon_from_file(w, app->icona, NULL);
	if (grande) gtk_window_maximize(w);
	g_signal_connect(f->finestra, "map", G_CALLBACK(mappata), f);
	g_signal_connect(f->finestra, "destroy", G_CALLBACK(chiusa), f);
	g_signal_connect(f->finestra, "key-press-event", G_CALLBACK(tasto), f);
	g_signal_connect(f->finestra, "notify::is-active", G_CALLBACK(attivata), f);

	GtkWidget *scatola = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	if (app) {
		gtk_style_context_add_class(gtk_widget_get_style_context(f->finestra), "resurgo-app");
		gtk_window_set_titlebar(w, testata(f));
	} else {
		/* un po' d'aria attorno alla barra dell'indirizzo, che non stia attaccata ai bordi */
		GtkWidget *riga = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
		g_object_set(riga, "margin-start", 10, "margin-end", 10, "margin-top", 6, "margin-bottom", 6, NULL);
		f->indirizzo = gtk_entry_new();
		gtk_entry_set_placeholder_text(GTK_ENTRY(f->indirizzo), _("Cerca o scrivi un indirizzo"));
		g_signal_connect(f->indirizzo, "activate", G_CALLBACK(vai), f);
		gtk_box_pack_start(GTK_BOX(riga), f->indirizzo, TRUE, TRUE, 0);
		GtkWidget *menu = pulsante_menu(_("Aggiungi come app"), G_CALLBACK(menu_aggiungi), f);
		GtkWidget *v = gtk_menu_item_new_with_label(_("Aggiungi ai preferiti"));
		g_signal_connect_swapped(v, "activate", G_CALLBACK(menu_preferito), f);
		gtk_menu_shell_append(GTK_MENU_SHELL(gtk_menu_button_get_popup(GTK_MENU_BUTTON(menu))), v);
		gtk_widget_show(v);
		gtk_box_pack_start(GTK_BOX(riga), menu, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(scatola), riga, FALSE, FALSE, 0);
	}
	/* la barra delle domande, sopra le schede: nascosta finche' non chiede qualcosa */
	f->barra = gtk_info_bar_new();
	f->barra_testo = gtk_label_new("");
	gtk_label_set_line_wrap(GTK_LABEL(f->barra_testo), TRUE);
	f->barra_pulsanti = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *area = gtk_info_bar_get_content_area(GTK_INFO_BAR(f->barra));
	gtk_box_pack_start(GTK_BOX(area), f->barra_testo, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(area), f->barra_pulsanti, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(scatola), f->barra, FALSE, FALSE, 0);

	f->quaderno = gtk_notebook_new();
	if (app) {
		gtk_notebook_set_show_tabs(GTK_NOTEBOOK(f->quaderno), FALSE);
		gtk_notebook_set_show_border(GTK_NOTEBOOK(f->quaderno), FALSE);
	} else {
		gtk_notebook_set_scrollable(GTK_NOTEBOOK(f->quaderno), TRUE);
		GtkWidget *piu = gtk_button_new_from_icon_name("list-add-symbolic", GTK_ICON_SIZE_BUTTON);
		gtk_button_set_relief(GTK_BUTTON(piu), GTK_RELIEF_NONE);
		gtk_widget_set_tooltip_text(piu, _("Nuova scheda (Ctrl+T)"));
		g_signal_connect_swapped(piu, "clicked", G_CALLBACK(scheda_vuota), f);
		gtk_notebook_set_action_widget(GTK_NOTEBOOK(f->quaderno), piu, GTK_PACK_END);
		gtk_widget_show(piu);
	}
	g_signal_connect(f->quaderno, "switch-page", G_CALLBACK(scheda_scelta), f);
	gtk_box_pack_start(GTK_BOX(scatola), f->quaderno, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(f->finestra), scatola);
	g_ptr_array_add(finestre, f);
	ultima = f;
	if (!app) ultimo_browser = f;
	g_application_hold(applicazione);
	gtk_widget_show_all(f->finestra);
	gtk_widget_hide(f->barra);
	return f;
}

/* ---- la riga di comando ---- */

static void esegui(char **argv) {
	int grande = 0, k = 1;
	const char *app = NULL;
	for (; argv[k]; k++) {
		if (!strcmp(argv[k], "--misura") && argv[k + 1]) k++;
		else if (!strcmp(argv[k], "--senza-blocco") || !strcmp(argv[k], "--con-media")) continue;
		else if (!strcmp(argv[k], "--grande")) grande = 1;
		else if (!strcmp(argv[k], "--app") && argv[k + 1]) app = argv[++k];
		else break;
	}
	if (app) { apri_app(app, grande); return; }
	/* senza indirizzi una finestra nuova; con gli indirizzi, schede nella finestra del browser usata per ultima */
	Finestra *f = !argv[k] || grande || !ultimo_browser ? nuova_finestra(NULL, grande) : ultimo_browser;
	if (!argv[k]) nuova_scheda(f, NULL);
	Scheda *prima = NULL;
	for (; argv[k]; k++) {
		/* cerca:testo dalla riga di comando (chi lancia favilla), come dalla nuova scheda */
		char *testo = g_str_has_prefix(argv[k], "cerca:") ? g_uri_unescape_string(argv[k] + strlen("cerca:"), NULL) : NULL;
		char *url = testo && *testo ? indirizzo_ricerca(testo) : NULL;
		/* un file aperto da File (un pdf) arriva come percorso, non come file:// */
		if (!url && g_path_is_absolute(argv[k])) url = g_filename_to_uri(argv[k], NULL, NULL);
		Scheda *s = nuova_scheda(f, url ? url : argv[k]);
		if (!prima) prima = s;
		g_free(url);
		g_free(testo);
	}
	if (prima) davanti(prima);
	gtk_window_present(GTK_WINDOW(f->finestra));
	if (misura) g_timeout_add_seconds(scadenza, fine_misura, GINT_TO_POINTER(1));
}

static int riga_di_comando(GApplication *a, GApplicationCommandLine *cl, gpointer dati) {
	(void)a; (void)dati;
	char **argv = g_application_command_line_get_arguments(cl, NULL);
	/* un'app che non c'e' lo si dice a chi l'ha chiesta */
	for (int k = 1; argv[k]; k++) {
		if (strcmp(argv[k], "--app")) continue;
		App *x = argv[k + 1] ? app_da_id(argv[k + 1]) : NULL;
		if (!x) {
			g_application_command_line_printerr(cl, "favilla: non c'e' l'app %s\n", argv[k + 1] ? argv[k + 1] : "");
			g_strfreev(argv);
			return 1;
		}
		app_libera(x);
	}
	if (filtro_fatto) { esegui(argv); g_strfreev(argv); }
	else g_ptr_array_add(in_attesa, argv);
	return 0;
}

static void filtro_finito(void) {
	filtro_fatto = 1;
	for (guint i = 0; i < in_attesa->len; i++) esegui(g_ptr_array_index(in_attesa, i));
	g_ptr_array_set_size(in_attesa, 0);
	g_application_release(applicazione);
}

static void filtro_pronto(GObject *store, GAsyncResult *ris, gpointer dati) {
	(void)dati;
	GError *err = NULL;
	filtro = webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(store), ris, &err);
	if (!filtro) {
		fprintf(stderr, "favilla: filtro non caricato: %s\n", err->message);
		g_error_free(err);
		senza_filtro = 1;
	} else {
		fprintf(stderr, "favilla: filtro compilato in %.2f s\n", (g_get_monotonic_time() - avvio) / 1e6);
	}
	filtro_finito();
}

static void filtro_dalla_cache(GObject *store, GAsyncResult *ris, gpointer dati) {
	filtro = webkit_user_content_filter_store_load_finish(WEBKIT_USER_CONTENT_FILTER_STORE(store), ris, NULL);
	if (filtro) {
		fprintf(stderr, "favilla: filtro dalla cache in %.2f s\n", (g_get_monotonic_time() - avvio) / 1e6);
		filtro_finito();
		return;
	}
	/* prima volta: compilo le regole json, webkit le salva gia' compilate per i prossimi avvii */
	GFile *f = g_file_new_for_path(FILTRO_JSON);
	GBytes *json = g_file_load_bytes(f, NULL, NULL, NULL);
	g_object_unref(f);
	if (!json) {
		fprintf(stderr, "favilla: manca %s\n", FILTRO_JSON);
		senza_filtro = 1;
		filtro_finito();
		return;
	}
	webkit_user_content_filter_store_save(WEBKIT_USER_CONTENT_FILTER_STORE(store), FILTRO_ID, json, NULL, filtro_pronto, dati);
	g_bytes_unref(json);
}

/* il filtro compilato nel pacchetto vale solo con la stessa versione di webkit: se non va, cache dell'utente */
static void filtro_dal_pacchetto(GObject *store, GAsyncResult *ris, gpointer dati) {
	filtro = webkit_user_content_filter_store_load_finish(WEBKIT_USER_CONTENT_FILTER_STORE(store), ris, NULL);
	if (filtro) {
		fprintf(stderr, "favilla: filtro pronto in %.2f s\n", (g_get_monotonic_time() - avvio) / 1e6);
		filtro_finito();
		return;
	}
	char *dir = g_build_filename(g_get_user_cache_dir(), "favilla", "filtri", NULL);
	g_mkdir_with_parents(dir, 0700); /* webkit non crea la cartella da solo */
	WebKitUserContentFilterStore *cache = webkit_user_content_filter_store_new(dir);
	g_free(dir);
	webkit_user_content_filter_store_load(cache, FILTRO_ID, NULL, filtro_dalla_cache, dati);
}

/* solo nel processo che tiene le finestre */
static void avvia(GApplication *a, gpointer dati) {
	(void)dati;
	gtk_init(NULL, NULL);
	gtk_window_set_default_icon_name("favilla");
	schede = g_ptr_array_new();
	finestre = g_ptr_array_new();
	in_attesa = g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);

	/* quante schede tenere sveglie: lo decide mantice in base alla memoria */
	char *conf = NULL;
	if (g_file_get_contents("/run/mantice/favilla", &conf, NULL, NULL)) {
		char *v = strstr(conf, "schede_attive=");
		if (v) schede_attive = atoi(v + strlen("schede_attive="));
		g_free(conf);
	}
	if (g_getenv("FAVILLA_SCHEDE")) schede_attive = atoi(g_getenv("FAVILLA_SCHEDE"));
	g_file_get_contents(PASSWORD_JS, &password_js, NULL, NULL);
	leggi_zoom();
	char *aspetto = g_build_filename(g_get_user_config_dir(), "resurgo", "aspetto", NULL);
	GFile *fa = g_file_new_for_path(aspetto);
	/* resta aperto finche' c'e' favilla: non si libera */
	GFileMonitor *mon = g_file_monitor_file(fa, G_FILE_MONITOR_NONE, NULL, NULL);
	if (mon) g_signal_connect(mon, "changed", G_CALLBACK(aspetto_cambiato), NULL);
	g_object_unref(fa);
	g_free(aspetto);

	/* tutte le viste stanno nel contesto di default: un processo di rete, gli stessi cookie */
	WebKitWebContext *c = webkit_web_context_get_default();
	/* i siti nella lingua scelta, poi in inglese (Accept-Language) */
	const char *lingue[] = {lingua, "en", NULL};
	if (strcmp(lingua, "en")) webkit_web_context_set_preferred_languages(c, lingue);
	else webkit_web_context_set_preferred_languages(c, lingue + 1);
	webkit_web_context_register_uri_scheme(c, "favilla", pagina_favilla, NULL, NULL);
	/* le pagine dei siti non possono caricare favilla:nuova */
	webkit_security_manager_register_uri_scheme_as_local(webkit_web_context_get_security_manager(c), "favilla");
	g_signal_connect(c, "download-started", G_CALLBACK(scaricamento_iniziato), NULL);
	sessione = soup_session_new_with_options("timeout", 20, NULL);
	GtkCssProvider *css = gtk_css_provider_new();
	gtk_css_provider_load_from_data(css, ".resurgo-app decoration { box-shadow: 0 0 0 1px #DCDCDC; border-radius: 0; }"
		" .resurgo-app headerbar { border-radius: 0; }", -1, NULL);
	gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(css);

	g_application_hold(a); /* finche' il filtro non e' pronto */
	if (senza_blocco) {
		filtro_finito();
	} else {
		WebKitUserContentFilterStore *pronto = webkit_user_content_filter_store_new(FILTRO_PRONTO);
		webkit_user_content_filter_store_load(pronto, FILTRO_ID, NULL, filtro_dal_pacchetto, NULL);
	}
}

int main(int argc, char **argv) {
	avvio = g_get_monotonic_time();
	setlocale(LC_ALL, "");
	bindtextdomain(GETTEXT_PACKAGE, "/usr/share/locale");
	bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
	const char *l = g_get_language_names()[0];
	if (g_ascii_isalpha(l[0]) && g_ascii_isalpha(l[1]) && (!l[2] || l[2] == '_' || l[2] == '.')) {
		lingua[0] = g_ascii_tolower(l[0]); lingua[1] = g_ascii_tolower(l[1]);
	}
	/* queste valgono per tutto il processo: contano solo per la favilla che parte per prima */
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--misura") && i + 1 < argc) { misura = 1; scadenza = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--senza-blocco")) senza_blocco = 1;
		else if (!strcmp(argv[i], "--con-media")) senza_media = 0;
	}
	/* in misura una favilla da sola, che scrive i risultati e finisce */
	applicazione = g_application_new("org.resurgo.Favilla",
		G_APPLICATION_HANDLES_COMMAND_LINE | (misura ? G_APPLICATION_NON_UNIQUE : 0));
	g_signal_connect(applicazione, "startup", G_CALLBACK(avvia), NULL);
	g_signal_connect(applicazione, "command-line", G_CALLBACK(riga_di_comando), NULL);
	int r = g_application_run(applicazione, argc, argv);
	/* i processi di webkit non devono sopravvivere a favilla: senza questo restano in memoria per un po' */
	for (guint k = 0; schede && k < schede->len; k++) {
		Scheda *s = g_ptr_array_index(schede, k);
		if (s->vista) webkit_web_view_terminate_web_process(s->vista);
	}
	g_object_unref(applicazione);
	return r;
}
