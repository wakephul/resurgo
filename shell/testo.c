/*
 * resurgo-testo FRASE [ARGOMENTO...]: la frase nella lingua scelta, coi %s al posto degli argomenti, e un a capo.
 * per gli script del sistema (busybox non ha gettext): le loro frasi stanno nel dominio "resurgo" (shell/po) con
 * quelle delle finestre. la lingua e' LANG, che doas lascia passare (setenv nelle regole di costruisci.sh); i
 * servizi che partono senza (all'avvio, come root) prendono quella scelta dall'utente del desktop.
 * ponytail: un solo utente del desktop (uid 1000); con piu' utenti i servizi parlano la lingua del primo
 */
#include <libintl.h>
#include <locale.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* "fr" da un file di lingua (vedi lingua.h), se c'e' */
static int da_file(const char *f, char *l) {
	FILE *in = fopen(f, "r");
	if (!in) return 0;
	if (!fgets(l, 4, in)) l[0] = 0;
	fclose(in);
	l[strcspn(l, "\n")] = 0;
	return strlen(l) == 2;
}

int main(int argc, char **argv) {
	if (argc < 2) return 2;
	if (!getenv("LANG") && !getenv("LC_ALL") && !getenv("LC_MESSAGES")) {
		struct passwd *p = getpwuid(1000);
		char f[512] = "", l[4], v[16];
		if (p) snprintf(f, sizeof f, "%s/.config/resurgo/lingua", p->pw_dir);
		if ((*f && da_file(f, l)) || da_file("/etc/resurgo/lingua", l)) {
			snprintf(v, sizeof v, "%s.UTF-8", l);
			setenv("LANG", v, 1);
		}
	}
	setlocale(LC_ALL, "");
	bindtextdomain("resurgo", "/usr/share/locale");
	bind_textdomain_codeset("resurgo", "UTF-8");
	int k = 2;
	for (const char *t = dgettext("resurgo", argv[1]); *t; t++) {
		if (t[0] == '%' && t[1] == 's') { if (k < argc) fputs(argv[k++], stdout); t++; }
		else if (t[0] == '%' && t[1] == '%') { putchar('%'); t++; }
		else putchar(*t);
	}
	putchar('\n');
	return 0;
}
