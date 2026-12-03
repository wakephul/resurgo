/*
 * favilla-sql: una domanda sql a un database sqlite, le righe su stdout con i campi separati da tab.
 * serve all'installatore per leggere i preferiti di windows (places.sqlite di firefox, e il json di chrome con
 * json_tree) senza il programma sqlite3, che pesa 2 MB: libsqlite3 nel sistema c'e' gia', la vuole webkit.
 *
 *   favilla-sql DATABASE DOMANDA [FILE]     ?1 nella domanda e' il testo di FILE (":memory:" come database)
 *
 * tab e a capo dentro i valori diventano spazi: ogni riga resta una riga.
 */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>

/* ponytail: il file intero in memoria, va bene per i preferiti (pochi MB al massimo) */
static char *leggi(const char *nome, long *n) {
	FILE *f = fopen(nome, "rb");
	char *b = NULL;
	if (f && !fseek(f, 0, SEEK_END) && (*n = ftell(f)) >= 0 && *n < 64L * 1024 * 1024 && !fseek(f, 0, SEEK_SET)
		&& (b = malloc(*n + 1)) && fread(b, 1, *n, f) != (size_t)*n) { free(b); b = NULL; }
	if (f) fclose(f);
	return b;
}

int main(int argc, char **argv) {
	sqlite3 *db;
	sqlite3_stmt *st;
	if (argc < 3) { fprintf(stderr, "uso: favilla-sql DATABASE DOMANDA [FILE]\n"); return 2; }
	if (sqlite3_open_v2(argv[1], &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK
		|| sqlite3_prepare_v2(db, argv[2], -1, &st, NULL) != SQLITE_OK) {
		fprintf(stderr, "favilla-sql: %s\n", sqlite3_errmsg(db));
		return 1;
	}
	if (argc > 3) {
		long n = 0;
		char *testo = leggi(argv[3], &n);
		if (!testo) { fprintf(stderr, "favilla-sql: non leggo %s\n", argv[3]); return 1; }
		sqlite3_bind_text(st, 1, testo, n, free);
	}
	int r;
	while ((r = sqlite3_step(st)) == SQLITE_ROW) {
		for (int i = 0; i < sqlite3_column_count(st); i++) {
			const unsigned char *v = sqlite3_column_text(st, i);
			if (i) putchar('\t');
			for (; v && *v; v++) putchar(*v == '\t' || *v == '\n' || *v == '\r' ? ' ' : *v);
		}
		putchar('\n');
	}
	if (r != SQLITE_DONE) fprintf(stderr, "favilla-sql: %s\n", sqlite3_errmsg(db));
	sqlite3_finalize(st);
	sqlite3_close(db);
	return r == SQLITE_DONE ? 0 : 1;
}
