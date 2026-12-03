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

Non ha la barra degli indirizzi né le schede. La barra del titolo è di Favilla (una GtkHeaderBar): icona, nome, un lucchetto e l'origine vera della pagina, per esempio `localhost:8080` o `it.wiktionary.org`, poi Indietro, Ricarica e un menu con "Apri in Favilla Browser". L'origine la prende da WebKit, non dalla pagina, e la cambia solo quando la pagina nuova arriva davvero (`WEBKIT_LOAD_COMMITTED`), o quando l'indirizzo cambia dentro la stessa pagina (`#`, `history`). Nella prima versione la cambiava già all'inizio di un caricamento: una pagina poteva andare verso un indirizzo che non risponde mai e intanto restare a schermo sotto l'origine dell'altro sito. Così una pagina non può fingersi un altro sito. Nella prova una pagina dell'app, dopo 3 secondi, va verso `localhost:8083`, che accetta la connessione e non risponde: 6 secondi dopo si vede ancora la pagina di prima e in alto c'è ancora `localhost:8080`. Un host lungo si accorcia all'inizio, così la fine (il sito vero) si vede sempre. Il titolo della finestra è il nome dell'app, mai quello della pagina. I pulsanti delle finestre seguono lo stile: a destra con lo stile Windows, a sinistra con lo stile Mac.

![L'app Posta, aggiunta dal sito di prova](foto/web-app-finestra.png)
![La pagina nuova non arriva: in alto resta localhost:8080](foto/web-origine-caricamento.png)

Ogni finestra ha il suo `app_id` su Wayland: `favilla` per il browser, `resurgo-web-ID` per le app. GTK 3.24.52 di Alpine ha `gdk_wayland_window_set_application_id`, che Favilla chiama quando la finestra appare. Nella prova `wlrctl toplevel find app_id:resurgo-web-posta` e `app_id:resurgo-web-dizionario` trovano le finestre, e il pannello le mostra col nome dell'app.

Un link verso un altro sito, cliccato (o scelto con la tastiera) nell'app, si apre in Favilla Browser e l'app resta sulla sua pagina. Vale solo per la pagina intera, non per i riquadri dentro (un pagamento, una mappa, il riquadro di CryptPad): un link in un riquadro resta nel riquadro. WebKitGTK 2.48, quando decide se seguire un link, non dice se è della pagina o di un riquadro; lo si sa quando il caricamento comincia, che c'è solo per la pagina. Quindi Favilla lo ferma lì, e la richiesta verso l'altro sito è già partita: il browser la rifà. Per un link normale non cambia niente; un link che vale una volta sola (per esempio quello di una mail per entrare) verrebbe usato dall'app e nel browser direbbe che è scaduto. "Altro sito" vuol dire un altro dominio registrabile, con la lista dei suffissi di libsoup: `wiki.openstreetmap.org` è ancora Mappe. I rimandi senza un gesto della persona, per esempio quando un sito ti manda a entrare con un conto altrove, restano nell'app, e in alto si vede l'origine vera. Le pagine che chiedono una finestra nuova (`target=_blank`) aprono una scheda nel browser, o nell'app stessa se sono del suo sito.

Nella prova, in un'app con un riquadro di `127.0.0.1:8081`, Invio sul link "Paga" del riquadro ha aperto la pagina nel riquadro ("Pagato"), l'app è rimasta davanti e il browser no. Il link della pagina verso `127.0.0.1:8081`, nell'app Posta, si è aperto invece nel browser, come prima.

![Il link verso 127.0.0.1:8081 si è aperto in Favilla Browser](foto/web-link-fuori.png)
![Il link nel riquadro resta nel riquadro](foto/web-riquadro.png)

## Aggiungere un sito come app

Quando una pagina finisce di caricarsi, Favilla Browser chiede nella barra "Vuoi Posta come app? Si apre nella sua finestra e la trovi nella barra." con Aggiungi e No. Lo chiede una volta sola per sito: il sito finisce in `~/.config/favilla/app-chieste` appena la barra appare, quindi né No né lasciar perdere fanno tornare la domanda. Non lo chiede per i motori di ricerca, per i siti che sono già app, né quando la barra sta già chiedendo altro (una password). La barra delle domande è una per tutte le finestre: se in una finestra chiede di salvare una password o con quale nome entrare, nessun'altra domanda, da nessuna finestra, la manda via, finché la persona non risponde. Nella prima versione una proposta o un file scaricato nel browser chiudeva la domanda nell'app, e la password da salvare si perdeva. Nella prova: nell'app Accesso entro con un nome e una password, la barra chiede "Salvare la password per localhost:8080?"; poi nel browser apro `127.0.0.2:8081`, che non viene proposto come app; tornato nell'app la domanda c'è ancora. Risposto "Non ora", la pagina dopo (`127.0.0.3:8081`) viene proposta. Dal menu del browser c'è sempre "Aggiungi come app", anche per i siti già chiesti.

![La barra che propone l'app](foto/web-barra-app.png)
![La password aspetta anche dopo il browser](foto/web-password-aspetta.png)

Il nome e l'icona:

- uno script nel mondo JavaScript di Favilla (quello delle password, separato dalla pagina) legge dal documento dov'è il manifest, il titolo e l'icona PNG o JPEG più adatta (`apple-touch-icon` o `icon`);
- se c'è un manifest, Favilla lo scarica: solo https o la stessa origine della pagina, al massimo 64 KB, senza cookie e senza seguire i rimandi (un rimando potrebbe portare a un indirizzo della rete di casa). Lo legge come JSON con JavaScriptCore, niente eval. Prende `short_name` (o `name`), `start_url` solo se ha la stessa origine della pagina, e l'icona PNG o JPEG per tutti gli usi più vicina a 128 punti;
- l'icona si scarica con le stesse regole, al massimo 1 MB. Prima di decodificarla Favilla legge le dimensioni dall'intestazione del PNG o del JPEG e la scarta se è sotto 48 o sopra 2048 punti: niente immagini enormi in memoria. La decodifica la fa gdk-pixbuf, nel processo di Favilla. Il gdk-pixbuf di Alpine 3.24 è compilato con glycin (dipende da `libglycin-2`), che decodifica in un processo a parte, ma non ho controllato se nell'immagine di Resurgo i PNG passano davvero da lì: non lo conto come una protezione. Si salva in PNG a 128 punti;
- senza manifest valgono il titolo della pagina e la sua icona; senza icona, un cerchio colorato con l'iniziale, come le app di partenza.

Nella prova, dal sito di prova con manifest: nome "Posta" (lo `short_name`), indirizzo `http://localhost:8080/posta.html` (lo `start_url`), icona PNG di 1616 byte presa dal manifest. Poi la barra dice "Fatto: Posta è tra le app." con Apri.

Per togliere un'app basta cancellare il suo `.desktop` (o, per una di partenza, nasconderla): lo fa il lanciatore col tasto destro, più sotto.

## La nuova scheda

`nuova.html` non ha più i siti scritti dentro. Favilla la serve come `favilla:nuova` e ci mette le app dai file `.desktop`, in ordine di nome, con le icone dentro la pagina. Un clic su un'app apre la sua finestra: `favilla:app/ID` vale solo dalla nuova scheda, come già `cerca:`. Lo schema `favilla:` è registrato come locale, quindi le pagine dei siti non lo possono caricare.

![La nuova scheda con le app di partenza](foto/web-nuova-scheda.png)

## I preferiti

Favilla non ha un gestore dei preferiti, ha una lista. Sta in `~/.local/share/favilla/preferiti`, una riga per preferito con gruppo, titolo e indirizzo separati da un tab. Dal menu della barra degli indirizzi, "Aggiungi ai preferiti" mette in fondo la pagina davanti, col suo titolo e senza gruppo. Se l'indirizzo c'era già, la riga vecchia sparisce: niente doppioni. La nuova scheda li mostra sotto le app, solo se ce ne sono: prima quelli aggiunti da Favilla, poi quelli presi da Windows chiusi sotto "Da Chrome", "Da Firefox" e così via. Ogni riga ha "Togli", che apre `favilla:togli?gruppo%09indirizzo`: vale solo dalla nuova scheda, come `cerca:`. Toglie solo la riga di quel gruppo, perché lo stesso sito può stare sotto "Da Chrome" e "Da Firefox". Favilla riscrive il file e la pagina toglie la riga senza ricaricarsi, così i gruppi aperti restano aperti. Nella pagina vanno solo gli indirizzi http e https, con titolo e indirizzo passati per l'escape: il file lo scrive anche l'installatore con dati presi da Windows, e la nuova scheda può aprire le app e cercare.

Quelli di Windows li prende l'installatore, insieme ai documenti (vedi [installazione-progetto.md](installazione-progetto.md)).

Provato il 03/12/2026: le funzioni dei preferiti di `favilla.c` compilate da sole con GLib in un container alpine arm64, su un file con righe senza titolo, con `&`, `<` e virgolette, un `javascript:` e una riga rotta. La pagina esce come deve, il `javascript:` non si vede, aggiungere un indirizzo che c'era lo sposta tra quelli di Favilla. Favilla intera è compilata per aarch64 (pacchetto r16). Non provato: la voce del menu, il clic su Togli e l'aspetto della nuova scheda con i preferiti, cioè Favilla vera dentro Resurgo.

## I file scaricati

Prima Favilla ignorava tutto quello che WebKit non sa mostrare. Ora lo scarica nella cartella degli scaricamenti di xdg (`user-dirs.dirs`): in italiano è `~/Scaricati`, e se non c'è `~/Download`. Il nome suggerito si ripulisce (niente cartelle, caratteri di controllo, punti all'inizio) e si taglia a 200 byte, tra un carattere e l'altro, così anche in greco o in cinese col " (2)" resta sotto i 255 byte di un nome di file. Non si sovrascrive mai: un secondo `lettera.odt` diventa `lettera (2).odt`. Durante lo scaricamento la barra dice "Sto scaricando ...", alla fine "Scaricato: ..." con Apri, Mostra nella cartella e Chiudi.

Una pagina non può riempire il disco da sola. Si scarica solo dalla scheda davanti, nella finestra in uso: una scheda dietro o un'app in un'altra finestra non scaricano niente. Ogni pagina scarica al massimo 5 file; dal sesto la barra dice "Questa pagina vuole scaricare altri file: li ho fermati." Ogni 16 MB Favilla guarda lo spazio libero, e sotto i 300 MB ferma lo scaricamento, cancella il pezzo e lo dice. Il limite di 5 vale anche per chi clicca davvero 6 file nella stessa pagina: basta ricaricarla.

Nella prova una pagina scarica da sola 7 file, uno ogni 0,8 secondi: in Scaricati ne arrivano 5 e la barra lo dice. La stessa pagina, aperta nel browser e poi lasciata dietro l'app Posta, prova a scaricarne altri 7: non ne arriva nessuno. Il controllo dello spazio libero non l'ho provato con un disco pieno davvero.

![Dal sesto file, fermati](foto/web-troppi-file.png)

Apri c'è solo per documenti, immagini, audio, video, PDF e testo, e solo se il tipo dal nome e quello dal contenuto sono tutti e due di questi. Un programma, uno script o un `.desktop` non hanno Apri, e i file scaricati non sono mai eseguibili. Apri usa il programma predefinito per quel tipo; se non c'è, le immagini si aprono in Favilla e per il resto la barra lo dice. In Favilla solo PNG, JPEG, GIF, WebP e BMP, dal nome e dal contenuto: un SVG è una pagina con i suoi script, e aperto da `file://` girerebbe come una pagina di questo computer. Lo stesso in `resurgo-apri`. Niente va mai caricato in rete da solo. Con `mimeapps.list` della shell, per documenti, PDF, immagini e video il predefinito c'è sempre: se manca il programma vero, parte `resurgo-apri`, che dice quale installare (più sotto). Il messaggio nella barra resta per i tipi che `mimeapps.list` non conosce, come il testo semplice.

![lettera.odt scaricato](foto/web-scaricato-documento.png)
![Nessun programma per aprirlo](foto/web-apri-senza-programma.png)

Nella prova: `lettera.odt` scaricato con Apri; Apri senza un programma per i documenti installato mostra "Su questo computer non c'è un programma per aprire questo file. Lo trovi nella cartella Scaricati."; `programma.bin` (uno script) scaricato senza Apri. Tutti e due con i permessi `-rw-r--r--`.

## Senza connessione

Quando una pagina non si carica (rete assente, nome che non esiste, porta chiusa), al posto della pagina d'errore di WebKit Favilla mostra una pagina sua: "Non c'è connessione", "Non riesco a raggiungere sito. Controlla la rete e riprova." e Riprova. Riprova è un link all'indirizzo che non si è caricato, già col fuoco. Con `location.reload()` WebKit ricaricava una pagina vuota, l'ho visto nella prima prova. Le interruzioni volute (un file che diventa uno scaricamento, una navigazione fermata da Favilla) non mostrano niente.

Un certificato non valido non è la rete che manca. Prima finiva anche lui in "Non c'è connessione", e su una rete d'albergo, o con qualcuno in mezzo, la persona non poteva capire che c'era un problema di sicurezza. Ora la pagina si intitola "Collegamento non sicuro": "Il certificato di sito non è valido: questa rete potrebbe non portarti davvero a quel sito. Succede con le reti di bar e alberghi che chiedono di entrare prima, o se qualcuno si mette in mezzo." Con Riprova, e senza un modo per andare avanti lo stesso. Provato con `https://expired.badssl.com/`.

![Un certificato scaduto](foto/web-certificato.png)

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

## I video

In Favilla il video dentro la pagina è spento (`--con-media` lo accende): con WebKit e GStreamer certe pagine cadevano, e sui computer vecchi costa troppo. Sulle pagine di video la barra dice "Qui c'è un video. In Favilla i video sono spenti, perché pesano: lo puoi guardare in una finestra a parte, più leggera." con **Guarda il video** e **No**. Il video si apre in mpv, che lo chiede a yt-dlp.

Quali pagine:

- dall'indirizzo: YouTube (`watch?v=`, `shorts/`, `live/`, `youtu.be/`, anche `m.youtube.com`), PeerTube su qualunque sito (`/w/ID` e `/videos/watch/ID`, con l'id lungo almeno 20 caratteri: così `/w/index.php` di Wikipedia non conta), Dailymotion (`/video/ID`). YouTube cambia video senza caricare una pagina nuova: la barra segue l'indirizzo, e quella del video di prima va via;
- sulle altre pagine, a caricamento finito, il primo `<video>` che ha il file vero (`src` o `<source src>` in http o https): mpv apre quel file;
- non i video nei riquadri (YouTube dentro un giornale) e non i lettori che danno il video a pezzi (`blob:`): senza media WebKit non li fa partire, e il file non c'è. Vimeo no: oggi yt-dlp lo apre solo con un conto.

La barra lo chiede una volta per pagina: dopo **No** torna solo se la ricarichi. Se la barra sta già chiedendo altro (una password, un file scaricato) aspetta. Quando propone il video, la domanda sull'app aspetta un'altra volta.

mpv parte con `/usr/share/favilla/mpv.conf` (nel pacchetto di Favilla, con `--include`): decodifica con la scheda video quando è sicura (`hwdec=auto-safe`, con VA-API), `profile=fast`, la finestra subito (yt-dlp ci mette qualche secondo), i comandi sempre visibili in basso, la finestra che resta aperta a fine video, al massimo 32 MB di video in memoria invece di 150, audio e sottotitoli in italiano quando ci sono (e solo quelli: scaricarli tutti rallentava la partenza su PeerTube). mpv non ha traduzioni: i comandi sono icone. L'altezza massima la sceglie Favilla dalla fascia di mantice in `/run/mantice/fascia`: 480 righe sui computer leggeri, 720 sui normali, 1080 sui completi, e H.264 prima di VP9 e AV1, che le schede video di quegli anni non decodificano. Se mpv esce con un errore (yt-dlp non trova il video, manca la rete) la barra lo dice.

La scheda video decodifica solo sui PC Intel: sugli x86 il programma Video dai siti porta anche `libva-intel-driver` (il driver i965, dalle GMA X4500 agli Skylake, circa 8 MB secondo `apk info -s`), con una riga del catalogo a parte per x86 e x86_64. Sulle Radeon e sulle NVIDIA (nouveau) mpv decodifica col processore: il nostro mesa è compilato senza `gallium-va` e senza codec video, quindi `mesa-va-gallium` non c'è. Lo stesso sugli aarch64. Sulle GMA più vecchie (945, 965) il driver non decodifica H.264 e mpv torna al processore da solo.

mpv e yt-dlp non sono nell'immagine: con Python sono circa 128 MB (`apk add --simulate` su un Alpine con WebKit e labwc: aarch64 da 540 a 668 MB, x86_64 da 570 a 697). Sono il programma **Video dai siti** del catalogo (`video`, per tutte e tre le architetture, anche sui computer leggeri). Se mancano, Guarda il video dice "Per guardare i video serve il programma Video dai siti, da scaricare." con **Installa**, che apre Impostazioni, Programmi e lo installa (`resurgo-impostazioni programmi video`); poi la barra resta, e Guarda il video funziona appena ha finito. Il pacchetto `yt-dlp` di Alpine si porta dietro ffmpeg e, a 64 bit, Deno (circa 95 MB) per il JavaScript che YouTube chiede: il catalogo prende `yt-dlp-core`, `yt-dlp-ejs` e `yt-dlp-ejs-rt-quickjs`, e mpv.conf dice a yt-dlp di usare QuickJS (`js-runtimes=quickjs`), che è 2 MB.

Provato: in un container Alpine 3.24 aarch64 con i pacchetti del catalogo e il nostro mpv.conf (`--vo=null --ao=null`), YouTube (`watch?v=` e `youtu.be`) con QuickJS e PeerTube (framatube.org) partono, con l'altezza giusta (480 e 720) e H.264; un video YouTube che non c'è fa uscire mpv con 2. Vimeo chiede il conto. Il riconoscimento degli indirizzi con una prova a parte (17 indirizzi, sì e no). I pacchetti ci sono per x86, x86_64 e aarch64. Favilla compila (aarch64).

Non provato: la barra e mpv dentro Resurgo, nella macchina virtuale o su un PC vero (la finestra di mpv su labwc, la decodifica con la scheda video, quanto regge un PC leggero a 480 righe); l'installazione dalle Impostazioni con `resurgo-programmi installa video` su un sistema installato; il `<video>` col file vero; YouTube che cambia video senza ricaricare.

## La prova

`PROVA=web` (`build/prova/misura-web`, con busybox-extras e wlrctl) serve un sito di prova con manifest e icona su `localhost:8080` e un altro sito su `127.0.0.1:8081`, dentro la macchina, senza bisogno di internet. Fa da sola, coi tasti mandati da QEMU e `wlrctl`: nuova scheda, secondo lancio, barra dell'app e Alt+A, controllo del `.desktop` e dell'icona, `--app` con l'`app_id`, il link verso l'altro sito, l'origine mentre una pagina non arriva, il link in un riquadro, la password che aspetta, i due file da scaricare e i troppi file, il certificato scaduto, le due pagine senza connessione e Riprova, la memoria con e senza limite.

## La shell: il lanciatore

Nel modo web la r apre il lanciatore al posto del menu. Sopra c'è la ricerca, con la scritta "Cerca tra le app, i file o sul web" sopra il campo (non dentro). Sotto, in una griglia da quattro: Favilla Browser, le app web in ordine di nome, File, Impostazioni e "Aggiungi un sito". In fondo Riavvia e Spegni. Il tasto Super lo apre come prima.

![Il lanciatore, stile Windows](foto/web-lanciatore-windows.png)

Scrivendo, al posto della griglia escono i risultati:

1. le app col nome che contiene il testo;
2. i file e le cartelle della casa col nome che contiene il testo. Niente programma che gira sempre: quando si apre il lanciatore, un thread del pannello legge le cartelle (al massimo 5 livelli e 4000 voci, senza le cartelle nascoste) e la ricerca guarda solo quell'elenco, in memoria, fino a 6 trovati. Nella prima versione le cartelle si leggevano a ogni lettera scritta, nel thread della barra: su un disco vecchio e lento la barra si sarebbe fermata. Con l'elenco nel thread ho rifatto `PROVA=lanciatore`: "lettera" trova ancora `lettera.odt` in Documenti e Invio apre la finestrella. Sotto il nome c'è la cartella;
3. "Cerca sul web: testo", che apre Favilla con `cerca:testo`, cioè col motore scelto nelle Impostazioni.

Invio apre il primo. I siti visti, che c'erano nei bozzetti, non ci sono: Favilla non tiene una cronologia, e farne una solo per questo non mi sembrava il caso. Per questo la scritta è "Cerca tra le app, i file o sul web" e non "... i siti visti ...".

![lettera.odt trovato in Documenti](foto/web-cerca-file.png)
![La ricerca sul web, con mwmbl](foto/web-cerca-web.png)

"Aggiungi un sito" apre Favilla sulla nuova scheda con due righe su come si fa: `favilla:nuova?aggiungi`, che Favilla tratta come la nuova scheda normale.

![La nuova scheda da "Aggiungi un sito"](foto/web-aggiungi-sito.png)

Il lanciatore vede le app aggiunte o tolte senza ripartire: il pannello ascolta `GAppInfoMonitor` e rifà griglia, menu e barra. Nella prova ho scritto un `.desktop` di un'app "Posta" col pannello già acceso, e dopo tre secondi era nella griglia. Se GIO non ha ancora visto un'app appena aggiunta, il pannello la cerca anche direttamente in `~/.local/share/applications`.

## Le app fissate e il puntino

Nella barra ci sono le app fissate e, dopo, quelle aperte che non sono fissate. Un puntino sotto un'app dice che è aperta. All'inizio sono fissate Favilla Browser, Documenti, Mappe e File. Il clic su un'app aperta porta davanti la sua ultima finestra, se no la apre. Con lo stile Windows le app stanno nella barra in basso, con lo stile Mac nel dock. Il pannello riconosce le finestre delle app dal loro `app_id` (`resurgo-web-ID`, lo mette Favilla), e per le app web mostra la loro icona, che è un file e non un'icona del tema. La barra si rifà a ogni cambio di finestra o di titolo, quindi le icone lette dai file restano in memoria, già alla misura giusta, e si rileggono solo quando le app cambiano.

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
- le immagini PNG, JPEG, GIF, WebP e BMP, senza un visore, le apre Favilla. Gli SVG no;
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
- I siti visti nella ricerca del lanciatore, che c'erano nei bozzetti: non ci sono (più su, perché).
- La cartella degli scaricamenti è `~/Scaricati` e non `~/Download` come nei bozzetti: è quella di xdg in italiano.
- Lo spazio libero sotto i 300 MB durante uno scaricamento, i nomi lunghi in greco o in cinese: c'è nel codice, non l'ho provato.
- Le icone delle app decodificate davvero in un processo a parte (glycin): non controllato.
- Il lanciatore che legge le cartelle in un thread: provato con la prova della shell in QEMU, non su un disco meccanico vero con tanti file.
- I file trovati in una casa grande: il limite di 4000 voci tiene la ricerca veloce, ma un file oltre quel limite non si trova.
- La shell a 1024x600: le foto sono a 1280x800. Il lanciatore è largo 420 punti e alto circa 440.

## Il DNS

Il DNS di base è cifrato: unbound chiede a Quad9 con DNS su TLS (porta 853). Certe reti lo chiudono. Il 2/12/2026 sulla rete dove provavo dal Mac la porta 853 si apriva ma la connessione cifrata veniva interrotta, e fuori passava solo il DNS della rete (172.25.1.1): nella macchina virtuale nessun sito si apriva, Mappe mostrava "Non c'è connessione".

Adesso c'è `resurgo-dns` (`build/sistema/resurgo-dns`, servizio `resurgo-dns`). Prova il cifrato da parte, con `unbound-host` e `/etc/unbound/prova-cifrato.conf`, senza toccare unbound. Se due prove di fila non vanno, unbound passa al DNS che dà la rete, con `unbound-control`, in chiaro come su ogni altro sistema. I DNS della rete li mettono da parte udhcpc (cavo, `RESOLV_CONF=/run/dns-rete`) e iwd (Wi-Fi, attraverso `/sbin/resolvconf`); `resolv.conf` resta `127.0.0.1`. Col DNS della rete, ogni 30 secondi guarda se la rete è cambiata e ogni 5 minuti riprova il cifrato. In Impostazioni, Privacy, la riga DNS dice quale si usa (`/run/resurgo-dns`). Con `DNS=ricorsivo` il servizio non fa niente.

Il DNS su HTTPS di Quad9 su quella rete passava, ma unbound non lo sa usare: per averlo servirebbe un altro programma.

Provato:

- in un container Alpine sulla rete che chiudeva il cifrato: passa al DNS della rete entro 5 secondi e i nomi si risolvono;
- nella macchina virtuale del Mac con `PROVA=dns` (`build/prova/dns.start`), su una rete dove il cifrato passa. A 20 s la prova chiude le rotte verso Quad9: a 48 s usa il DNS della rete (192.168.64.1) e i nomi si risolvono. A 123 s le riapre: a 364 s è di nuovo cifrato.

Non provato: il Wi-Fi vero (il passaggio da iwd a `/sbin/resolvconf`), e il cambio di rete mentre si usa il DNS della rete.
