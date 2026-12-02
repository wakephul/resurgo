# Modalità web: i siti come app

02/12/2026. La modalità "Solo internet" è un Resurgo più semplice, dove i siti sono app, come su un Chromebook. I documenti invece restano sul computer. Qui c'è tutto: prima la parte di Favilla (le app web, Favilla Browser che propone di aggiungerle, i file scaricati, la pagina senza connessione), poi quella della shell (il lanciatore, la barra con le app fissate, i documenti). La parte di Favilla è provata in QEMU x86_64 con 2 GB e `PROVA=web`, quella della shell con `PROVA=lanciatore`, più sotto.

## Un processo solo per tutte le finestre

Prima ogni `favilla` era un processo a sé, con la sua finestra. Ora la prima favilla che parte tiene tutte le finestre, del browser e delle app. Le altre passano la riga di comando alla prima su D-Bus (`org.resurgo.Favilla`, con GApplication) ed escono subito. Così:

- c'è un solo processo di rete di WebKit e i cookie sono gli stessi dappertutto: se entri in un sito dal browser, sei dentro anche nella sua app;
- `favilla --app mappe` lanciato da qualunque parte apre una finestra nel processo che c'è già. Se la finestra di quell'app è già aperta, viene avanti;
- `favilla indirizzo` apre una scheda nella finestra del browser usata per ultima, `favilla` da solo una finestra nuova;
- `favilla --misura` resta un processo a parte, come prima, così le prove vecchie non cambiano.

Nella prova, dopo il secondo lancio e dopo `favilla --app posta`, c'era sempre un solo processo `favilla` e un solo processo di rete di WebKit. Un'app che non esiste (`favilla --app nonce`) esce con 1 e lo dice.

## Le app

Un'app è un file `.desktop`: `resurgo-web-ID.desktop`, con l'indirizzo d'inizio in `X-Resurgo-Url`. Quelle di partenza sono nel pacchetto di Favilla, in `/usr/share/applications`: Documenti (cryptpad.fr, per scrivere insieme ad altri), Mappe (openstreetmap.org), Meteo (ilmeteo.it), Libri (liberliber.it) e Dizionario (it.wiktionary.org). Le icone sono cerchi colorati con l'iniziale disegnata a tratti nell'SVG, senza testo, così non dipendono dai caratteri installati. Quelle aggiunte dalla persona stanno in `~/.local/share/applications`, con l'icona in `~/.local/share/resurgo/app/ID.png`. Un file della persona con lo stesso nome prende il posto di uno di partenza, e con `Hidden=true` lo nasconde.

L'ID è fatto solo di lettere minuscole, cifre e trattini, e Favilla lo ricontrolla ogni volta che lo legge: finisce nel nome di un file e nella riga `Exec`. Quello che arriva dal sito (nome, indirizzo, icona) non decide mai un percorso.

### La finestra di un'app

Non ha la barra degli indirizzi né le schede. La barra del titolo è di Favilla (una GtkHeaderBar): icona, nome, un lucchetto e l'origine vera della pagina, per esempio `localhost:8080` o `it.wiktionary.org`, poi Indietro, Ricarica e un menu con "Apri in Favilla Browser". L'origine la prende da WebKit a ogni cambio di indirizzo, non dalla pagina, quindi una pagina non può fingersi un altro sito. Un host lungo si accorcia all'inizio, così la fine (il sito vero) si vede sempre. Il titolo della finestra è il nome dell'app, mai quello della pagina. I pulsanti delle finestre seguono lo stile: a destra con lo stile Windows, a sinistra con lo stile Mac.

![L'app Posta, aggiunta dal sito di prova](foto/web-app-finestra.png)

Ogni finestra ha il suo `app_id` su Wayland: `favilla` per il browser, `resurgo-web-ID` per le app. GTK 3.24.52 di Alpine ha `gdk_wayland_window_set_application_id`, che Favilla chiama quando la finestra appare. Nella prova `wlrctl toplevel find app_id:resurgo-web-posta` e `app_id:resurgo-web-dizionario` trovano le finestre, e il pannello le mostra col nome dell'app.

Un link verso un altro sito, cliccato (o scelto con la tastiera) nell'app, si apre in Favilla Browser e l'app resta sulla sua pagina. "Altro sito" vuol dire un altro dominio registrabile, con la lista dei suffissi di libsoup: `wiki.openstreetmap.org` è ancora Mappe. I rimandi senza un gesto della persona, per esempio quando un sito ti manda a entrare con un conto altrove, restano nell'app, e in alto si vede l'origine vera. Le pagine che chiedono una finestra nuova (`target=_blank`) aprono una scheda nel browser, o nell'app stessa se sono del suo sito.

![Il link verso 127.0.0.1:8081 si è aperto in Favilla Browser](foto/web-link-fuori.png)

## Aggiungere un sito come app

Quando una pagina finisce di caricarsi, Favilla Browser chiede nella barra "Vuoi Posta come app? Si apre nella sua finestra e la trovi nella barra." con Aggiungi e No. Lo chiede una volta sola per sito: il sito finisce in `~/.config/favilla/app-chieste` appena la barra appare, quindi né No né lasciar perdere fanno tornare la domanda. Non lo chiede per i motori di ricerca, per i siti che sono già app, né quando la barra sta già chiedendo altro (una password). Dal menu del browser c'è sempre "Aggiungi come app", anche per i siti già chiesti.

![La barra che propone l'app](foto/web-barra-app.png)

Il nome e l'icona:

- uno script nel mondo JavaScript di Favilla (quello delle password, separato dalla pagina) legge dal documento dov'è il manifest, il titolo e l'icona PNG o JPEG più adatta (`apple-touch-icon` o `icon`);
- se c'è un manifest, Favilla lo scarica: solo https o la stessa origine della pagina, al massimo 64 KB, senza cookie e senza seguire i rimandi (un rimando potrebbe portare a un indirizzo della rete di casa). Lo legge come JSON con JavaScriptCore, niente eval. Prende `short_name` (o `name`), `start_url` solo se ha la stessa origine della pagina, e l'icona PNG o JPEG per tutti gli usi più vicina a 128 punti;
- l'icona si scarica con le stesse regole, al massimo 1 MB. Prima di decodificarla Favilla legge le dimensioni dall'intestazione del PNG o del JPEG e la scarta se è sotto 48 o sopra 2048 punti: niente immagini enormi in memoria. La decodifica la fa gdk-pixbuf, che in Alpine 3.24 passa da glycin, in un processo chiuso. Si salva in PNG a 128 punti;
- senza manifest valgono il titolo della pagina e la sua icona; senza icona, un cerchio colorato con l'iniziale, come le app di partenza.

Nella prova, dal sito di prova con manifest: nome "Posta" (lo `short_name`), indirizzo `http://localhost:8080/posta.html` (lo `start_url`), icona PNG di 1616 byte presa dal manifest. Poi la barra dice "Fatto: Posta è tra le app." con Apri.

Per togliere un'app basta cancellare il suo `.desktop` (o, per una di partenza, nasconderla): lo fa il lanciatore col tasto destro, più sotto.

## La nuova scheda

`nuova.html` non ha più i siti scritti dentro. Favilla la serve come `favilla:nuova` e ci mette le app dai file `.desktop`, in ordine di nome, con le icone dentro la pagina. Un clic su un'app apre la sua finestra: `favilla:app/ID` vale solo dalla nuova scheda, come già `cerca:`. Lo schema `favilla:` è registrato come locale, quindi le pagine dei siti non lo possono caricare.

![La nuova scheda con le app di partenza](foto/web-nuova-scheda.png)

## I file scaricati

Prima Favilla ignorava tutto quello che WebKit non sa mostrare. Ora lo scarica nella cartella Scaricati (quella di `user-dirs.dirs`, `~/Download` se non c'è), col nome suggerito ripulito (niente cartelle, caratteri di controllo, punti all'inizio) e senza mai sovrascrivere: un secondo `lettera.odt` diventa `lettera (2).odt`. Durante lo scaricamento la barra dice "Sto scaricando ...", alla fine "Scaricato: ..." con Apri, Mostra nella cartella e Chiudi.

Apri c'è solo per documenti, immagini, audio, video, PDF e testo, e solo se il tipo dal nome e quello dal contenuto sono tutti e due di questi. Un programma, uno script o un `.desktop` non hanno Apri, e i file scaricati non sono mai eseguibili. Apri usa il programma predefinito per quel tipo; se non c'è, le immagini si aprono in Favilla e per il resto la barra lo dice. Niente va mai caricato in rete da solo. Con `mimeapps.list` della shell, per documenti, PDF, immagini e video il predefinito c'è sempre: se manca il programma vero, parte `resurgo-apri`, che dice quale installare (più sotto). Il messaggio nella barra resta per i tipi che `mimeapps.list` non conosce, come il testo semplice.

![lettera.odt scaricato](foto/web-scaricato-documento.png)
![Nessun programma per aprirlo](foto/web-apri-senza-programma.png)

Nella prova: `lettera.odt` scaricato con Apri; Apri senza un programma per i documenti installato mostra "Su questo computer non c'è un programma per aprire questo file. Lo trovi nella cartella Scaricati."; `programma.bin` (uno script) scaricato senza Apri. Tutti e due con i permessi `-rw-r--r--`.

## Senza connessione

Quando una pagina non si carica (rete assente, nome che non esiste, porta chiusa), al posto della pagina d'errore di WebKit Favilla mostra una pagina sua: "Non c'è connessione", "Non riesco a raggiungere sito. Controlla la rete e riprova." e Riprova. Riprova è un link all'indirizzo che non si è caricato, già col fuoco. Con `location.reload()` WebKit ricaricava una pagina vuota, l'ho visto nella prima prova. Le interruzioni volute (un file che diventa uno scaricamento, una navigazione fermata da Favilla) non mostrano niente.

Nella prova: `https://nonesiste.invalid/` e `http://localhost:8082/` (porta chiusa) mostrano la pagina; acceso un server sulla 8082, Invio su Riprova apre il sito.

![Un nome che non esiste](foto/web-offline-nome.png)
![Dopo Riprova](foto/web-riprova.png)

La prima prova è venuta senza rete vera (il DNS cifrato non rispondeva dalla macchina virtuale), e anche le app di partenza hanno mostrato la pagina senza connessione invece di quella di WebKit.

## Il sonno e la memoria

Le finestre delle app contano come schede per il limite di mantice (`schede_attive` in `/run/mantice/favilla`): oltre il limite dorme quella usata meno di recente, mai quella davanti nella finestra usata per ultima. Un'app che dorme mostra "Questa app dorme per lasciare memoria alle altre. Clicca qui e si riapre." e si risveglia quando la sua finestra torna attiva.

Misura con siti veri (per questa misura l'immagine aveva `DNS=ricorsivo`, perché il DNS cifrato dalla macchina virtuale non rispondeva): Favilla Browser su ilpost.it e le app Mappe, Meteo e Dizionario, 2 GB di memoria. Memoria vera (PSS) di Favilla e dei processi di WebKit:

| | Favilla e WebKit | sistema, memoria usata | processi della pagina | processi di rete |
| --- | --- | --- | --- | --- |
| nessun limite | 715 MB | 809 MB | 4 | 1 |
| 2 schede sveglie | 507 MB | 556 MB | 2 | 1 |
| 2 sveglie, risvegliata Mappe | 494 MB | | 2 | 1 |

Con il limite a 2, risvegliando Mappe si è addormentata un'altra finestra: i processi della pagina restano 2. Su questa macchina mantice ha scritto `schede_attive=6`, quindi senza la variabile `FAVILLA_SCHEDE` della prova non avrebbe addormentato niente. Il confronto con un processo per app non l'ho misurato, perché quel modo non esiste più.

![Mappe risvegliata](foto/web-risvegliata.png)

## La prova

`PROVA=web` (`build/prova/misura-web`, con busybox-extras e wlrctl) serve un sito di prova con manifest e icona su `localhost:8080` e un altro sito su `127.0.0.1:8081`, dentro la macchina, senza bisogno di internet. Fa da sola, coi tasti mandati da QEMU e `wlrctl`: nuova scheda, secondo lancio, barra dell'app e Alt+A, controllo del `.desktop` e dell'icona, `--app` con l'`app_id`, il link verso l'altro sito, i due file da scaricare, le due pagine senza connessione e Riprova, la memoria con e senza limite.

## La shell: il lanciatore

Nel modo web la r apre il lanciatore al posto del menu. Sopra c'è la ricerca, con la scritta "Cerca tra le app, i file o sul web" sopra il campo (non dentro). Sotto, in una griglia da quattro: Favilla Browser, le app web in ordine di nome, File, Impostazioni e "Aggiungi un sito". In fondo Riavvia e Spegni. Il tasto Super lo apre come prima.

![Il lanciatore, stile Windows](foto/web-lanciatore-windows.png)

Scrivendo, al posto della griglia escono i risultati:

1. le app col nome che contiene il testo;
2. i file e le cartelle della casa col nome che contiene il testo. Niente indice e niente programma che gira sempre: a ogni ricerca il pannello guarda le cartelle, al massimo 5 livelli e 4000 voci, salta le cartelle nascoste e si ferma a 6 trovati. Sotto il nome c'è la cartella;
3. "Cerca sul web: testo", che apre Favilla con `cerca:testo`, cioè col motore scelto nelle Impostazioni.

Invio apre il primo. I siti visti non ci sono: Favilla non tiene una cronologia, e farne una solo per questo non mi sembrava il caso.

![lettera.odt trovato in Documenti](foto/web-cerca-file.png)
![La ricerca sul web, con mwmbl](foto/web-cerca-web.png)

"Aggiungi un sito" apre Favilla sulla nuova scheda con due righe su come si fa: `favilla:nuova?aggiungi`, che Favilla tratta come la nuova scheda normale.

![La nuova scheda da "Aggiungi un sito"](foto/web-aggiungi-sito.png)

Il lanciatore vede le app aggiunte o tolte senza ripartire: il pannello ascolta `GAppInfoMonitor` e rifà griglia, menu e barra. Nella prova ho scritto un `.desktop` di un'app "Posta" col pannello già acceso, e dopo tre secondi era nella griglia. Se GIO non ha ancora visto un'app appena aggiunta, il pannello la cerca anche direttamente in `~/.local/share/applications`.

## Le app fissate e il puntino

Nella barra ci sono le app fissate e, dopo, quelle aperte che non sono fissate. Un puntino sotto un'app dice che è aperta. All'inizio sono fissate Favilla Browser, Documenti, Mappe e File. Il clic su un'app aperta porta davanti la sua ultima finestra, se no la apre. Con lo stile Windows le app stanno nella barra in basso, con lo stile Mac nel dock. Il pannello riconosce le finestre delle app dal loro `app_id` (`resurgo-web-ID`, lo mette Favilla), e per le app web mostra la loro icona, che è un file e non un'icona del tema.

![Mappe aperta, col puntino](foto/web-barra-puntino.png)
![Stile Mac: barra in alto e dock](foto/web-lanciatore-mac.png)
![Dizionario aperto nel dock](foto/web-dock-puntino.png)

Col tasto destro su un'app, nel lanciatore o nella barra, c'è "Fissa nella barra" o "Togli dalla barra", e per le app web "Rimuovi app". Lo stesso menu si apre con Maiusc+F10 sull'app che ha il fuoco. Le app fissate stanno in `~/.config/resurgo/fissati-web`, un `app_id` per riga (`fissati` per il modo completo, dove all'inizio sono Favilla, File e Terminale come prima). Rimuovere un'app aggiunta dalla persona cancella il suo `.desktop` e la sua icona. Una di partenza si nasconde con un `.desktop` della persona con `Hidden=true`, e Favilla poi non la apre più (`favilla --app libri` esce con 1).

![Il menu dell'app Meteo](foto/web-menu-tasto-destro.png)
![Meteo fissata nella barra](foto/web-meteo-fissata.png)

Nel modo web `resurgo-aspetto` non apre più Favilla a tutto schermo: la casa è il desktop con la barra. Nel modo completo il menu è quello di prima, e ci sono anche le app web, con le loro icone.

![Il menu del modo completo, con Posta](foto/web-menu-completo.png)

Al primo avvio la scelta ora dice: "Solo internet. I siti come app, i documenti sul computer".

## I documenti restano sul computer

File (pcmanfm) c'è anche nel modo web, nel lanciatore e tra le app fissate. Per aprire i documenti c'è `/etc/xdg/mimeapps.list`, che per ogni tipo mette in fila i programmi di questo computer: per i testi LibreOffice Writer e poi AbiWord, per i fogli di calcolo LibreOffice Calc e poi Gnumeric, per le presentazioni LibreOffice Impress, per i PDF Evince, per le immagini Ristretto, per video e musica Celluloid. GIO prende il primo installato. In fondo a ogni fila c'è `resurgo-apri`, che quindi parte solo quando non c'è nessuno dei programmi prima.

`resurgo-apri FILE` (un programmino GTK in `shell/apri.c`) fa così:

- se c'è un programma per quel tipo, parte quello. Prima guarda il predefinito di `mimeapps.list`, poi gli altri;
- le immagini, senza un visore, le apre Favilla;
- per documenti, PDF, video e musica una finestrella dice "Per aprire lettera.odt ci vuole un programma che qui non c'è." e quale programma installare, col nome e i MB presi da `resurgo-programmi elenco`. Per i testi e i fogli di calcolo dipende dalla fascia di `/run/mantice/fascia`: AbiWord e Gnumeric sui computer leggeri, LibreOffice sugli altri. Per le presentazioni sempre LibreOffice;
- Installa apre Impostazioni > Programmi con `resurgo-impostazioni programmi ID`, che preme da solo Installa su quel programma (con la domanda di sempre se è un programma per computer più potenti) e mostra l'avanzamento;
- un programma, uno script o un `.desktop` non si aprono: si apre la cartella dove stanno.

Il lanciatore apre i file trovati con `resurgo-apri`. File e il pulsante Apri di Favilla passano da GIO, e quindi da `mimeapps.list`. Nessun file viene mai mandato in rete.

![Computer leggero: AbiWord e Gnumeric](foto/web-apri-abiword.png)
![Computer normale: LibreOffice](foto/web-apri-libreoffice.png)
![Installa porta qui e parte da solo](foto/web-installa-programmi.png)
![relazione.docx aperto in AbiWord](foto/web-abiword-docx.png)

Due cose che ho trovato provando:

- `g_app_info_get_all_for_type` non trovava AbiWord per i file `.odt` anche ad AbiWord installato ("Nessuna applicazione registrata" anche per `gio mime`), mentre il predefinito di `mimeapps.list` sì. Per questo `resurgo-apri` guarda prima il predefinito. Con la prima versione, a LibreOffice installato, la finestrella diceva ancora che mancava;
- AbiWord di Alpine senza `abiword-plugin-openxml` apre i `.docx` come testo illeggibile. Ora il catalogo di Programmi lo installa insieme ad AbiWord (c'è per x86, x86_64 e aarch64). La riga diceva già "Aprono anche i file di Word ed Excel".

## La prova della shell

`PROVA=lanciatore` (`build/prova/misura-lanciatore`, con wlrctl) mette in Documenti un `lettera.odt` e un `relazione.docx` veri (zip con il testo), poi fa da sola, coi tasti mandati da QEMU, `wlrctl` e `SIGUSR1` al pannello per aprire il lanciatore:

| cosa | com'è andata |
| --- | --- |
| stile Windows, modo web: Favilla non si apre da sola | sì |
| un'app Posta scritta col pannello acceso compare nella griglia | sì |
| "map" e Invio: si apre Mappe, col puntino nella barra | sì |
| "lettera" e Invio senza programmi: la finestrella Apri | sì, con AbiWord e Gnumeric (1 GB, fascia leggero) e con LibreOffice (1,5 GB, fascia normale) |
| Invio su Installa: Impostazioni su Programmi, installazione dalla rete | sì: AbiWord e Gnumeric in meno di 20 secondi, LibreOffice in meno di 11 minuti |
| "lettera" e Invio dopo: si apre in AbiWord | sì |
| `relazione.docx` aperto come da File (`gio open`) | sì, in AbiWord col plugin; in LibreOffice sulla macchina da 1,5 GB |
| "orari farmacia" e Invio: Favilla cerca con mwmbl | sì |
| Maiusc+F10 su Meteo, Fissa nella barra; poi Togli dalla barra | sì, `fissati-web` cambia e la barra anche |
| Rimuovi app su Libri (di partenza) | sì, `Hidden=true`, sparisce dalla griglia, `favilla --app libri` esce con 1 |
| stile Mac: barra in alto e dock coi puntini, Dizionario dal lanciatore | sì |
| "Aggiungi un sito" | sì, Favilla sulla nuova scheda con le due righe |
| modo completo: il menu di prima con l'app Posta | sì |

La rete nella macchina virtuale l'ho avuta con `DNS=ricorsivo`, come per la misura della memoria: il DNS cifrato non rispondeva.

Due cose del tema, viste nelle foto: Adwaita dà ai pulsanti un'ombra leggera con regole più precise del nostro `* { box-shadow: none; }`, e i pulsanti del lanciatore sembravano schede. Ora `box-shadow: none` vale anche per tutti gli stati dei pulsanti, in tutto il sistema.

## Cosa non è provato

- Lo stile Mac della barra del titolo delle app: c'è nel codice, non l'ho fotografato.
- L'immagine x86 (32 bit) e aarch64: ho compilato e provato solo x86_64.
- I siti veri come app aggiunte: il manifest l'ho provato solo col sito di prova. L'icona da un `<link rel=icon>` senza manifest e il cerchio con l'iniziale non li ho visti in una foto.
- Il pulsante Apri di Favilla con un programma installato: ho provato la stessa strada (GIO, con `gio open`) con AbiWord e LibreOffice, non il pulsante.
- Mostra nella cartella: c'è il pulsante, non l'ho premuto nella prova.
- Una scheda aperta solo per scaricare un file resta vuota ("Nuova scheda"): andrebbe chiusa da sola.
- Il clic col tasto destro del mouse: nella prova ho usato Maiusc+F10, che apre lo stesso menu. QEMU nella prova non ha un puntatore assoluto.
- Le app web aggiunte davvero da Favilla nel lanciatore: nella prova il `.desktop` l'ho scritto io, uguale a quello di Favilla.
- PDF, immagini e video: `mimeapps.list` li manda a Evince, Ristretto e Celluloid e `resurgo-apri` sa cosa proporre, ma ho provato solo `.odt` e `.docx`.
- I file trovati in una casa grande: il limite di 4000 voci tiene la ricerca veloce, ma un file oltre quel limite non si trova.
- La shell a 1024x600: le foto sono a 1280x800. Il lanciatore è largo 420 punti e alto circa 440.
