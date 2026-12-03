# Programmi in più, motore di ricerca, adattarsi al computer

30/11/2026. Verifiche fatte prima di scrivere codice: pacchetti veri di Alpine 3.24 per x86, x86_64 e aarch64, Flathub, prove dal server con `curl` e in un browser, sorgenti di WebKitGTK e del nostro codice. Quello che non ho misurato lo scrivo.

## Tutto open source? Legami con Google?

Il codice di Resurgo è GPL-3.0. Dei 372 pacchetti dell'immagine x86_64 quasi tutti hanno licenze libere (MIT, GPL, LGPL, BSD, Apache, MPL, OFL). Le eccezioni sono queste:

- il firmware: 13 pacchetti `linux-firmware-*`, liberi da ridistribuire ma non liberi. Senza, il Wi-Fi Intel, Realtek e Broadcom dei portatili vecchi non va. Debian fa lo stesso dalla versione 12. Si può fare un'immagine "libera" senza firmware, come opzione;
- `linux-firmware-radeon` si porta dietro `linux-firmware-amdgpu`, che nell'immagine non serve a niente perché il modulo amdgpu lo tolgo. Va tolto;
- i codec coperti da brevetti (x265, openh264, fdk-aac, svtav1) li cancello già, ma restano nel registro di apk.

Il sistema da solo non si collega a nessuno, se non al DNS cifrato di Quad9 (fondazione svizzera senza scopo di lucro). Niente telemetria, niente controllo della connessione, niente server di aggiornamento. WebKitGTK e GStreamer non chiamano Google: niente Safe Browsing, niente STUN di Google, la geolocalizzazione è spenta.

I legami erano altrove:

- il motore di ricerca predefinito è DuckDuckGo, che non è open source e prende i risultati da Bing (Microsoft);
- la nuova scheda e l'app per iPhone avevano Gmail, YouTube, Documenti Google e WhatsApp. Ora ci sono Wikipedia, OpenStreetMap, CryptPad (documenti cifrati, open source, francese), Liber Liber, Wikizionario e Meteo;
- il codice sta su GitHub (Microsoft) e il sito su Cloudflare Pages. L'alternativa libera è Codeberg (Forgejo, associazione tedesca senza scopo di lucro), sia per il codice sia per il sito. Non ho spostato niente;
- le liste di blocco della pubblicità si scaricano, quando costruisco, da easylist.to (dietro Cloudflare) e da Akamai. Si possono tenere nel nostro repository.

## Il motore di ricerca

Ho cercato "orari farmacia milano" e "ricetta carbonara" con tutti quelli open source.

| motore | open source | com'è andata |
| --- | --- | --- |
| Stract | sì | chiuso: progetto archiviato a marzo 2025, la ricerca dà 404 |
| YaCy | sì | 0 risultati in italiano, 12 secondi |
| Mwmbl | sì, senza scopo di lucro, indice suo | veloce (0,1 s), ma per la farmacia a Milano dà farmacie di altri paesi |
| Marginalia | sì | fatto per i siti piccoli e personali: per la carbonara dà StackExchange |
| SearXNG, istanze pubbliche | sì | delle 12 più affidabili nessuna risponde in modo stabile: captcha, blocchi, una ha dato risultati di un'altra ricerca. E molte usano Google o Bing dietro |
| SearXNG nostro | sì | provato sul server: risultati buoni, 0,5 s. Ma senza Google e Bing oggi le fonti libere sono rotte o scarse (Brave restituisce indirizzi rotti, Mojeek ha un captcha, Qwant blocca i server) |
| DuckDuckGo (com'è ora) | no, usa Bing | il migliore in italiano e il più affidabile |

Quindi oggi un motore open source che vada bene per chi cerca la farmacia sotto casa non c'è. SearXNG è il programma giusto, ma deve girare da qualche parte:

1. un server di Resurgo: serve un computer acceso sempre e qualcuno che lo segua. I motori da cui prende i risultati bloccano spesso i server;
2. su ogni PC, solo su quelli con più memoria: 146 MB su disco e circa 100 MB di RAM, più Python, che oggi non c'è. Le ricerche partono dalla connessione di casa e questo aiuta;
3. un motore open source con risultati scarsi (Mwmbl), lasciando DuckDuckGo tra le scelte;
4. DuckDuckGo come ora, scritto chiaramente nelle impostazioni, con la scelta di cambiarlo.

In ogni caso conviene che il motore si scelga dalle Impostazioni, e che stia in un posto solo invece che in tre (Favilla, nuova scheda, app per iPhone).

## Installare programmi in più

Il sistema è in sola lettura e si aggiorna tutto in una volta (A/B). Un `apk add` sul sistema acceso non si può fare. Le strade:

- pacchetti apk in uno strato scrivibile sopra il sistema: al primo aggiornamento le librerie vecchie nascondono quelle nuove e i programmi si rompono. Scartata;
- AppImage: vogliono glibc, Resurgo usa musl. Scartata;
- immagini aggiuntive, una per programma o gruppo, costruite insieme a ogni versione di Resurgo con gli stessi pacchetti di Alpine, firmate come il sistema, scaricate in `/var` e montate sopra il sistema all'avvio. A ogni aggiornamento arrivano anche quelle nuove. È l'unica strada per i PC a 32 bit e la più leggera, perché usano GTK, mesa e le librerie che ci sono già. Non hanno una gabbia (sandbox): un programma ha i permessi dell'utente, come su Windows;
- Flatpak da Flathub, solo con le app libere (`--subset=floss`: 3.083 app, niente Spotify, Zoom, Discord). Catalogo enorme, gabbia, aggiornamenti per conto suo. Flatpak pesa poco (circa 14-37 MB), ma la prima app si porta dietro un runtime: per KeePassXC ho misurato 717 MB scaricati e 2,5 GB su disco. Solo 64 bit: Flathub non ha niente per x86 a 32 bit.

La proposta: le immagini aggiuntive per tutti, Flatpak in più solo sui PC a 64 bit con almeno 4 GB di RAM e 20 GB liberi.

Due cose che oggi mancano e servono comunque: un posto da cui scaricare (oggi gli aggiornamenti si prendono solo da una cartella), e la prova che sul sistema installato, non solo su quello partito dalla chiavetta, le immagini aggiuntive si possono montare sopra.

## Quali programmi

Il gestore di password è KeePassXC: GPL, funziona senza account e senza internet, certificato CSPN dall'ANSSI francese nel 2025, c'è per tutte e tre le architetture (circa 100 MB in più). Due limiti:

- su labwc l'inserimento automatico delle password non va: il portale di Wayland che servirebbe non c'è;
- WebKit chiede già un portachiavi al sistema (oggi lo fa gnome-keyring). KeePassXC sa fare da portachiavi, quindi Favilla può salvare e riempire le password direttamente nel file di KeePassXC. Per farlo devo scrivere il riempimento in Favilla. Così è comodo come in Chrome, e le password stanno in un file cifrato che è tuo.

Bitwarden su Flathub è segnato come proprietario. Proton Pass vuole un account.

Per i documenti LibreOffice è la scelta, 586 MB in più, c'è anche a 32 bit. Sui PC deboli AbiWord e Gnumeric (80 MB in tutto). OnlyOffice, che apre meglio i file di Word, solo da Flathub sui PC buoni.

Quanto ai programmi nuovi: Anytype non è open source (licenza "source available"), AFFiNE ha il server con licenza commerciale, AppFlowy è serio ma pesa 459 MB ed è solo per x86_64, Papra è giovane e solo da server. Nessun programma "nuovo", fatto con l'AI o no, è maturo e controllato abbastanza per i documenti di qualcuno o per le sue password. Li si può proporre in "Altre app", non come scelta predefinita.

Per l'archivio di documenti scansionati: Paperless-ngx è il migliore, ma è un servizio da server. Su un PC buono si può pensare a Simple Scan più OCRmyPDF (rende cercabili i PDF scansionati, solo 64 bit).

Per i browser più potenti: LibreWolf (Firefox senza Google, senza telemetria) a 64 bit; Firefox ESR a 32 bit, con le impostazioni che tolgono Google come ricerca, Safe Browsing e geolocalizzazione. Il Chromium di Alpine ha dentro le chiavi delle API di Google: no. Ungoogled-chromium c'è solo su Flathub.

Per i video dei siti: mpv con yt-dlp (programma Video dai siti, circa 130 MB con Python), che Favilla propone sulle pagine di video, vedi [modalita-web.md](modalita-web.md).

## Come l'acqua

Sì, ha senso, e la maggior parte c'è già: Mantice legge RAM, processori, tipo di disco e grafica, e ha già tre fasce di memoria. Basta che scriva la fascia in un file, e che la shell la usi.

| | leggero | normale | completo |
| --- | --- | --- | --- |
| quando | fino a 1,2 GB di RAM, o un solo processore, o meno di 1,5 GB liberi | il resto, e tutti i PC a 32 bit | più di 2,5 GB, 64 bit, almeno 2 processori, almeno 4 GB liberi |
| browser | Favilla, 2 schede sveglie | Favilla, 6 schede | Favilla, e se vuoi LibreWolf |
| documenti | AbiWord e Gnumeric | LibreOffice | LibreOffice, OnlyOffice con Flatpak (da 4 GB di RAM e 20 GB liberi) |
| password | KeePassXC | KeePassXC | KeePassXC |

Al primo avvio una sola domanda: "Questo computer va bene per: Leggero, Normale, Completo", con quella giusta già scelta e sotto cosa verrà installato e quanto spazio prende. Si può scegliere più in alto, con un avviso. Se il computer cambia (più RAM, disco nuovo) Resurgo lo dice e propone, ma non disinstalla mai niente da solo.

Una cosa da misurare prima di fissare le soglie: Firefox ESR, sul server, con una pagina usa circa 850 MB contro i 180-460 di Favilla. Su un PC da 2 GB va misurato nell'immagine di prova, come ho fatto per Favilla nella tappa 3.

## Ordine di lavoro proposto

1. motore di ricerca scelto, in un posto solo, cambiabile dalle Impostazioni;
2. via il firmware amdgpu inutile;
3. la fascia scritta da Mantice e la domanda al primo avvio;
4. le immagini aggiuntive (montaggio sul sistema installato, firma, costruzione con ogni versione) con KeePassXC, LibreOffice, AbiWord e Gnumeric, LibreWolf o Firefox ESR;
5. un posto da cui scaricarle, e la pagina "Programmi" nelle Impostazioni;
6. Favilla che salva e riempie le password in KeePassXC;
7. Flatpak sui PC completi.

## Fatto

01/12/2026, passi 2 e 3. Provato su x86_64 in QEMU sul server; x86 e aarch64 non li ho costruiti.

**Firmware amdgpu.** `linux-firmware-radeon` di Alpine dipende da `linux-firmware-amdgpu` (27 MB), e 48 file di radeon sono collegamenti dentro `amdgpu/`. Tolta la cartella così com'era, la pulizia dei collegamenti rotti si sarebbe portata via anche quei 48 file, senza dire niente. Ora `costruisci.sh` li copia come file veri e poi toglie `amdgpu/`. Il pacchetto resta nel registro di apk, senza file, perché radeon lo chiede come dipendenza.

- sistema da 409 a 384 MB (428.097.536 e 402.259.968 byte, stessa immagine di prova costruita con e senza), l'aggiornamento da 353 a 328 MB;
- nell'immagine: 196 file e 51 collegamenti in `radeon/`, prima 148 e 99, nessun collegamento rotto in `/lib/firmware`;
- i 232 firmware che chiede il modulo `radeon` (`modinfo -F firmware`) ci sono tutti, controllato in un container con lo stesso kernel. Una scheda Radeon vera non l'ho provata.

**Codec nel registro di apk.** Li lascio. x265, openh264, fdk-aac e svt-av1 li chiede `gst-plugins-bad` (che serve a WebKit) come librerie. Toglierli dal registro vuol dire scrivere a mano nel database di apk e lasciarlo incoerente: un `apk fix` li rimetterebbe. I file restano cancellati come prima.

**Fascia del computer.** Mantice, all'avvio, scrive `/run/mantice/fascia`:

```
fascia=normale
bit=64
livello_x86=1
nuclei=2
ram_mb=3919
var_libero_mb=5637
disco_meccanico=si
```

Le regole sono quelle della tabella sopra: leggero fino a 1200 MB, con un solo processore o con meno di 1500 MB liberi in `/var`; completo sopra 2500 MB, a 64 bit, con almeno 2 processori, 4000 MB liberi e, sui PC, un processore x86-64-v2 (SSE4.2 e POPCNT, dal 2009 circa); il resto è normale. `livello_x86` (1, 2 o 3) viene dai flag del processore, fuori da x86 è vuoto. `disco_meccanico` è sì se c'è almeno un disco meccanico, non per forza quello dei dati.

Mantice parte prima che Resurgo allarghi i dati a tutto il disco, quindi al primo avvio vedrebbe `/var` piccolo. Dopo l'allargamento `resurgo-spazio` chiama `mantice fascia`, che riscrive solo quel file.

Nelle Impostazioni, in "Questo computer", c'è una riga: "Questo computer è adatto ai programmi leggeri" (o normali, o completi). La domanda al primo avvio non l'ho messa: le domande al primo avvio devono restare poche. La fascia la userà la pagina dei programmi.

![Questo computer](foto/fascia-impostazioni-computer.png)

Prove in QEMU (`PROVA=fascia`, script `build/prova/misura-fascia`; `prova-qemu.sh` ora accetta `NUCLEI`, `DISCO_GB` e `MODELLO_CPU`):

| RAM | processori | disco | processore di QEMU | fascia |
| --- | --- | --- | --- | --- |
| 1 GB | 2 | 4 GB (1770 MB liberi) | qemu64 (v1) | leggero |
| 4 GB | 2 | 4 GB (1770 MB liberi) | qemu64 (v1) | normale |
| 4 GB | 2 | 8 GB (5637 MB liberi) | qemu64 (v1) | normale |
| 4 GB | 1 | 8 GB | qemu64 (v1) | leggero |
| 4 GB | 2 | 8 GB | Nehalem (v2) | completo |
| 4 GB | 2 | 8 GB | Haswell (v3) | completo |

In tutte `var_libero_mb` è uguale a quello che dice `df` dopo l'allargamento. Le regole hanno anche una prova automatica (`cargo test`, `fasce_dei_programmi`), con i livelli x86 di un Core 2, un Nehalem e un Haswell.

Non provato: un sistema a 32 bit (la regola c'è e la prova automatica la copre, ma l'immagine x86 non l'ho costruita), aarch64, un PC vero, una scheda Radeon vera, l'avvio dal vivo (lì `/var` sta in memoria e lo spazio libero dipende dalla RAM).

## Fatto: i programmi in più (passi 4 e 5)

01/12/2026. Provato in QEMU sul server: sistema installato x86_64 (quattro avvii, con un aggiornamento A/B in mezzo), sistema installato x86 a 32 bit, e Resurgo partito da un file come dal programma per Windows. Niente su un PC vero.

**La strada è cambiata.** Le immagini aggiuntive costruite con ogni versione volevano un posto da cui scaricarle, e non c'è. I programmi ora si installano sul computer, dai repository di Alpine, che sono firmati: apk controlla le firme con le chiavi che stanno nel sistema (`/etc/apk/keys`).

Come funziona, sul sistema installato:

- i programmi stanno in uno strato scrivibile nella partizione dei dati, `/var/lib/resurgo/programmi/strato`;
- per installare, `resurgo-programmi` monta un overlay provvisorio: sotto il sistema in sola lettura, sopra lo strato. apk lavora lì dentro (`apk --root`), vede tutto quello che il sistema ha già e aggiunge solo quello che manca;
- i pacchetti nostri (mesa, favilla, mantice, resurgo-shell) e il kernel col firmware sono fissati alla loro versione: se un programma ne chiedesse un'altra apk si ferma e non installa niente. Gli altri pacchetti del sistema restano tutti, ma apk li può aggiornare se un programma lo chiede. Senza questa regola KeePassXC si sarebbe portato via gnome-keyring (fa anche lui da portachiavi), e fissando tutto alla sua versione KeePassXC non si installava: vuole `icu-data-full`, che prende il posto di `icu-data-en`. Questo è l'unico pacchetto del sistema che un programma può sostituire, ed è scritto nello script;
- dopo apk, dallo strato vanno via i file uguali a quelli del sistema (i collegamenti che il trigger di busybox riscrive, per esempio), le lingue che non sono l'italiano, e `/var`, `/tmp`, `/dev`;
- lo strato si vede con overlay in sola lettura su `/usr`, `/etc`, `/lib`, `/bin`, `/sbin`, solo quelli in cui lo strato ha qualcosa. KeePassXC e AbiWord toccano solo `/usr`, Celluloid anche `/etc`. All'avvio li monta il servizio `resurgo-programmi`, nel runlevel boot, dopo localmount e prima di dbus, iwd, unbound e del desktop. Dopo un'installazione se ne monta uno nuovo sopra quello vecchio: i programmi già aperti continuano con quello vecchio, e il pannello riparte da solo (SIGHUP) per rifare il menu.

Le librerie video che l'immagine cancella (x265 e le altre, vedi sopra) restano nel registro di apk, quindi apk crede di averle. Celluloid su x86 non partiva: "libx265.so.215 non trovata". Ora `resurgo-programmi` guarda nel registro le dipendenze dei pacchetti nuovi, e se ne chiedono una le rimette nello strato con `apk fix`.

**`/etc` e `/lib` sopra un sistema acceso.** Ho fatto montare apposta anche `/etc` e `/lib` (un file di prova nello strato): a sistema acceso, con il desktop aperto, e all'avvio. In tutti e due i casi il desktop è arrivato, KeePassXC è partito, doas e la rete andavano, e da lì ha funzionato anche un aggiornamento A/B, poi il riavvio. Ha funzionato per due motivi: i programmi del catalogo provati aggiungono file e non toccano quelli che init, udev e syslog usano, e chi era già partito tiene aperti i file vecchi. Non è vero in generale che lo strato non cambi il sistema: apk può aggiornare un pacchetto del sistema se un programma lo chiede, e sostituire `icu-data-en` con `icu-data-full` (KeePassXC, LibreOffice). Quelle versioni stanno nello strato e valgono per tutto il sistema, anche sotto `/lib` e `/usr` (vedi "Cosa resta" più sotto). A quel punto dell'avvio nessun servizio ha ancora aperto file in `/etc` da scrivere, e comunque sono tutti in sola lettura. Una variante più prudente non è servita.

**Aggiornamenti A/B.** Lo strato ricorda per quale versione di Resurgo è fatto. All'avvio, se la versione è un'altra (o se un'installazione si è fermata a metà, per esempio per la corrente), non lo monta e lo segna da rifare. Appena c'è la rete lo rifà da capo, in una cartella nuova che prende il posto della vecchia solo quando è finita, con i programmi che erano stati scelti. Intanto nel pannello c'è scritto "Sto rimettendo i programmi in più per la nuova versione di Resurgo.", e alla fine "I programmi in più sono di nuovo pronti." (per dieci minuti). Nel frattempo i programmi mancano, ma niente è rotto.

![L'avviso nel pannello dopo l'aggiornamento](foto/programmi-avviso.png)

**Partito da un file o dalla rete.** Lì la radice è già un overlay in memoria: apk installa direttamente lì, e la pagina dice che allo spegnimento i programmi spariscono. Una cosa trovata provando: `fstab` rimonta la radice in sola lettura anche dal vivo, quindi `resurgo-programmi` la riapre in scrittura prima di apk.

**Lo specchio.** Nel sistema `/etc/apk/repositories` non punta più a dl-cdn.alpinelinux.org (Fastly) ma a GARR (`alpinelinux.mirror.garr.it`, la rete italiana della ricerca, a Bari). Se non risponde, `resurgo-programmi` prova RWTH Aachen e poi l'ETH di Zurigo. Ho controllato che tutti e tre abbiano v3.24 per x86, x86_64 e aarch64, main e community. GARR e Aachen erano aggiornati al giorno stesso, Zurigo di due giorni prima. La costruzione dell'immagine resta su dl-cdn.

**Il comando.** `build/sistema/resurgo-programmi`, in `/usr/sbin`:

- `elenco`: anche senza amministratore. Una riga `STATO` (pronto, da rifare, dal vivo) e una riga per programma, separata da tab: id, nome, descrizione, MB, installato, adatto alla fascia, consigliato. I programmi delle altre architetture non ci sono;
- `installa ID`, `togli ID`, `consigliati` (KeePassXC più AbiWord e Gnumeric sui computer leggeri, LibreOffice sugli altri), `ripara`: scrivono PASSO, PERCENTO, FATTO, ERRORE come `resurgo-installa-disco`. Il percento viene da apk (`--progress-fd`);
- gli id si controllano contro il catalogo e basta: ad apk arrivano solo i pacchetti scritti nel catalogo. Le regole di doas sono una per comando esatto (`/etc/doas.d/resurgo-programmi.conf`, fatto da `costruisci.sh` dal catalogo). Un'installazione alla volta (flock). Il registro è in `/var/log/resurgo-programmi.log`.

**Il catalogo** è `/usr/share/resurgo/programmi/catalogo`. I pacchetti li ho controllati negli indici di Alpine 3.24 per tutte e tre le architetture. I MB sono quelli che apk dice di installare sopra il sistema x86_64 (`apk add --simulate`, pesi dall'indice).

| programma | pacchetti | fascia | architetture | MB |
| --- | --- | --- | --- | --- |
| KeePassXC | keepassxc, keepassxc-lang | tutte | tutte | 120 |
| LibreOffice | writer, calc, impress, lang-it | normale | tutte | 570 |
| AbiWord e Gnumeric | abiword, gnumeric, gnumeric-lang | tutte | tutte | 80 |
| LibreWolf | librewolf | completo | x86_64, aarch64 | 310 |
| Firefox ESR | firefox-esr | normale | x86 (dove LibreWolf non c'è) | 300 |
| Thunderbird | thunderbird | normale | x86_64, aarch64 | 285 |
| Evince | evince, evince-lang | tutte | tutte | 20 |
| Ristretto | ristretto, ristretto-lang | tutte | tutte | 12 |
| Celluloid | celluloid, celluloid-lang | tutte | tutte | 100 |
| Simple Scan | simple-scan, simple-scan-lang | tutte | tutte | 30 |
| OCRmyPDF | ocrmypdf, tesseract-ocr-data-ita | completo | x86_64, aarch64 | 210 |
| Stampanti | cups, cups-client, cups-filters, ghostscript, avahi, avahi-tools | tutte | tutte | 85 |
| Driver per stampanti vecchie | quelli di Stampanti, gutenprint-cups, hplip, splix, brlaser | tutte | tutte | 205 |

LibreOffice di Alpine si porta dietro Python e Qt 6: per questo pesa 570 MB. Firefox ESR prende `/usr/share/resurgo/programmi/firefox-policies.json`, copiato nella sua cartella `distribution` (che `resurgo-programmi` crea, se il pacchetto non ce l'ha): ricerca Mwmbl (quella del sistema) e via Google, niente posizione, telemetria, studi e Pocket. Spegne e blocca anche Safe Browsing, la protezione da siti di truffa e virus, perché chiede le liste a Google: è una scelta, come in Favilla, e chi usa Firefox ESR la perde. Non l'ho visto applicato: Firefox ESR non l'ho mai installato davvero. Di Firefox ESR in Alpine non c'è l'italiano (`firefox-esr-intl` porta solo icu), e nemmeno di Thunderbird.

**La pagina Programmi** nelle Impostazioni: un elenco, con nome, descrizione, MB e un pulsante Installa o Togli. Sopra, "Installa quelli consigliati", se ne manca qualcuno. I programmi sopra la fascia del computer stanno sotto "Per computer più potenti", e il loro Installa prima chiede: "Su questo computer ... può essere lento." Mentre lavora, sotto il titolo ci sono il passo, la barra e alla fine la frase di `resurgo-programmi`.

![La pagina Programmi](foto/programmi-impostazioni.png)

![Il menu dopo l'installazione](foto/programmi-menu.png)

**Prove** (`PROVA=programmi`, `build/prova/misura-programmi` e `programmi.start`; `prova-vivo.sh` ora accetta `RETE=si`). QEMU con KVM, 2 processori, 2 GB, disco da 4 GB, rete del server. I tempi dipendono dalla rete: sono quelli del server, non di una casa.

| | x86_64 installato | x86 installato | dal vivo (x86_64) |
| --- | --- | --- | --- |
| installa KeePassXC | 8 s, strato 124 MB | | |
| installa AbiWord e Gnumeric | 6 s, strato 194 MB | | |
| installa Celluloid | | 11 s, strato 110 MB, rimette x265 e srt | |
| consigliati (KeePassXC, AbiWord e Gnumeric) | | | 8 s, 211 MB di RAM in meno |
| partono (lanciati dalla prova), anche dopo il riavvio | sì, e sono nel menu | sì | sì (KeePassXC) |
| togli AbiWord e Gnumeric | 1 s, strato di nuovo 124 MB | | |
| dopo l'aggiornamento alla versione 2 | strato non montato, rifatto in 6 s (10 s dopo il desktop), KeePassXC riparte | | |

Nei primi giri le installazioni duravano 60-90 secondi: la colpa era il modo in cui cercavo le librerie video (un `grep` su tutti i file nuovi). Ora le cerco nel registro di apk e il resto è quasi tutto scaricare. Su una rete di casa ci vorrà di più.

Con KeePassXC e AbiWord installati `/var` passa da 1770 a 1507 MB liberi. L'immagine: il sistema in erofs passa da 402.259.968 a 402.276.352 byte (16 KB in più: lo script, il servizio, il catalogo, le regole di Firefox), sempre 384 MB su x86_64.

Non provato:

- un PC vero, una rete di casa lenta, una rete che cade a metà installazione (in quel caso lo strato si segna da rifare, ma non l'ho visto succedere);
- aarch64: il catalogo è controllato, l'immagine non l'ho costruita;
- LibreOffice, LibreWolf, Firefox ESR, Thunderbird, Evince, Ristretto, Simple Scan e OCRmyPDF installati davvero: per loro ho fatto solo la simulazione di apk, che li risolve tutti. Le regole di Firefox quindi non le ho viste applicate;
- nella pagina, il pulsante "Installa quelli consigliati", l'avviso "può essere lento" e la parte "Per computer più potenti" non li ho cliccati né visti nella foto (il comando `consigliati` sì, dal vivo);
- su x86 l'aggiornamento A/B e il togli; dal vivo il togli;
- le prove usano il DNS ricorsivo (`DNS=ricorsivo`), come quelle della tappa 2: con il DNS cifrato, nella macchina virtuale del server, nessun nome si risolveva.

Cosa resta: un programma che apk sostituisce nel sistema (oggi solo `icu-data-en`) vale per tutto il sistema finché lo strato è montato. Se un pacchetto di Alpine dichiara di sostituire file di un altro pacchetto del sistema, la sua versione nasconde quella del sistema fino al prossimo aggiornamento: non è successo con nessun programma del catalogo, ma lo script non lo impedisce. OCRmyPDF si usa solo dal terminale.

## Fatto: il motore di ricerca (passo 1)

01/12/2026. Provato in QEMU x86_64 sul server, sul sistema installato. I motori di SearXNG li ho provati anche da una connessione di casa, con `curl`. x86 e aarch64 non li ho costruiti.

**Un posto solo.** La scelta sta in `~/.config/resurgo/ricerca`, una riga: `searxng`, `mwmbl` o `duckduckgo`. La scrivono le Impostazioni. Se non c'è, si usa SearXNG se è installato, se no quello del sistema, `/etc/resurgo/ricerca`, che dice `mwmbl`. Favilla legge questi file a ogni ricerca, sia dalla barra sia dalla nuova scheda: la nuova scheda non ha più DuckDuckGo scritto dentro, apre `cerca:testo` e Favilla lo gira al motore scelto. `cerca:` vale solo dalla nuova scheda (o dalla riga di comando): se un'altra pagina o un riquadro ci prova, Favilla non fa niente. Se la scelta è SearXNG e non risponde (lo si vede subito, è sullo stesso computer), Favilla cerca con Mwmbl e lo riaccende per la volta dopo: niente pagina d'errore.

L'app per iPhone ora cerca con Mwmbl. Firefox ESR (solo x86, dai programmi in più) ha Mwmbl come ricerca, e Google, Bing, Amazon ed eBay tolti; segue il motore del sistema, non la scelta dell'utente, perché le sue regole valgono per tutti. LibreWolf ha già le sue regole (`distribution/policies.json` nel pacchetto): non le ho toccate.

**Impostazioni, Privacy.** Sotto "Motore di ricerca" tre scelte, con una riga ciascuna. "SearXNG su questo computer" c'è solo se è installato.

![La scelta del motore](foto/ricerca-impostazioni.png)

**SearXNG.** Alpine 3.24 non ce l'ha. L'ho impacchettato io (`build/pacchetti/searxng`): SearXNG preso da GitHub all'ultimo commit prima del 4 settembre 2026. Dopo quella data SearXNG usa `curl_cffi`, che si porta dietro curl-impersonate, e Alpine non ha nemmeno quello. Le dipendenze sono i `py3-*` di Alpine. Quelle che mancano (msgspec, che va compilato, valkey, httpx-socks, python-socks) le scarico da PyPI quando costruisco e stanno dentro il pacchetto, in `/usr/lib/searxng`. Sul computer niente pip e niente PyPI. Delle traduzioni tengo solo l'italiano.

Il pacchetto sta nell'immagine, in un repository nostro (`/usr/share/resurgo/repo`), con l'indice firmato dalla chiave di Resurgo che il sistema ha già in `/etc/apk/keys`. `resurgo-programmi` lo usa insieme allo specchio di Alpine. Nel catalogo c'è "SearXNG", per i computer completi a 64 bit: Python e le librerie arrivano da Alpine, SearXNG dal repository dell'immagine.

Gira come l'utente, solo su `127.0.0.1:8888`, in un processo solo (il server di Flask). Lo accende `/usr/bin/searxng`: all'inizio della sessione (autostart di labwc), dopo l'installazione dalla pagina Programmi, o da Favilla quando serve (sempre `/usr/bin/searxng`, mai cercato nel PATH). Favilla lo usa solo se la porta 8888 è in ascolto con lo stesso utente: lo dice il kernel in `/proc/net/tcp`. Se un altro utente del computer prende la porta per primo, Favilla cerca con Mwmbl e non gli manda le ricerche. Se l'utente ha scelto un altro motore non parte, e le Impostazioni lo spengono. La chiave segreta la fa la prima volta, una per utente. Limiti alle richieste spenti (una persona sola), niente valkey, niente statistiche, niente suggerimenti mentre scrivi (andrebbero a un altro motore). Le immagini non passano da SearXNG: sul computer di casa non nasconderebbe niente e costa memoria.

**I motori di SearXNG.** Niente Google, Bing, Startpage. Provati con `curl` da casa, una richiesta ciascuno:

| motore | da casa | in SearXNG (dal server) | tenuto |
| --- | --- | --- | --- |
| Mwmbl | va | va | sì |
| Wikipedia | va | va | sì |
| Wikidata | va | tempo scaduto (3 s) | sì |
| OpenStreetMap | va | non provato (è nella scheda Mappa) | sì |
| Wikimedia Commons | va | non provato (scheda Immagini) | sì |
| Brave | la pagina arriva, ma da novembre 2026 gli indirizzi dei risultati sono nascosti dietro `/go/v1/...`, che si aprono solo con il JavaScript di Brave. Succede anche al SearXNG di adesso (segnalazione aperta, #6967) | dal server "troppe richieste" | no |
| Qwant | 403 | | no |
| Mojeek | captcha | | no |
| Yep | 403 | | no |

Le immagini di Brave funzionano ancora, ma solo con un pezzo del codice di SearXNG più nuovo (300 righe di modifiche): per una scheda di immagini non valeva la pena, c'è Wikimedia Commons.

Quindi oggi SearXNG, senza Google e Bing, per le ricerche normali ha una sola fonte vera, Mwmbl. Dà gli stessi risultati di Mwmbl, più Wikipedia, le mappe e le immagini. "Ricetta carbonara": 8 risultati, buoni (Agrodolce, Giallo Zafferano, Vice). "Orari farmacia milano": 9 risultati, tutti pagine del Corriere su farmacie di altri paesi (Cazzano di Tramigna, Porto Recanati): inutili. Con DuckDuckGo la farmacia si trova.

![SearXNG in Favilla](foto/ricerca-searxng.png)

**Prove in QEMU** (`PROVA=ricerca`, `build/prova/misura-ricerca`), disco da 8 GB, KVM.

Computer completo (4 GB, 2 processori, Nehalem):

- installato SearXNG come fa la pagina (`doas -n resurgo-programmi installa searxng`): 9 secondi, strato 145 MB (Python e le sue librerie quasi tutto);
- acceso, risponde dopo 4 secondi, ascolta solo su 127.0.0.1;
- memoria: SearXNG 77 MB appena acceso, 84-85 dopo le ricerche. In tutto il sistema da 159 a 255 MB usati (con due ricerche fatte), 479 con Favilla aperta su due ricerche;
- dalla barra di Favilla, scritto con la tastiera, "ricetta carbonara": pagina di SearXNG. Dalla nuova scheda (Ctrl+T, due volte Tab, poi scritto) "orari farmacia milano": pagina di SearXNG. Che il testo sia finito nel campo della pagina e non nella barra lo deduco (dopo Tab la barra non ha più il cursore), la foto non lo mostra; la stessa strada (`cerca:testo`) l'ho provata anche lanciando Favilla con quegli indirizzi. Le ricerche in SearXNG ci mettono da 0,1 a 1,1 secondi;
- SearXNG spento: Favilla ha cercato con Mwmbl e dopo 10 secondi SearXNG era di nuovo acceso;
- con `duckduckgo` scritto nel file della scelta, Favilla cerca con DuckDuckGo.

Computer leggero (1 GB): niente scelta, SearXNG non installato, quindi Mwmbl, dalla barra e dalla nuova scheda (foto sotto). Nella pagina Programmi SearXNG sta sotto "Per computer più potenti", e nelle Impostazioni ci sono solo Mwmbl e DuckDuckGo.

![Mwmbl in Favilla](foto/ricerca-mwmbl.png)

**L'immagine.** Il sistema x86_64 passa da 402.276.352 a 408.948.736 byte (6,4 MB in più, quasi tutto il pacchetto di SearXNG, che è già compresso), da 384 a 391 MB. L'app per iPhone compila (`xcodebuild` per il simulatore).

Non provato:

- da una casa vera dentro SearXNG: le ricerche di SearXNG partivano dal server (dove Wikidata andava in tempo scaduto). Da casa ho provato solo i motori con `curl`;
- il clic sulle scelte delle Impostazioni: la prova scrive il file come lo scrive la pagina. Lo spegnimento di SearXNG quando si sceglie un altro motore, e l'accensione dopo l'installazione dalla pagina, non li ho visti succedere;
- l'autostart all'inizio della sessione: nella prova SearXNG l'ho acceso a mano dopo l'installazione, come fa la pagina. Al prossimo avvio parte dall'autostart, ma non ho riavviato;
- una configurazione "normale" (ho provato leggero e completo: per Favilla è lo stesso percorso);
- aarch64 e x86: il pacchetto per aarch64 non l'ho costruito, quindi lì SearXNG nel catalogo c'è ma non si installa; su x86 non c'è;
- Firefox ESR con le regole nuove (come prima, solo la simulazione di apk);
- dal vivo (partito da un file): lì SearXNG starebbe in memoria, 145 MB in più.

Cose da sapere: la pagina Privacy mostra SearXNG solo se era installato quando si sono aperte le Impostazioni. Nella pagina di SearXNG le bandierine delle lingue sono quadratini, perché nel sistema non c'è un font con le emoji. SearXNG resta fermo a settembre 2026: per aggiornarlo bisogna che Alpine abbia curl-impersonate, o impacchettarlo noi.

## Fatto: le password in Favilla (passo 6)

01/12/2026. Provato in QEMU x86_64 sul server, sul sistema installato (2 GB di RAM). x86 e aarch64 non li ho costruiti.

**Com'era.** WebKit chiede un portachiavi (`dbus:org.freedesktop.Secrets`) e gnome-keyring c'era, ma labwc partiva senza bus della sessione: nessuno poteva parlare col portachiavi. Ora la sessione la prepara `/etc/profile.d/resurgo.sh`, nel sistema: su tty1 rifà partire la shell dentro `dbus-run-session`, e poi `.profile` accende labwc. Il bus dura quanto la sessione. Sta nel sistema e non in `.profile` perché `.profile` si copia solo al primo avvio: con un aggiornamento A/B i computer già installati non lo riceverebbero. gnome-keyring lo accende dbus solo quando serve (6,8 MB di memoria). Si entra senza password, quindi all'inizio della sessione `resurgo-password inizio` prepara un portachiavi "login" senza password, predefinito, se non ce n'è già uno. È un file leggibile solo dall'utente ma non cifrato: chi ha il disco in mano lo legge. Le Impostazioni lo dicono.

Con il bus della sessione si accende anche quello dell'accessibilità (at-spi, circa 10 MB): prima non c'era.

**Favilla.** La parte nella pagina è `favilla/password.js`, un user script di WebKit in un mondo JavaScript suo (`favilla`), non in quello della pagina: la pagina non vede le sue funzioni né il canale verso Favilla, vede solo i campi del modulo. Il canale (`script-message-handler`) è registrato solo in quel mondo. Lo script gira solo nella pagina principale (niente riquadri), solo in https o su `localhost`, `127.0.0.1`, `[::1]`.

- quando la persona clicca nel campo password, o nel nome prima di lui, o ci arriva con Tab (eventi veri, che la pagina non può fare), Favilla cerca nel portachiavi le password di quell'origine (`https://sito.it`, con la porta se c'è). Una: la mette subito, solo nel campo scelto. Più di una: nella barra "Con quale nome vuoi entrare in sito?" con un pulsante per nome. Senza un clic non riempie niente: un modulo minuscolo o trasparente messo da uno script non riceve la password;
- quando la persona manda il modulo (solo eventi veri, non quelli fatti dalla pagina), la barra chiede "Salvare la password per sito?" con Salva, Non ora, Mai per questo sito. Se la password è quella che ha messo Favilla, non chiede;
- i campi nascosti, quelli spostati fuori dalla pagina e quelli già pieni non si toccano;
- nel portachiavi: schema `org.resurgo.Favilla.Password`, attributi `origine` e `utente`. I siti "mai" stanno in `~/.config/favilla/mai-password`.

![Salvare la password](foto/password-salva.png)

![Più nomi per lo stesso sito](foto/password-conti.png)

**Sicurezza, riletto il codice.** L'origine la dice lo script dal suo mondo (`location.origin`, che la pagina non può cambiare). Favilla la ricontrolla (solo https o il computer stesso, niente percorsi né `@`), cerca solo con quell'origine esatta e controlla che la voce trovata abbia proprio quell'origine. Prima di riempire lo script ricontrolla che la pagina sia ancora di quell'origine: se nel frattempo si è passati a un altro sito non mette niente. Favilla non scrive mai una password nei messaggi d'errore né nell'output di `--misura`. La password in attesa della risposta nella barra, e quella appena letta dal messaggio, si cancellano dalla memoria (`secret_password_free`). Quello che non si può evitare: una volta nel campo, la password la vede la pagina, come in ogni browser.

**KeePassXC.** Quando è installato dalla pagina Programmi, sotto la sua riga c'è l'interruttore "Le password di Favilla in KeePassXC". Lo accende e lo spegne `resurgo-password` (come l'utente, niente amministratore, niente regole di doas):

- acceso: nelle impostazioni di KeePassXC accende l'integrazione Secret Service (`[FdoSecrets] Enabled=true`, e `UnlockBeforeSearch=false` perché non apra la finestra di sblocco a ogni pagina con un modulo), scrive `~/.local/share/dbus-1/services/org.freedesktop.secrets.service`, che vince su quello di sistema, e ferma gnome-keyring. Così il nome sul bus lo prende solo KeePassXC, quando è aperto. Se KeePassXC viene tolto, lo stesso file torna ad accendere gnome-keyring;
- spento: toglie il file e rimette `Enabled=false`.

Le password già salvate non passano in KeePassXC: le Impostazioni lo dicono chiaro, Favilla le richiederà quando si entra nei siti. Con KeePassXC chiuso, o aperto ma bloccato, Favilla mostra "Apri KeePassXC per usare le password salvate." con Apri KeePassXC e Non ora, invece di un errore. La prima volta che Favilla chiede una password, KeePassXC chiede alla persona se dargliela (con "Ricorda").

![L'interruttore nelle Impostazioni](foto/password-impostazioni.png)

![KeePassXC bloccato](foto/password-keepassxc-bloccato.png)

![KeePassXC chiede il permesso](foto/password-keepassxc-permesso.png)

**Prove in QEMU** (`PROVA=password`, `build/prova/misura-password`). Un sito di prova su `http://localhost:8080` servito dall'immagine di prova con `httpd` di busybox-extras (solo nell'immagine di prova): modulo di accesso, pagina con il campo nascosto, con il campo fuori dalla pagina, dentro un riquadro. Le pagine scrivono nel titolo solo "giusta" o "sbagliata", mai la password. Nome e password scritti con la tastiera come una persona.

Con gnome-keyring:

- bus della sessione c'è, portachiavi "login" creato; memoria usata 142 MB appena entrati;
- mandato il modulo: la barra chiede (foto), Alt+S salva; nel portachiavi c'è `localhost:8080 (mario)` con origine e utente giusti;
- chiuso e riaperto Favilla sulla stessa pagina: riempito, "utente=mario password=giusta", in 0,1 secondi;
- `http://127.0.0.1:8080` (altra origine), campo nascosto, campo fuori dalla pagina, stessa pagina dentro un riquadro: vuoti tutti;
- `http://10.0.2.15:8080` (http non sul computer stesso) con una password salvata apposta per quell'origine: vuoto;
- due nomi salvati: la barra chiede quale (foto);
- "Mai per questo sito": scritto nel file, e al giro dopo la barra non chiede più.

Con KeePassXC:

- installato come fa la pagina (`doas -n resurgo-programmi installa keepassxc`): 6 secondi, strato 124 MB;
- `resurgo-password keepassxc`: impostazioni di KeePassXC scritte, gnome-keyring fermato;
- KeePassXC chiuso: niente riempito, la barra dice di aprirlo, e dbus non riaccende gnome-keyring;
- aperto su un file di prova ma bloccato: niente riempito, la stessa barra (foto);
- sbloccato con la sua password, il nome sul bus lo tiene KeePassXC (una raccolta, quella del file). Mandato il modulo e salvato con Alt+S: nel file cifrato c'è la voce `localhost:8080 (mario)`, letta con `keepassxc-cli`;
- riaperta la pagina: KeePassXC chiede il permesso (foto), confermato con Invio, riempito, "utente=mario password=giusta".

Nei registri (quello di Favilla, di labwc, di KeePassXC) nessuna delle password di prova. Gli errori di Favilla sono quelli di EGL di sempre, più due righe "portachiavi: ... exited with status 1": KeePassXC chiuso, come voluto.

**L'immagine.** Il sistema x86_64 resta a 391 MB (`costruisci.sh` stampa i MB: 391 prima e dopo; i byte esatti non li ho segnati). Pesano solo `password.js`, il collegamento a libsecret e `resurgo-password`: gnome-keyring, dbus e libsecret li chiedeva già WebKit (nel registro di apk non l'ho ricontrollato, lo dico dai MB rimasti uguali).

Non provato:

- che Alt+L, nella scelta tra due nomi, metta davvero quello di Lucia: la foto della barra c'è, il risultato non l'ho controllato;
- KeePassXC aperto senza nessun file che, alla prima password salvata, fa creare il file: la prova lo fa ma non ho guardato la foto;
- il clic sull'interruttore delle Impostazioni: la prova chiama `resurgo-password` come fa l'interruttore. Spegnerlo, e togliere KeePassXC per tornare a gnome-keyring, non l'ho provato;
- il registro di sistema (`/var/log/messages`): l'utente non lo può leggere, quindi lì non ho cercato le password;
- un sito vero in https e i siti con l'accesso in due passi (prima il nome, poi in un'altra pagina la password): lì il nome non si salva, solo la password;
- dal vivo, x86, aarch64, un PC vero.

Cose da sapere: il portachiavi di Resurgo non è cifrato, perché si entra senza password; chi vuole le password cifrate usa KeePassXC. Con KeePassXC le password vanno nel gruppo che il suo file dà al Secret Service: in un file nuovo lo sceglie KeePassXC, in uno vecchio va scelto nelle impostazioni del database.

## Fatto: Flatpak sui computer completi (passo 7)

01/12/2026. Provato in QEMU x86_64 sul server: sistema installato, 4 GB di RAM, 2 processori, processore Nehalem, disco da 24 GB (fascia completo, 21 GB liberi in `/var`), due avvii. aarch64 e un PC vero no.

**Chi lo vede.** Flatpak e i suoi programmi stanno nel catalogo come gli altri, ma nella pagina Programmi compaiono solo se il computer è completo (quindi a 64 bit), ha almeno 4 GB di RAM (`ram_mb` almeno 3400: il kernel e la scheda video se ne tengono un po') e 20 GB liberi in `/var`. Dal vivo mai, perché `/var` starebbe in memoria. Sugli altri computer non ci sono proprio, nemmeno sotto "Per computer più potenti", e `resurgo-programmi installa` li rifiuta: "Questo computer non basta per i programmi di Flathub." Se uno è già installato si vede sempre, per poterlo togliere.

**Nel catalogo:**

| programma | cosa installa | MB |
| --- | --- | --- |
| Flatpak | `flatpak`, `xdg-desktop-portal`, `xdg-desktop-portal-gtk` da Alpine, nello strato | 35 (misurato: lo strato) |
| ONLYOFFICE | `org.onlyoffice.desktopeditors` da Flathub | 416 da scaricare, 1,1 GB installato |
| Ungoogled Chromium | `io.github.ungoogled_software.ungoogled_chromium` da Flathub | 180 da scaricare, 408 MB installato |

Per i programmi di Flathub i MB della pagina sono quelli da scaricare (`flatpak remote-info`), e la descrizione dice che il primo scarica anche una base comune, da 700 MB a 1 GB. Il portale di wlroots (`xdg-desktop-portal-wlr`, per condividere lo schermo) non l'ho messo: si porta dietro pipewire, e per aprire, salvare e stampare basta quello di GTK.

**Come funziona.** Installare ONLYOFFICE o Ungoogled Chromium installa prima Flatpak, se manca: è un programma del catalogo come gli altri, quindi va nello strato e si rifà dopo gli aggiornamenti A/B. Poi `resurgo-programmi` aggiunge Flathub per tutto il computer, solo con i programmi liberi:

```
flatpak remote-add --system --if-not-exists --subset=floss flathub https://dl.flathub.org/repo/flathub.flatpakrepo
```

`--subset=floss` c'è nel flatpak 1.16.7 di Alpine 3.24 e funziona: nella macchina virtuale `flatpak remote-info` trova Ungoogled Chromium e non trova Spotify. I programmi vanno in `/var/lib/flatpak` (`flatpak install --system -y`), fuori dallo strato, quindi restano anche dopo un aggiornamento di Resurgo. `ripara` rimette solo quelli che mancano.

L'avanzamento: con `--noninteractive` flatpak non scrive nessuna percentuale, nemmeno con un terminale finto. Con `-y` e senza terminale scrive righe come `Installing 2/5… 45%`, e `resurgo-programmi` le trasforma in PERCENTO. La tabella di quello che scarica finisce nel registro, `/var/log/resurgo-programmi.log`.

Togliere un programma di Flathub toglie anche le basi che nessuno usa più (`flatpak uninstall --unused`). Flatpak non si toglie finché c'è un suo programma ("Prima togli ONLYOFFICE."). Quando lo si toglie, va via anche `/var/lib/flatpak`.

**La gabbia.** bubblewrap c'era già nell'immagine (WebKit lo usa) e non è setuid: va con i namespace utente senza privilegi, che il kernel di Alpine ha accesi (`user.max_user_namespaces` 15541). Provato come utente: `bwrap --unshare-all --ro-bind / / /bin/true` va.

**Il menu.** I programmi di Flathub mettono i `.desktop` e le icone in `/var/lib/flatpak/exports/share`. `.profile` ora lo aggiunge a `XDG_DATA_DIRS` prima di labwc, così il pannello li vede subito dopo l'installazione (riparte con SIGHUP). Dal riavvio dopo lo aggiunge anche `/etc/profile.d/flatpak.sh` di Flatpak, che sta nello strato.

**Prove** (`PROVA=flatpak`, `build/prova/misura-flatpak` e `flatpak.start`; in `prova-qemu.sh` il disco ora ha `discard=unmap`, e `flatpak.start` fa `fstrim` ogni 20 secondi: così lo spazio liberato nella macchina virtuale torna al server). Rete del server, i tempi su una rete di casa saranno più lunghi.

| | |
| --- | --- |
| elenco, 21 GB liberi | Flatpak, ONLYOFFICE e Ungoogled Chromium ci sono, adatti |
| installa Ungoogled Chromium | 51 s in tutto: Flatpak dallo specchio 8 s (strato 35 MB), Chromium con la sua base 41 s; PERCENTO da 0 a 100 in quattro passi |
| cosa ha scaricato | Chromium, la sua traduzione, Platform 26.08, due estensioni GL, i codec. Il massimo dichiarato è 985 MB per la base più 200 per Chromium |
| `/var/lib/flatpak` dopo | 2496 MB, `/var` da 21107 a 18556 MB liberi |
| menu | Ungoogled Chromium c'è, con l'icona, subito dopo l'installazione (foto) |
| parte | sì, con la sua pagina di benvenuto (foto) |
| togli Ungoogled Chromium | 3 s, `/var/lib/flatpak` torna a 5 MB, via anche la base |
| installa ONLYOFFICE (Flatpak c'era già) | 49 s, un passo, con la base 25.08 (diversa da quella di Chromium): `/var/lib/flatpak` 3002 MB |
| parte | sì, in italiano (foto) |
| dopo il riavvio | `/etc` e `/usr` dello strato montati, `flatpak.sh` in `/etc/profile.d`, ONLYOFFICE nel menu e parte |
| togli Flatpak con ONLYOFFICE installato | rifiutato: "Prima togli ONLYOFFICE." |
| togli ONLYOFFICE, poi Flatpak | 4 s e 1 s; alla fine niente `flatpak`, niente `/var/lib/flatpak`, strato vuoto, 21065 MB liberi |

Il controllo della fascia l'ho provato anche fuori dalla macchina virtuale, con `elenco` e `installa` in un container e il file della fascia scritto a mano: con 5,6 GB liberi, con 3000 MB di RAM o con fascia normale le voci di Flathub non ci sono e `installa onlyoffice` dice "Questo computer non basta per i programmi di Flathub."; con ONLYOFFICE già installato e poco spazio la voce resta.

![Il menu con Ungoogled Chromium](foto/flatpak-menu.png)

![Ungoogled Chromium](foto/flatpak-chromium.png)

![ONLYOFFICE](foto/flatpak-onlyoffice.png)

**Spazio.** Un programma con la sua base prende 2,5-3 GB, non 2,5 come avevo misurato con KeePassXC: le basi di Flathub ora hanno due estensioni GL da 460-470 MB l'una. Se due programmi vogliono basi diverse (Chromium la 26.08, ONLYOFFICE la 25.08) sono 5-5,5 GB. I 20 GB liberi chiesti bastano.

**L'immagine.** Il sistema x86_64 resta a 391 MB: cambiano solo lo script, il catalogo e `.profile`. Flatpak non è nell'immagine, si scarica.

Non provato:

- aarch64 (le due app su Flathub ci sono anche per aarch64, 436 e 170 MB da scaricare) e un PC vero;
- il clic su Installa nella pagina: la prova chiama `resurgo-programmi` con `doas -n` come fa la pagina. Le voci di Flathub nella pagina non sono nella foto (stanno più in basso);
- le finestre di Flatpak per aprire e salvare file: nella sessione già aperta il bus non vede i portali appena installati, li vede dal riavvio. Non ho aperto né salvato file con ONLYOFFICE o Chromium;
- un aggiornamento A/B con Flatpak installato, e `ripara` con un programma di Flathub che manca;
- gli aggiornamenti dei programmi di Flathub: oggi non li fa nessuno, restano alla versione installata finché non si tolgono e si rimettono.

## Fatto: correzioni dopo la revisione

01/12/2026. Una revisione del ramo ha trovato nove problemi, più due di sicurezza in Favilla. Li ho ricontrollati sul codice: erano tutti veri. Corretti così:

- **Impostazioni chiuse a metà.** `resurgo-programmi` scriveva l'avanzamento solo alle Impostazioni: chiusa la finestra, la scrittura dopo lo uccideva (SIGPIPE) a metà, senza scrivere `scelti` e senza togliere `in-corso`, e al riavvio il programma spariva. Ora installa, togli e ripara ignorano SIGPIPE e scrivono attraverso un `cat` che, se nessuno legge più, butta via il resto. Il lavoro finisce lo stesso.
- **Corrente staccata subito dopo.** Prima di togliere `in-corso` (installa, togli) e `da-rifare` (ripara) ora c'è `sync`: lo strato, `scelti` e `versione` sono sul disco prima del segno che dice all'avvio di fidarsi.
- **Installa o togli subito dopo un aggiornamento, senza rete.** Il programma finiva in `scelti` anche se ripara non riusciva, e la pagina lo dava per installato. Ora ripara riceve la lista nuova e la scrive in `scelti` solo se riesce.
- **"Rimettili adesso" mentre il servizio lavora.** Se un'altra installazione tiene il blocco, `resurgo-programmi` esce con 3, e il servizio aspetta e riprova invece di scrivere l'errore nel pannello. Se nel frattempo lo strato l'ha rifatto qualcun altro, si ferma lì.
- **Password riempite senza che la persona lo sappia.** Favilla metteva la password appena nella pagina c'era un campo "visibile", e un campo di 3 punti quasi trasparente lo era. Ora riempie solo dopo un gesto vero (clic nel campo password o nel nome prima di lui, o Tab che ci arriva), e solo nel campo scelto. Il controllo che non ci sia stato un gesto lo fa l'evento (`isTrusted`), che la pagina non può falsare.
- **Il bus della sessione solo per chi installava da zero.** Stava in `.profile`, che si copia solo al primo avvio. Ora sta in `/etc/profile.d/resurgo.sh`, nel sistema, e arriva con gli aggiornamenti. `.profile` è tornato quello di prima (`exec labwc`), quindi le case vecchie e quelle nuove partono allo stesso modo.
- **`cerca:` da qualunque pagina.** Una pagina o un riquadro poteva far cercare un testo a sua scelta in tutta la scheda e accendere SearXNG. Ora Favilla lo prende solo dalla nuova scheda (o dalla riga di comando) e lancia sempre `/usr/bin/searxng`.
- **La porta di SearXNG.** Favilla si fidava di chiunque rispondesse su `127.0.0.1:8888`. Ora la usa solo se il kernel dice che è in ascolto con lo stesso utente.
- **Firefox ESR.** La cartella `distribution` la crea `resurgo-programmi` se manca. Nel testo c'era scritto DuckDuckGo: è Mwmbl. E ho scritto chiaro che Safe Browsing è spento. Il ragionamento su `/etc` e `/lib` diceva che lo strato non cambia i file del sistema: non è vero, l'ho corretto.

**Prove in QEMU**, x86_64, KVM, sul server.

`PROVA=password`, 2 GB:

- il bus c'è con il `.profile` che fa solo `exec labwc` (uguale a quello dei computer installati prima): lo accende `/etc/profile.d`. Favilla ha `DBUS_SESSION_BUS_ADDRESS`;
- salvata la password, riaperta la pagina e arrivati nel campo con Tab: "utente=mario password=giusta";
- riaperta la pagina e non toccata: vuota. Una pagina che dopo mezzo secondo aggiunge un modulo di 3x3 punti con opacità 0,05: vuota;
- 127.0.0.1, campo nascosto, campo fuori dalla pagina, riquadro, http non sul computer: vuote, anche con Tab;
- due conti: la barra chiede, scelta Lucia, riempito con lei (foto vista);
- KeePassXC chiuso: la barra "Apri KeePassXC" arriva dopo Tab (foto vista). KeePassXC sbloccato, permesso dato con Invio: "utente=mario password=giusta". Nei registri nessuna password di prova.

`PROVA=programmi`, 2 GB, due processori, quattro avvii con l'aggiornamento alla versione 2:

- installa AbiWord e Gnumeric con chi legge l'avanzamento che se ne va dopo la prima riga: finito in 7 s, in `scelti`, niente `in-corso`, AbiWord c'è e parte;
- togli, riavvio con `/etc` e `/lib` dello strato, aggiornamento: come prima;
- dopo l'aggiornamento, "ripara" lanciato mentre il servizio stava già rifacendo lo strato: ha risposto "Sto già installando..." (esito 3), e il servizio ha finito con "I programmi in più sono di nuovo pronti." in 10 s. KeePassXC riparte.

`PROVA=ricerca`, 4 GB, processore Nehalem (fascia completa): SearXNG installato in 12 s; Favilla lo riconosce come suo dalla tabella del kernel e ci cerca, dalla barra e dalla nuova scheda (foto vista). Spento, Favilla cerca con Mwmbl e lo riaccende da `/usr/bin/searxng`.

**L'immagine.** Il sistema x86_64 resta a 391 MB.

Non provato:

- un'altra pagina, o un riquadro, che apre `cerca:`: il codice lo scarta, ma una pagina così non l'ho scritta;
- un altro utente che prende la porta 8888 prima di SearXNG;
- la corrente staccata dopo un'installazione, e un installa senza rete subito dopo un aggiornamento;
- il servizio che trova il blocco preso e riprova: nella prova è successo il contrario (era il servizio ad avere il blocco);
- un computer già installato aggiornato a questa versione: il `.profile` vecchio l'ho controllato sul codice (era `exec labwc`, uguale a quello di adesso), non con un aggiornamento vero;
- Firefox ESR con le sue regole: mai installato;
- x86 e aarch64.
