# Modalità web: i siti come app, dentro Favilla

02/12/2026. Questa è la parte di Favilla della modalità "Solo internet": le app web, Favilla Browser che propone di aggiungerle, i file scaricati e la pagina senza connessione. Il menu con la ricerca, la barra con le app fissate e la pagina File stanno nella shell e non sono qui. Tutto è provato in QEMU x86_64, 2 GB di memoria, con `PROVA=web`.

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

Per togliere un'app basta cancellare il suo `.desktop` (o, per una di partenza, nasconderla): lo farà il menu della shell col tasto destro.

## La nuova scheda

`nuova.html` non ha più i siti scritti dentro. Favilla la serve come `favilla:nuova` e ci mette le app dai file `.desktop`, in ordine di nome, con le icone dentro la pagina. Un clic su un'app apre la sua finestra: `favilla:app/ID` vale solo dalla nuova scheda, come già `cerca:`. Lo schema `favilla:` è registrato come locale, quindi le pagine dei siti non lo possono caricare.

![La nuova scheda con le app di partenza](foto/web-nuova-scheda.png)

## I file scaricati

Prima Favilla ignorava tutto quello che WebKit non sa mostrare. Ora lo scarica nella cartella Scaricati (quella di `user-dirs.dirs`, `~/Download` se non c'è), col nome suggerito ripulito (niente cartelle, caratteri di controllo, punti all'inizio) e senza mai sovrascrivere: un secondo `lettera.odt` diventa `lettera (2).odt`. Durante lo scaricamento la barra dice "Sto scaricando ...", alla fine "Scaricato: ..." con Apri, Mostra nella cartella e Chiudi.

Apri c'è solo per documenti, immagini, audio, video, PDF e testo, e solo se il tipo dal nome e quello dal contenuto sono tutti e due di questi. Un programma, uno script o un `.desktop` non hanno Apri, e i file scaricati non sono mai eseguibili. Apri usa il programma predefinito per quel tipo; se non c'è, le immagini si aprono in Favilla e per il resto la barra lo dice. Niente va mai caricato in rete da solo.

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

## Cosa non è provato

- Lo stile Mac della barra del titolo delle app: c'è nel codice, non l'ho fotografato.
- L'immagine x86 (32 bit) e aarch64: ho compilato e provato solo x86_64.
- I siti veri come app aggiunte: il manifest l'ho provato solo col sito di prova. L'icona da un `<link rel=icon>` senza manifest e il cerchio con l'iniziale non li ho visti in una foto.
- Apri con un programma installato (AbiWord, LibreOffice, un visore di immagini): nella prova non ce n'era nessuno.
- Mostra nella cartella: c'è il pulsante, non l'ho premuto nella prova.
- Una scheda aperta solo per scaricare un file resta vuota ("Nuova scheda"): andrebbe chiusa da sola.
- Il pannello trova il `.desktop` di un'app appena aggiunta solo se la sua cache di GIO si è già aggiornata, e per le icone che sono file (non nomi del tema) mostra quella generica: è lavoro della shell.
