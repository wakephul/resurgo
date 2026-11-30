/*
 * resurgo sta girando "dal vivo" (non installato sul disco)? serve a pannello e benvenuto per mostrare
 * l'installazione solo quando ha senso. dal vivo vuol dire: partito da un file o dalla rete
 * (resurgo.vivo= nella riga del kernel) o da un disco rimovibile o usb (la chiavetta).
 * RESURGO_DAL_VIVO=1 o =0 decide al posto del controllo (per le prove).
 */
#include <glib.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

static gboolean dal_vivo(void) {
	const char *forza = g_getenv("RESURGO_DAL_VIVO");
	if (forza) return !strcmp(forza, "1");
	char *riga = NULL;
	gboolean si = FALSE;
	if (g_file_get_contents("/proc/cmdline", &riga, NULL, NULL)) si = strstr(riga, "resurgo.vivo=") != NULL;
	g_free(riga);
	if (si) return TRUE;
	/* il dispositivo di / e, risalendo in /sys, il suo disco: usb o "removable" */
	struct stat st;
	if (stat("/", &st) || !major(st.st_dev)) return FALSE;
	char *link = g_strdup_printf("/sys/dev/block/%u:%u", major(st.st_dev), minor(st.st_dev));
	char *vero = realpath(link, NULL);
	g_free(link);
	if (!vero) return FALSE;
	si = strstr(vero, "/usb") != NULL;
	for (int k = 0; k < 2 && !si; k++) {
		/* la partizione (k = 0) o il disco che la contiene (k = 1) */
		char *f = g_build_filename(vero, "removable", NULL), *c = NULL;
		if (g_file_get_contents(f, &c, NULL, NULL)) si = c[0] == '1';
		g_free(f); g_free(c);
		char *su = g_path_get_dirname(vero);
		free(vero); vero = strdup(su); g_free(su);
	}
	free(vero);
	return si;
}
