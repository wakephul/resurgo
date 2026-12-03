# Un sistema completo, compresso

27/11/2026. Provato sul Mac, Resurgo era uno schermo nero con un menu: Terminale, Favilla (che non partiva) e Impostazioni. Favilla mancava perché la tenevo fuori dalle immagini normali per stare sotto i 500 MB. Mancavano anche un modo per guardare i file e uno sfondo.

Ora le immagini hanno tutto: il browser, i file, lo sfondo, i programmi in italiano, e i dati che si prendono tutto il disco. E stanno sotto i 500 MB lo stesso, perché il sistema è compresso.

## Il sistema in erofs

Il sistema era in ext4, in sola lettura. Ora è in [erofs](https://erofs.docs.kernel.org), un filesystem fatto apposta per i sistemi in sola lettura (lo usano Android e diversi sistemi per auto e router), compresso con lz4. Lz4 si scompatta in fretta anche su un processore vecchio. E da un disco lento o da una chiavetta leggere meno dati spesso compensa il lavoro in più per scompattarli.

| | x86_64 | x86 | aarch64 |
| --- | --- | --- | --- |
| prima: ext4, senza Favilla | 494 MB | 421 MB | 368 MB |
| ora: erofs, con Favilla, file e traduzioni | 394 MB | 328 MB | 258 MB |
| aggiornamento compresso (prima: 224, 166, 97 MB) | 342 MB | 277 MB | 199 MB |
| immagine da scrivere, compressa (prima: 236 e 175 MB) | 397 MB | 315 MB | |

L'aggiornamento e l'immagine da scaricare sono cresciuti: quello che è già compresso con lz4, zstd non lo comprime più di tanto.

Due cose sono cambiate di conseguenza:

- **GRUB non legge erofs compresso.** Kernel e initramfs di ciascun sistema stanno ora nella partizione AVVIO, in `/A` e `/B`, e la partizione AVVIO è passata da 32 a 128 MB. `resurgo-aggiorna`, dopo aver scritto e ricontrollato il sistema nuovo, lo monta e ne copia kernel e initramfs nella sua cartella. Li copia prima con un nome provvisorio e poi li rinomina, così una copia a metà non prende il posto di quella buona.
- **L'etichetta.** Il sistema arriva con l'etichetta `sistema` e diventa `sistemaA` o `sistemaB` quando lo si scrive. Con ext4 lo faceva `tune2fs`. Erofs non ha un programma per cambiarla, ma l'etichetta sta in un punto fisso del superblocco (1024 + 64 byte). Il sistema è fatto senza la somma di controllo del superblocco (`nosbcrc`), e `resurgo-aggiorna` scrive lì il nome nuovo, dopo aver controllato che il numero magico sia quello di erofs. La versione nuova è comunque già stata verificata con lo sha256 del manifesto.

Restano due cose da sapere:

- **AVVIO ora cambia a ogni aggiornamento.** Prima un aggiornamento riscriveva solo grubenv. Ora scrive in AVVIO circa 20 MB e cancella i file vecchi, e FAT non ha un journal. Se la corrente manca proprio mentre si aggiorna la tabella FAT, in teoria si possono rovinare anche i file del sistema in uso. Il caso è raro, ma è l'unico modo nuovo in cui un aggiornamento può lasciare il computer senza avvio. Il rimedio sarebbe un controllo della FAT all'avvio, o una copia del kernel buono altrove. Per ora non c'è.
- **Chi ha già installato una versione in ext4 deve reinstallare.** Il `resurgo-aggiorna` vecchio non sa cambiare l'etichetta a erofs, e si ferma prima di toccare grubenv. Installazioni vere però non ce ne sono ancora.

Le tre prove degli aggiornamenti della tappa 5 passano ancora, su x86_64 in QEMU: corrente staccata un secondo dopo l'inizio della scrittura (riparte la versione 1), aggiornamento completo alla versione 2 (parte ed è confermata), versione 3 guasta (dopo tre avvii torna la 2).

In tappa 5 avevo scartato squashfs perché l'initramfs di Alpine trova il sistema solo per etichetta o UUID, e squashfs non ha né l'una né l'altro. Erofs invece li ha.

## Favilla, potata

WebKit si porta dietro GStreamer con tutti i suoi plugin, e la sintesi vocale. Favilla da sola aggiunge circa 300 MB non compressi. Tolgo i plugin che codificano video (servono a registrare, non a guardare: x265 da solo sono 20 MB), quelli per telefonia e per lo streaming da studio, e gli attrezzi di DirectFB, più le librerie che restano senza nessuno che le usi. Sono circa 35 MB.

La sintesi vocale (flite, 21 MB) resta: WebKit la chiede direttamente, non come plugin.

Dopo la potatura la costruzione controlla che ogni libreria chiesta da un programma ci sia ancora. Se ne manca una si ferma.

## File, sfondo, italiano

- **File**: pcmanfm, 2 MB. Nel menu si chiama "File", e i suoi doppioni (preferenze, la voce col suo nome) sono nascosti. Sta anche nel menu del tasto destro sul desktop.
- **Sfondo**: un colore pieno, `#5A6B70`, con swaybg. Niente immagine da caricare.
- **Italiano**: i programmi nostri erano già in italiano, quelli degli altri (GTK, pcmanfm, i menu di WebKit) no. Ora c'è `LANG=it_IT.UTF-8` e ci sono le loro traduzioni. Tengo solo l'italiano: tutte le lingue sono 40 MB, l'italiano mezzo MB.

## I dati prendono tutto il disco

L'immagine è grande quanto serve per scriverla in fretta, e la partizione dei dati aveva solo 256 MB liberi, anche su una chiavetta da 16 GB. Ora al primo avvio il servizio `resurgo-spazio` la allarga fino alla fine del disco. Allarga la partizione con `sfdisk` (che sulle immagini ARM sposta anche in fondo al disco la copia della tabella GPT), avvisa il kernel con `partx` e allarga ext4 con `resize2fs`, tutto con la partizione montata. Lo fa una volta sola, e cerca la partizione montata su `/var`, non la prima con l'etichetta giusta: con un'altra chiavetta Resurgo attaccata allargherebbe quella. Pesa 200 KB.

Le prove in QEMU ora usano un disco da 4 GB, come la chiavetta più piccola, e quella sul Mac un disco da 8 GB.

Sul Mac, con il disco da 8 GB, al primo avvio i dati passano da circa 700 MB a 5,9 GB (il resto sono AVVIO e i due sistemi da 1 GB).

## Sul Mac: scatti e un panic

`build/misura-sul-mac.sh` fa una prova automatica nell'app per Mac: Resurgo apre da solo Favilla e i file, muove il puntatore, scorre una pagina, e misura quanto processore usano il compositore e Favilla. Il Mac intanto fa le foto della finestra quando la prova le chiede. L'immagine si fa con `PROVA=mac SERIALE_PROVA=hvc0`: Virtualization.framework ha solo la console virtio.

Con 2 processori virtuali:

| | compositore | Favilla | macchina |
| --- | --- | --- | --- |
| desktop fermo | 0% | | 0% |
| puntatore in movimento | circa 20% | | (la prova stessa lancia `wlrctl` di continuo) |
| Wikipedia ferma | 0% | 0% | 0% |
| Wikipedia mentre scorre | 1% | 13-16% | 16-21% |

Il puntatore lo disegna la scheda video virtuale (il piano del cursore ha un buffer suo), non il compositore. E Resurgo usa poco processore anche mentre scorre una pagina. Gli scatti che si vedono nella finestra quindi probabilmente non vengono dal desktop di Resurgo ma dal modo in cui macOS mostra lo schermo della macchina virtuale. Non l'ho potuto misurare da fuori. Su un PC vero il percorso è comunque un altro.

Facendo queste prove è venuto fuori un problema più serio. Ogni tanto il kernel andava in panic ("Undefined instruction"), con la CPU che eseguiva zeri al posto del codice di un modulo (`usbcore`, `drm`, `virtio_net`). Altre volte una libreria veniva letta male (`libyuv`, `libdbus`, `libmenu-cache`) e Favilla o i file non partivano, anche se sul disco i file erano giusti.

Prima ho pensato a erofs, che era la novità del giorno. Poi alla cache delle istruzioni, ma il panic veniva anche con ext4 e con un solo processore. Alla fine ho fatto una prova diretta: `PROVA=integrita` mette nell'immagine l'impronta (md5) di tutte le 2080 librerie, programmi e moduli, e sulla macchina le ricalcola tre volte, l'ultima dopo aver svuotato la cache dei file.

| | file sbagliati, primo giro | secondo e terzo giro |
| --- | --- | --- |
| Mac, cache del disco automatica (com'era) | 15 e 8 | (macchine bloccate) |
| Mac, senza cache | 14 | 0 |
| Mac, cache esplicita (`.cached`), due macchine | 0 e 0 | 0 |
| QEMU ARM, sul Mac | 0 | 0 |

Il problema era nel mio programmino per il Mac. Con la cache del disco lasciata ad automatica, Virtualization.framework all'avvio ogni tanto dà a Linux dati sbagliati. Ora il disco usa la cache esplicita (`cachingMode: .cached`) e nelle prove non è più successo niente, né panic né librerie rotte. Erofs non c'entrava, e nemmeno Resurgo.

![Resurgo nella finestra sul Mac: Favilla su Wikipedia e i file, in italiano, con 5,5 GB liberi](foto/sul-mac.png)

## L'ora da internet

Sui PC vecchi la pila dell'orologio è spesso scarica: all'accensione la data è indietro di anni. Con la data sbagliata ogni sito HTTPS dice "Collegamento non sicuro", e si ferma anche il DNS cifrato, perché il certificato di Quad9 risulta non ancora valido.

Ora il servizio `resurgo-ora` (`build/sistema/resurgo-ora.initd`) fa girare `ntpd` di BusyBox, che c'era già nel sistema: 0 MB in più (openntpd sarebbe 130 KB, chrony 400 KB più le librerie). Prende l'ora da internet e la sposta di colpo anche di anni (chrony lo fa solo se glielo si dice, openntpd con `-s` solo all'avvio).

Il problema dell'uovo e della gallina: con l'ora sbagliata il DNS cifrato non risolve il nome del server dell'ora. Per questo i server sono quattro: `pool.ntp.org` per nome e tre per indirizzo, che non hanno bisogno del DNS (Cloudflare, `162.159.200.1` e `162.159.200.123`, e l'istituto italiano del tempo, `193.204.114.232`). In più `resurgo-dns`, che vede il cifrato non andare, passa intanto al DNS della rete, e anche così `pool.ntp.org` si risolve. Quando l'ora si sposta, `build/sistema/resurgo-ora` (lo script che `ntpd` chiama a ogni cambio e ogni 11 minuti) dice a unbound di riprovare subito Quad9 e a `resurgo-dns` di ricontrollare il cifrato al giro dopo, senza aspettare i suoi 5 minuti. Non ho toccato i controlli dei certificati di unbound: spegnerli avrebbe tolto il senso al DNS cifrato.

L'ora resta anche senza rete: lo script tocca un file, `/var/lib/resurgo/ora`, ogni 11 minuti e allo spegnimento. All'avvio, se l'orologio è più indietro della data di quel file, si riparte da quella. Un PC senza rete resta indietro solo del tempo in cui è stato spento. Quando l'ora arriva da internet la scrive anche nell'orologio del computer (`hwclock -w -u`).

In Impostazioni, Questo computer, la riga Ora dice se l'ora è stata presa da internet (`/run/resurgo-ora`).

Provato in un container Alpine aarch64: `ntpd` raggiunge i server per indirizzo e per nome, e uno che non si risolve non ferma gli altri; lo script con ogni evento di `ntpd` (stato giusto, file salvato, segnale a `resurgo-dns`), e il ritorno all'ora salvata (in un container non si può cambiare l'ora, quindi solo fino a `date -s`). `build/prova/ora.start` (`PROVA=ora`) porta l'orologio al 2015, prima con l'ora salvata e poi senza, e dice sulla seriale se l'ora torna giusta e se i nomi si risolvono.

Non provato: lo spostamento vero di anni (si vedrà con `PROVA=ora` nella macchina virtuale), un PC vero con la pila scarica, una rete che chiude la porta 123. Con Windows sullo stesso disco l'orologio del computer resta in UTC, come lo legge il kernel: Windows lo legge come ora locale e sbaglia di un'ora o due finché non prende l'ora da internet anche lui. NTP non è firmato: chi sta sulla stessa rete può spostare l'ora (NTS lo eviterebbe, ma vuole chrony).

## Aggiornamenti da internet

Finora `resurgo-aggiorna` installava un aggiornamento solo da una cartella (`sistema.img.zst`, `manifesto`, `manifesto.firma`). Ora `resurgo-scarica-aggiornamento` (`build/sistema/`) lo prende da internet e poi passa la cartella a `resurgo-aggiorna`, che rifà tutti i suoi controlli. Pesa 0 MB: uno script di 6 KB con `wget` di BusyBox, `openssl` e `zstd`, che nel sistema c'erano già.

Da dove: una base in `/etc/resurgo/aggiornamenti`, di serie i rilasci di GitHub del progetto (`https://github.com/wakephul/resurgo/releases/download`). Sotto la base:

- `aggiornamenti/manifesto-<arch>` e `manifesto-<arch>.firma`: l'indice, cioè il manifesto dell'ultima versione per quell'architettura, con la sua firma. Sta sempre nello stesso rilascio, `aggiornamenti`.
- `aggiornamento-<arch>-<versione>/sistema.img.zst`: il sistema, in un rilascio per versione e architettura, con accanto il manifesto e la firma.

L'ordine dei controlli:

1. Solo sul sistema installato (non da un file o dalla rete), e solo se non c'è già una versione pronta o in prova (`prova=1` in grubenv). Durante la prova il sistema libero tiene la versione a cui tornare: non va toccato.
2. Scarica l'indice (pochi byte) e controlla la firma con la chiave del sistema prima di leggerne una riga.
3. Architettura giusta, versione più nuova di quella in uso, versione non tra quelle che non partivano (`/var/lib/resurgo/fallite`): se no, non scarica niente.
4. Spazio libero in `/var`: quanto pesa il file compresso (la riga nuova `compresso=` del manifesto) più 100 MB.
5. Scarica in `/var/lib/resurgo/scaricati/<versione>/`, con `wget -c`: se la rete cade o il computer si spegne, riprende da dove era arrivato.
6. Scompatta e confronta lo sha256 con quello del manifesto firmato. Se non torna, cancella il file e lo riscarica al controllo dopo.
7. Passa la cartella a `resurgo-aggiorna`, che la scrive nel sistema non in uso e prepara grubenv: la versione nuova parte al prossimo riavvio, in prova con tre tentativi come sempre. Poi il file scaricato va via.

Il servizio `resurgo-aggiornamenti` lo fa una volta al giorno: cinque minuti dopo l'avvio, poi ogni ora guarda se l'ultimo indice arrivato ha più di un giorno. Un computer acceso un'ora al giorno controlla lo stesso. Senza rete o col server che non risponde riprova l'ora dopo. Gira con `nice 19` e `ionice` al minimo. In Impostazioni, Aggiornamenti, ci sono cosa sta facendo (`/run/resurgo-aggiornamenti`, con i MB scaricati), quando ha controllato l'ultima volta e il pulsante "Cerca aggiornamenti", che lo fa partire subito con `doas` e una regola per il comando esatto. Se il servizio sta già scaricando, il pulsante non fa partire un secondo scaricamento.

### Pubblicare una versione

Dopo `costruisci.sh`, `build/prepara-rilascio.sh out/aggiornamento-<arch>-<versione>` ricontrolla la firma con la chiave pubblica, prepara i file in `out/rilascio/` e scrive i comandi `gh` da dare. Prima va pubblicato il rilascio `aggiornamento-<arch>-<versione>` con i tre file, poi si sostituiscono `manifesto-<arch>` e `.firma` nel rilascio `aggiornamenti`: l'indice non deve mai indicare un file che non c'è. Non ho pubblicato niente.

### Come l'ho provato

Con `build/prova/scarica-aggiornamento.sh`, in un container Alpine 3.24 aarch64, con una chiave usa e getta (mai quella vera, di cui ho letto solo la pubblica per provare `prepara-rilascio.sh`), un sistema finto da 40 MB e `httpd` di BusyBox come server:

- indice firmato con un'altra chiave: scartato, il sistema non viene nemmeno chiesto;
- versione non più nuova, indice per un'altra architettura, versione che non partiva, aggiornamento già pronto o in prova: non scarica;
- file rovinato sul server: scaricato, sha256 diverso, cancellato;
- metà file già scaricata: il resto arriva con una richiesta parziale (risposta 206) e la cartella passa a `resurgo-aggiorna`;
- file scaricato tutto ma non ancora rinominato: va avanti senza riscaricare;
- poco spazio, server spento, due ricerche insieme: messaggi giusti, niente a metà;
- con il `resurgo-aggiorna` vero firma, architettura e versione passano, e si ferma alla partizione libera, che nel container non c'è;
- il giro di ogni giorno: un controllo solo, un altro quando l'ultimo è vecchio di più di un giorno o "nel futuro", a priorità 19.

Il pacchetto `resurgo-shell` si compila per aarch64.

Non provato: dentro Resurgo, cioè la scrittura vera nel sistema libero dopo lo scaricamento, il servizio sotto OpenRC e la pagina delle impostazioni a schermo; HTTPS verso GitHub con i suoi rinvii (`wget` di BusyBox li segue, ma non l'ho provato con un rilascio vero perché non ce ne sono); una rete a consumo, come il telefono usato da modem: Resurgo non la riconosce e scarica lo stesso.

## Cosa manca

- ~~Favilla non sa ancora scaricare file~~: fatto il 02/12/2026, vedi [modalita-web.md](modalita-web.md).
- ~~Gli aggiornamenti da internet~~: fatto il 03/12/2026, vedi sopra. Manca la prova dentro Resurgo con un rilascio vero su GitHub, e non si riconoscono le reti a consumo.
- Un controllo della partizione AVVIO (FAT) all'avvio, per il caso raro della corrente che manca durante un aggiornamento.
- Le altre lingue, quando si potrà scegliere.
- ~~I video senza WebKit~~: fatto il 03/12/2026, Favilla li apre in mpv (programma Video dai siti), vedi [modalita-web.md](modalita-web.md). Manca la prova dentro Resurgo e su un PC vero, con la decodifica della scheda video.
- ~~L'ora giusta sui PC con la pila dell'orologio scarica~~: fatto il 03/12/2026, vedi sopra. Manca la prova vera con `PROVA=ora`, e con Windows sullo stesso disco l'orologio del computer resta in UTC.
- Gli scatti nella finestra del Mac non li ho misurati da fuori: dentro Resurgo il processore è quasi fermo.
