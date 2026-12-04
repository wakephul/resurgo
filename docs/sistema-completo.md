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
- **Italiano**: i programmi nostri erano già in italiano, quelli degli altri (GTK, pcmanfm, i menu di WebKit) no. Ora c'è `LANG=it_IT.UTF-8` e ci sono le loro traduzioni. Tengo solo l'italiano: tutte le lingue sono 40 MB, l'italiano mezzo MB. (Ora anche le altre lingue che si possono scegliere: vedi [Le lingue](#le-lingue).)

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

L'ora resta anche senza rete: lo script tocca un file, `/var/lib/resurgo/ora`, ogni 11 minuti e allo spegnimento. All'avvio, se l'orologio è più indietro della data di quel file, si riparte da quella. Un PC senza rete resta indietro solo del tempo in cui è stato spento. Quando l'ora arriva da internet la scrive anche nell'orologio del computer (`hwclock -w`, in UTC o in ora locale: vedi sotto).

In Impostazioni, Questo computer, la riga Ora dice se l'ora è stata presa da internet (`/run/resurgo-ora`). Se dopo averla presa `ntpd` resta senza server (il portatile si stacca dal Wi-Fi) lo stato diventa `persa` e la riga dice "presa da internet, ora il computer non è collegato" invece di "non ancora presa". Provato lanciando lo script in un contenitore alpine:3.24 arm64 con la sequenza di eventi di `ntpd` (unsync, periodic con strato 16 e con strato buono); non provato con un vero `ntpd` che perde la rete.

Provato in un container Alpine aarch64: `ntpd` raggiunge i server per indirizzo e per nome, e uno che non si risolve non ferma gli altri; lo script con ogni evento di `ntpd` (stato giusto, file salvato, segnale a `resurgo-dns`), e il ritorno all'ora salvata (in un container non si può cambiare l'ora, quindi solo fino a `date -s`). `build/prova/ora.start` (`PROVA=ora`) porta l'orologio al 2015, prima con l'ora salvata e poi senza, e dice sulla seriale se l'ora torna giusta e se i nomi si risolvono.

Non provato: lo spostamento vero di anni (si vedrà con `PROVA=ora` nella macchina virtuale), un PC vero con la pila scarica, una rete che chiude la porta 123. NTP non è firmato: chi sta sulla stessa rete può spostare l'ora (NTS lo eviterebbe, ma vuole chrony).

### Il fuso orario e l'orologio con Windows

Prima nel sistema non c'era nessun fuso: il pannello e i programmi segnavano l'ora di Greenwich, in Italia una o due ore indietro. Ora il fuso viene dalla lingua scelta, come regola POSIX nella variabile `TZ`, senza tzdata (0 MB): italiano, francese, spagnolo e tedesco `CET-1CEST,M3.5.0,M10.5.0/3` (Europa centrale), portoghese `WET0WEST,M3.5.0/1,M10.5.0` (Lisbona), inglese `GMT0BST,M3.5.0/1,M10.5.0` (Londra). La regola sta in un posto solo, `resurgo-ora fuso [lingua]`; la sessione (`sessione.sh`) la mette in `TZ` a ogni accesso, insieme a `LANG`. Sia musl sia GLib (l'orologio del pannello, `g_date_time_new_now_local`) leggono la regola da soli, cambio dell'ora legale compreso. Anche ICU, che WebKit usa per l'ora di JavaScript: con queste regole sceglie `CET`, `WET` e `Europe/London`, con l'ora legale.

Windows tiene l'orologio del computer in ora locale, Linux in UTC. Se l'installatore mette Resurgo accanto a Windows scrive `windows=` o `windows_efi=` in grubenv: `resurgo-ora` lo legge da `/avvio/grub/grubenv` e allora tiene anche lui l'orologio in ora locale, così Windows non sbaglia. All'avvio il kernel l'ha letto come UTC: `resurgo-ora riprendi` lo rilegge con `hwclock -s -l`, che dice anche al kernel il fuso (come il servizio `hwclock` di OpenRC). Serve perché il kernel di Alpine (`CONFIG_RTC_SYSTOHC`) scrive da solo l'orologio ogni 11 minuti quando `ntpd` gli dice che l'ora è giusta: con il fuso detto lo scrive in ora locale. Quando l'ora arriva da internet lo script scrive con `hwclock -w -l` e ridice il fuso al kernel (`hwclock --systz -l`), che cambia con l'ora legale. Senza Windows non cambia niente: UTC come prima. Non ho toccato il registro di Windows (`RealTimeIsUniversal`): è più delicato, e Windows con quella chiave ha avuto problemi. 0 MB e niente processi in più (un `awk` all'accesso quando la lingua non è scelta).

Provato in un container alpine:3.24 arm64: il fuso per ogni lingua; `date` di musl e un programmino GLib con `TZ` (gennaio 13:00 CET, luglio 14:00 CEST per le 12 UTC, e i due cambi dell'ora legale del 2026 al secondo giusto); ICU (un programmino con `ucal_getDefaultTimeZone`: 14 in luglio per le 12 UTC con la regola italiana); `sessione.sh` con la lingua dell'utente in portoghese (`TZ` di Lisbona); `resurgo-ora` con un `hwclock` finto, senza grubenv (`-w -u` come prima), con `windows_efi` e con `windows` (`-s -l` all'avvio, `--systz -l` e `-w -l` a ogni ora presa, col `TZ` della lingua dell'utente 1000). `build/prova/orologio.start` (`PROVA=orologio`) finge Windows in grubenv, riavvia il servizio e dice sulla seriale l'ora del sistema e quella dell'orologio, poi toglie la finta e rifà lo stesso. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: un `hwclock` vero (nel container non c'è l'orologio), un PC vero con Windows, l'ora dentro Favilla e Firefox a schermo. Limiti: un fuso per lingua, niente scelta nelle impostazioni (Canarie, Azzorre, chi usa l'inglese fuori dal Regno Unito); Windows su un altro disco non si vede e l'orologio resta in UTC; dalla chiavetta (`resurgo.vivo`) non si sa se sotto c'è Windows, e il kernel scrive l'orologio in UTC appena `ntpd` prende l'ora, quindi Windows dopo un avvio dalla chiavetta può sbagliare di un'ora o due finché non la riprende da internet. I servizi di root, a parte `resurgo-ora`, e il registro di sistema restano in UTC.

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
6. Scompatta e confronta lo sha256 con quello del manifesto firmato. Se non torna, cancella il file e lo riscarica l'ora dopo.
7. Passa la cartella a `resurgo-aggiorna`, che la scrive nel sistema non in uso e prepara grubenv: la versione nuova parte al prossimo riavvio, in prova con tre tentativi come sempre. Poi il file scaricato va via.

Il servizio `resurgo-aggiornamenti` lo fa una volta al giorno: cinque minuti dopo l'avvio, poi ogni ora guarda se l'ultimo controllo finito ha più di un giorno. Un controllo è finito quando non c'è niente da scaricare o quando il file è arrivato intero e giusto. Un computer acceso un'ora al giorno controlla lo stesso. Senza rete, col server che non risponde, con lo scaricamento interrotto (rete caduta, computer spento) o arrivato rovinato riprova l'ora dopo, anche dopo un riavvio; se è `resurgo-aggiorna` a non riuscire riprova il giorno dopo, senza riscaricare, perché ogni prova riscrive tutto il sistema libero. Gira con `nice 19` e `ionice` al minimo. In Impostazioni, Aggiornamenti, ci sono cosa sta facendo (`/run/resurgo-aggiornamenti`, con i MB scaricati), quando ha controllato l'ultima volta e il pulsante "Cerca aggiornamenti", che lo fa partire subito con `doas` e una regola per il comando esatto. Se il servizio sta già scaricando, il pulsante non fa partire un secondo scaricamento.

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
- quando conta il controllo (`/var/lib/resurgo/ultimo-controllo`): segnato con "versione più nuova", "versione che non partiva", file scaricato e passato a `resurgo-aggiorna` (anche se poi non riesce); non segnato con indice non firmato, altra architettura, file rovinato, poco spazio, server spento, quindi l'ora dopo riprova. Lo scaricamento interrotto a metà esce prima del punto in cui il controllo si segna, ma non l'ho provato staccando la rete davvero.

Il pacchetto `resurgo-shell` si compila per aarch64.

Non provato: dentro Resurgo, cioè la scrittura vera nel sistema libero dopo lo scaricamento, il servizio sotto OpenRC e la pagina delle impostazioni a schermo; HTTPS verso GitHub con i suoi rinvii (`wget` di BusyBox li segue, ma non l'ho provato con un rilascio vero perché non ce ne sono); una rete a consumo, come il telefono usato da modem: Resurgo non la riconosce e scarica lo stesso.

## Audio e Bluetooth

Fino a qui Resurgo era muto: c'erano i driver del kernel ma nessun programma per il suono, e a Favilla mancava anche `autoaudiosink` di GStreamer, con cui WebKit suona.

**Suono.** PipeWire, WirePlumber (sceglie le uscite) e pipewire-pulse (per i programmi che parlano PulseAudio: Favilla, Firefox, le app di Flathub). Partono con la sessione, dall'autostart di labwc (`shell/labwc/autostart`): prima `pipewire`, poi, appena c'è il suo socket in `$XDG_RUNTIME_DIR`, gli altri due. L'utente è già nel gruppo `audio`, che basta per `/dev/snd`. Ci sono anche `pipewire-alsa` (i programmi solo ALSA passano da PipeWire) e `alsa-ucm-conf`. Le schede HDA di Intel non vogliono firmware; tengo invece i firmware Intel per l'audio dei Bay Trail, Cherry Trail e Broadwell (`fw_sst_*`, `IntcSST2.bin`, `catpt`), che prima venivano cancellati.

Memoria, misurata in un container aarch64 con l'uscita finta (Pss, cioè le librerie condivise divise tra chi le usa): pipewire 2,9 MB, wireplumber 8,1 MB, pipewire-pulse 2,6 MB, circa 14 MB in tutto. Col pacchetto di Alpine wireplumber arrivava a 57 MB, perché caricava libcamera e con lei la grafica (LLVM). Per questo `costruisci.sh` toglie da PipeWire le telecamere (libcamera e v4l2: il kernel non ha i driver delle webcam) e l'audio in rete (roc). Con 14 MB anche un PC da 512 MB può avere PipeWire, quindi niente ALSA da solo.

Per Favilla: WebKit usa `autoaudiosink`, che sta in `gst-plugins-good`. Del pacchetto restano `autodetect`, `pulseaudio` (pulsesink, verso pipewire-pulse) e quelli che servono ad aprire l'audio delle pagine: `isomp4` (mp4, m4a), `matroska` (webm, mkv), `audioparsers`, `mpg123` (mp3), `wavparse`, `id3demux` e `icydemux` (le radio), circa 1,4 MB. L'AAC lo decodifica `faad`, che sta in gst-plugins-bad, e Ogg, Vorbis e Opus stanno in gst-plugins-base. Gli altri plugin e le librerie che usavano solo loro (libvpx, libtag, wavpack e altre) vanno via con la potatura che c'era già.

**Volume.** Nel pannello, accanto alla rete, c'è l'altoparlante (`shell/pannello.c`): il clic apre una finestrella col cursore del volume e "Muto", che si chiude con Esc, uscendo col puntatore o con un altro clic sull'altoparlante. Il volume è quello dell'uscita in uso, letto e cambiato con `wpctl`; se PipeWire non risponde l'altoparlante non c'è. I tasti del volume e del muto (`XF86AudioRaiseVolume`, `XF86AudioLowerVolume`, `XF86AudioMute` in `shell/labwc/rc.xml`) chiamano `wpctl` e poi mandano SIGUSR2 al pannello, che rilegge il volume.

**Bluetooth.** bluez, col pezzo bluetooth di PipeWire (`pipewire-spa-bluez`) per le cuffie. Il servizio `bluetooth` non sta in nessun runlevel: una regola di udev lo fa partire quando compare un adattatore (hotplug di OpenRC, `rc_hotplug="bluetooth"` in `/etc/rc.conf`); se l'adattatore si vede già all'inizio dell'avvio, OpenRC lo fa partire nel runlevel dopo. Senza adattatore bluetoothd non gira e non occupa memoria. Tengo i firmware Intel del bluetooth delle schede 7260, 7265, 8260 e 8265 (`ibt-*`), quelli Atheros (AR3011 con `ath3k-1.fw`, AR3012 con `ar3k/`) e quelli Realtek (`rtl_bt/`, senza i chip dal 2018 in poi): circa 1 MB in più sugli x86. Di `linux-firmware-other` resta solo `ath3k-1.fw`.

In Impostazioni c'è la pagina Bluetooth (`shell/impostazioni.c`), che usa `bluetoothctl` come utente (le regole di D-Bus di bluez lo permettono a tutti): accendere, cercare per 10 secondi, e per ogni dispositivo Accoppia (pair, trust, connect), Collega, Scollega, Dimentica. Appena delle cuffie si collegano diventano l'uscita del suono (`pactl set-default-sink`). I dispositivi senza nome e non accoppiati non si mostrano.

Pesa circa 27 MB nella radice prima della compressione (misurati in un container sopra webkit e gtk: 47 MB senza le potature), di cui una decina per bluez e il suo pezzo di PipeWire; compressi in erofs dovrebbero essere 12-15 MB. Il firmware tenuto in più è 1,5 MB.

### Come l'ho provato

- In un container Alpine 3.24 aarch64: PipeWire, WirePlumber e pipewire-pulse partono e vedono l'uscita finta; `wpctl get-volume` e `set-volume` funzionano; con `gst-plugins-good` potato `autoaudiosink` di GStreamer suona verso PipeWire (lo stream compare in `wpctl status`). Con la stessa potatura, `uridecodebin` apre un mp3 (con tag id3), un m4a (AAC), un webm (Opus) e un wav e li manda a `pulsesink` verso PipeWire. In un container x86_64 la potatura dei firmware bluetooth lascia `ath3k-1.fw`, `ar3k/` e `rtl_bt/` senza i chip nuovi (1 MB).
- labwc senza schermo (headless) con `resurgo-shell` compilato: l'autostart fa partire i tre programmi (wireplumber un decimo di secondo dopo pipewire), l'altoparlante compare nel pannello, il clic apre la finestrella col volume giusto (screenshot con `grim`), il pannello resta vivo col SIGUSR2. La pagina Bluetooth senza adattatore dice che il computer non ha il Bluetooth.
- OpenRC in un container: `IN_HOTPLUG=1 /etc/init.d/bluetooth start` con `rc_hotplug="bluetooth"` durante sysinit segna il servizio come hotplugged, da far partire nel runlevel dopo.
- I comandi dei pulsanti Bluetooth (accoppia, poi l'uscita del suono sulle cuffie; accoppiamento fallito) con `bluetoothctl` e `pactl` finti.
- `resurgo-shell` si compila per aarch64.
- `build/prova/audio.start` (`PROVA=audio`) dice sulla seriale se i tre programmi girano per l'utente, quanta memoria usano, le uscite, i plugin di GStreamer e lo stato del bluetooth.

Non provato: il suono vero su una scheda audio (HDA o le altre), su un PC o nella macchina virtuale; la pagina Bluetooth con un adattatore vero (elenco, accoppiamento, cuffie che diventano l'uscita del suono); la regola di udev su un computer vero; il suono in Favilla dentro Resurgo; l'immagine intera non l'ho costruita, quindi i MB sono misurati in un container e non sull'immagine. L'agente di `bluetoothctl` è NoInputNoOutput: cuffie, casse e mouse vanno, le tastiere che chiedono di scrivere un codice no. Il firmware bluetooth Broadcom dei portatili (BCM20702) non c'è: i suoi file `.hcd` non sono in linux-firmware; gli adattatori Atheros e Realtek con firmware non li ho provati su un computer vero. Le pagine vere con audio in Favilla non le ho provate, solo i file di prova. La finestrella del volume non si chiude cliccando altrove se il puntatore non ci è mai entrato.

## Stampanti

Per stampare servono CUPS, i suoi filtri, Ghostscript e Avahi, che trova le stampanti in rete. Misurati con `apk add --simulate` in un container Alpine 3.24 sopra GTK e WebKit: 82 MB su x86_64, 87 su aarch64. Troppi per l'immagine, che è già il doppio dei 300 MB voluti, quindi stanno nel catalogo dei programmi:

- **Stampanti** (`cups cups-client cups-filters ghostscript avahi avahi-tools`, circa 85 MB): le stampanti in rete di questi anni, che vanno senza driver (IPP Everywhere, AirPrint).
- **Driver per stampanti vecchie** (in più `gutenprint-cups hplip splix brlaser`, circa 205 MB in tutto): Gutenprint da solo sono 70 MB e HPLIP 49, perché si porta dietro Python. foo2zjs in Alpine non c'è.

Nell'immagine c'è solo `resurgo-stampanti` (8 KB), il servizio che lo chiama all'avvio e le regole di doas. Il pezzo di GTK che fa vedere le stampanti di CUPS nella finestra di stampa (`libprintbackend-cups.so`) c'era già, dentro `gtk+3.0`, con `cups-libs`: Favilla e gli altri programmi GTK vedono le stampanti appena CUPS gira.

**La pagina Stampanti** nelle Impostazioni. Senza il programma dice cosa serve e ha "Installa Stampanti", che apre la pagina Programmi e lo installa lì, con la barra. Poi mostra le stampanti aggiunte, ognuna con "Stampa una pagina di prova" (`lp` come utente, con la pagina di prova di CUPS), e "Cerca stampanti": le trovate hanno "Aggiungi". Cerca e Aggiungi passano da `doas` con una regola per ogni comando esatto (`trova`, `aggiungi`, `spegni`); l'indirizzo scelto arriva allo script sullo standard input, e lo script lo accetta solo se è tra quelli che ha appena trovato lui.

**Come le trova e le aggiunge** (`build/sistema/resurgo-stampanti`):
- In rete: `avahi-browse` per 8 secondi sulle stampanti IPP. musl non sa risolvere i nomi `.local` (non c'è nss-mdns), e con l'indirizzo che dava CUPS (`ipps://Nome._ipps._tcp.local/`) la stampa restava ferma su "Unable to locate printer". Per questo si aggiungono con l'indirizzo IP visto da Avahi (`ipp://192.168.1.20:631/ipp/print`), con `lpadmin -m everywhere`, e se non va col driver generico di cups-filters (`driverless:`). Se il router dà un altro indirizzo alla stampante, Cerca la ritrova e Aggiungi aggiorna la stessa coda.
- Con il cavo USB: `lpinfo` e il driver per quel modello (`lpinfo --device-id`, il primo che va bene). Se non c'è, la pagina dice di installare Driver per stampanti vecchie.
- La prima stampante aggiunta diventa quella predefinita. Le stampanti non si condividono in rete (`printer-is-shared=false`).

**Memoria.** CUPS e Avahi non sono in nessun runlevel. Partono quando si preme Cerca stampanti; se alla chiusura delle Impostazioni non è stata aggiunta nessuna stampante, si spengono di nuovo. Dopo la prima stampante aggiunta partono a ogni avvio (servizio `resurgo-stampanti`). In un container aarch64: cupsd 4,9 MB, avahi-daemon 2,5 MB (RSS).

**Dove sta la configurazione.** `/etc` è in sola lettura: la prima volta lo script copia `/etc/cups` del pacchetto in `/var/lib/resurgo/stampanti/cups` e la monta sopra `/etc/cups`. Un file `.resurgo` dice se il montaggio si vede ancora: un programma installato dopo rimonta `/etc` e lo nasconde, e allora lo script rimonta. Alpine lascia amministrare CUPS solo al gruppo `lpadmin`, dove root non è (e `/etc/group` non si cambia): senza, `lpinfo` e `lpadmin` rispondevano Forbidden anche a root, quindi nella copia `SystemGroup` ha anche `root`. Le cartelle di CUPS in `/var` le crea lo script, perché `resurgo-programmi` toglie `/var` dallo strato.

### Come l'ho provato

- In un container Alpine 3.24 aarch64 con OpenRC, `/etc/cups` in sola lettura e una stampante finta IPP Everywhere (`ippeveprinter`, annunciata con Avahi, col nome "Prova Ufficio"): `trova` senza stampanti non trova niente; con la stampante la trova in 9 secondi, col nome giusto e l'indirizzo IP; `aggiungi` con un indirizzo inventato o vuoto rifiuta; con quello trovato aggiunge la coda `Prova_Ufficio` con IPP Everywhere e la fa predefinita; `lp` come utente qualsiasi manda la pagina di prova, e il lavoro finisce tra i completati; dopo, `trova` non la mostra più. `spegni` lascia accesi CUPS e Avahi se c'è una stampante, e li spegne se non c'è; `avvio` non accende niente senza stampanti, e con una stampante rimonta la configurazione e accende tutto.
- `doas` con le regole dei comandi esatti, come utente del gruppo `resurgo`: `aggiungi` con l'indirizzo sullo standard input passa, `avvio` e `aggiungi` con un argomento in più no.
- `lpinfo --device-id` coi driver installati trova Brother HL-2030 (brlaser) ed Epson Stylus Photo R220 (Gutenprint); senza driver non trova niente; la Samsung ML-1610 non la trova nemmeno con splix.
- `resurgo-shell` (pagina Stampanti) si compila per aarch64 senza avvisi.

Le righe degli elenchi Stampanti e Bluetooth restavano vuote (niente nome né pulsanti): gli elenchi hanno no_show_all e `gtk_widget_show_all` su di loro non scende nelle righe; ora ogni riga si mostra prima di entrare nell'elenco. Solo compilato: la prova in Xvfb non è arrivata in fondo (il container si è fermato installando gtk).

Non provato: la pagina Stampanti a schermo (né in labwc né nella macchina virtuale); una stampante vera, in rete o USB; la finestra di stampa di Favilla con CUPS acceso; l'installazione dal catalogo dentro Resurgo (lo strato dei programmi con cups, il gruppo `lpadmin` creato nello strato, gli script di OpenRC di cups e avahi); x86 e x86_64 (solo la simulazione di apk). Le stampanti di rete senza IPP (JetDirect, LPD), cioè quelle vecchie in rete, non si trovano; le USB che vanno solo con IPP Everywhere vorrebbero ipp-usb, che Alpine non ha; non si toglie una stampante dalla pagina (solo con `lpadmin -x` dal terminale).

## Testo grande e contrasto alto

Per chi vede poco, nelle Impostazioni, pagina Aspetto, sotto lo sfondo: **Testo** (Normale, Grande, Molto grande) e **Contrasto** (Normale, Contrasto alto). Le scelte vanno in `~/.config/resurgo/aspetto` (`testo=` e `contrasto=`, accanto a stile e modo) e le applica `resurgo-aspetto`, che ora cambia una riga del file senza cancellare le altre.

- **Testo**: `text-scaling-factor` di gsettings a 1,25 o 1,5. Non c'è dconf, quindi la sessione usa `GSETTINGS_BACKEND=keyfile` (in `labwc/environment`): le scelte stanno in `~/.config/glib-2.0/settings/keyfile`, GTK guarda il file e tutte le finestre GTK ingrandiscono il testo subito. Nel tema le misure dei caratteri sono passate da px a pt, perché i px non crescono. I titoli delle finestre di labwc passano da 10 a 12 o 15 (un `rc.xml` della persona, rifatto da quello di sistema, come per lo stile mac). Il terminale (foot) passa a 10 o 12, dalle prossime finestre. Favilla ingrandisce le pagine del 25 o del 50 per cento, anche quelle aperte: guarda il file.
- **Contrasto alto**: un `~/.config/gtk-3.0/gtk.css` che prende `/usr/share/resurgo/contrasto.css`. Ridefinisce i colori del tema (testo nero, note quasi nere, linee più scure, rosso del marchio un po' più scuro) e ingrossa i bordi di campi, menu, barra e scelte. Per labwc un `themerc-override`: la finestra attiva ha la barra rossa col titolo bianco, le altre bianche col titolo nero, bordi di 2 px. Nel terminale fondo nero e testo bianco. GTK legge il `gtk.css` della persona solo quando parte: dentro le finestre già aperte vale dalle prossime finestre; la barra cambia subito perché riparte.
- I file che scrive `resurgo-aspetto` hanno "resurgo-aspetto" nella prima riga: solo quelli si rifanno o si tolgono. Un `gtk.css` o un `foot.ini` fatto dalla persona resta com'è.
- Il bordo del campo con il cursore era rosso fuori e blu dentro (Adwaita): ora è rosso tutto.

**Margini ed etichette.** La barra (windows e mac) ha 6 px a sinistra in più: la r non sta più a 3 o 4 px dal bordo dello schermo. Nel lanciatore del modo solo internet i nomi vanno su due righe invece di essere tagliati ("Favilla Browser", "Aggiungi un sito"). Nell'installatore l'icona del disco ha la sua aria come il testo. In Favilla la riga dell'indirizzo ha 10 px anche a destra, e la nuova scheda ha il campo con gli angoli normali (non più a pillola) e i nomi delle app centrati e a capo. Impostazioni, Programmi e benvenuto avevano già 20-24 px attorno: non li ho toccati.

**Icone delle app web.** Documenti e Dizionario avevano la stessa D, Mappe e Meteo la stessa M: ora Meteo ha un sole e Dizionario "Az".

Nell'immagine: due file da 2 KB in `/usr/share/resurgo`. Memoria: niente di nuovo che resti acceso.

### Come l'ho provato

- `resurgo-aspetto` in un container Alpine 3.24 aarch64 con glib e gsettings-desktop-schemas: `testo grande` scrive la riga senza toccare stile e modo, mette 1,25 nel keyfile di gsettings, fa `rc.xml` coi caratteri a 12 e `foot.ini` a 10; `mac web` dopo tiene `testo=grande` e i pulsanti a sinistra; `contrasto si` scrive `gtk.css`, `themerc-override` e i colori di foot; `testo normale`, `windows completo` e `contrasto no` tolgono tutti i file; un `foot.ini` della persona non si tocca; un valore strano (`testo enorme`) non si scrive.
- Il tema e `contrasto.css` (preso con `@import` come nel `gtk.css` della persona) letti da GTK 3 con Xvfb in un container: nessun errore di lettura, e il colore di una `.nota` passa da #5E5E5E a #1F1F1F, quindi i colori ridefiniti sopra valgono anche per le regole del tema.
- Le icone di Meteo e Dizionario disegnate con rsvg-convert e guardate.
- `resurgo-shell` (r30) e `favilla` (r17) si compilano per aarch64.

Non provato: l'immagine non l'ho rifatta, quindi non ho visto con `ls` che `usr/share/locale/en/LC_MESSAGES` contenga `resurgo.mo` e `favilla.mo` (prima la pulizia li cancellava e in inglese restava tutto in italiano). Niente a schermo, né in labwc né nella macchina virtuale. In particolare non ho visto GTK cambiare il testo subito col keyfile di gsettings, labwc rileggere `themerc-override`, le scelte a tre nella pagina Aspetto su uno schermo da 1024x600, lo zoom di Favilla (WebKit potrebbe già ingrandire il testo per conto suo: allora sarebbe ingrandito due volte), i nomi su due righe nel lanciatore. I programmi non GTK (Firefox dal catalogo, LibreOffice) non seguono né il testo né il contrasto.

## Sospensione sui portatili

Prima Resurgo non sospendeva mai: chiudendo il coperchio il portatile restava acceso, e il tasto di accensione non faceva niente.

**Cosa ho scelto.** `acpid` di BusyBox, che è già nel sistema (con il suo script di OpenRC in `busybox-openrc`): 0 MB in più. Legge gli eventi del coperchio e del tasto di accensione da `/dev/input` e chiama `/etc/acpi/LID/00000080` e `/etc/acpi/PWRF/00000080`, che ora chiamano `resurgo-sospendi` (`build/sistema/resurgo-sospendi`). L'alternativa era elogind (1 MB, più PAM, `shadow` e una seconda gestione delle sessioni accanto a seatd): avrebbe dato `HandleLidSwitch` e il blocco della sospensione per i programmi, ma qui non serve. L'acpid "vero" (pacchetto `acpid`, 200 KB) fa le stesse cose di quello di BusyBox.

- **Coperchio chiuso**: fa quello scelto nelle Impostazioni (Sospendi, Spegni, Non fare niente; senza scelta Sospendi). Con uno schermo esterno collegato non fa niente (un connettore in `/sys/class/drm` collegato che non sia eDP, LVDS o DSI). Se nel frattempo il coperchio è già riaperto non fa niente: copre anche l'evento rimasto in coda durante la sospensione.
- **Tasto di accensione**: col desktop acceso labwc lo vede come `XF86PowerOff` e apre il menu del pannello, che ha Spegni, Riavvia e ora Sospendi; `resurgo-sospendi tasto` allora non fa niente. Senza desktop spegne, come faceva lo script di BusyBox.
- **Sospendi** nel menu (anche nel modo solo internet) e il tasto di sospensione (`XF86Sleep`) chiamano `doas -n /usr/sbin/resurgo-sospendi`, con una regola che lo permette solo senza argomenti. Il pulsante c'è solo se il kernel sa sospendere (`mem` o `freeze` in `/sys/power/state`), quindi anche sui fissi.
- **Come sospende**: scrive `mem` in `/sys/power/state`, cioè il modo scelto dal kernel in `/sys/power/mem_sleep` (deep, S3, sui PC di quegli anni; s2idle dove deep non c'è); `freeze` se `mem` manca. Non sospende durante un'installazione o un aggiornamento (`resurgo-installa-disco`, `resurgo-aggiorna`) né col sistema preso dalla rete (nbd). Un blocco con `flock` evita due sospensioni insieme (coperchio e pannello) e resta per 20 secondi dopo il risveglio.
- **Al risveglio**: `resurgo-ora` riparte, così ntpd ricontrolla l'ora da internet (il kernel l'ha già ripresa dall'orologio del computer). Se dopo 20 secondi non c'è nessuna rete, iwd riparte. PipeWire, labwc e il pannello non hanno bisogno di niente: il pannello rilegge ora, rete e batteria ogni 10 secondi. Il blocco dello schermo al risveglio si sceglie nelle Impostazioni: vedi [Password e blocco dello schermo](#password-e-blocco-dello-schermo).
- **Dopo i minuti senza usarlo, a batteria**: il pannello chiede a labwc di essere avvisato quando nessuno tocca tastiera e mouse (protocollo `ext-idle-notify-v1`, che labwc 0.20 ha e che rispetta i programmi che chiedono di restare svegli). Se in quel momento il portatile va a batteria e non sta suonando niente (`/proc/asound/.../status` in RUNNING, cioè PipeWire che suona), sospende; le cuffie bluetooth non passano da lì, quindi con quelle si sospende anche mentre suona (lo dice anche la nota nelle impostazioni); altrimenti riprova ogni minuto finché nessuno lo tocca. swayidle avrebbe fatto lo stesso con 66 KB più libelogind (580 KB) e un processo in più; nel pannello sono una sessantina di righe.
- **Luce dello schermo**: i tasti `XF86MonBrightnessUp` e `Down` chiamano `resurgo-luce su|giu` (nella shell), che cambia di un decimo `/sys/class/backlight/*/brightness`, preferendo l'interfaccia del BIOS (firmware), poi platform, poi quella del driver video, e non scende mai a zero. Una regola di udev (`90-resurgo-luce.rules`) rende il file scrivibile al gruppo `video`. brightnessctl sarebbe stato 65 KB e vuole logind o la stessa regola.

**Impostazioni, pagina Batteria e coperchio.** C'è solo sui portatili (coperchio in `/proc/acpi/button/lid` o una batteria del computer, non quella di un mouse senza fili). Due domande, con le scelte a pulsanti come nella pagina Aspetto: "Quando chiudi il coperchio" (Sospendi, Spegni, Non fare niente) e "Se non lo usi, a batteria" (dopo 15 minuti, dopo 30 minuti, Mai). Le scelte vanno in `~/.config/resurgo/energia` (`coperchio=` e `inattivo=`): la prima la legge `resurgo-sospendi`, la seconda il pannello, che la rilegge ogni 10 secondi. Sotto, una nota: con lo schermo esterno il coperchio non fa niente, e sui computer che non si risvegliano bene conviene Spegni o Non fare niente. Mantice non spegne la sospensione da solo: non c'è un elenco affidabile dei portatili che si risvegliano male, e non me lo invento.

Nell'immagine: `resurgo-sospendi` (4 KB), `resurgo-luce` (1 KB), due script di acpid, una regola di doas e una di udev; il pacchetto `resurgo-shell` passa da 263 a 267 KB. In tutto meno di 0,01 MB. Memoria: acpid, circa 100 KB (stima, non misurata).

### Come l'ho provato

- `resurgo-sospendi` con `RESURGO_PROVA=1` in un container Alpine 3.24 aarch64, con un `/sys/power` finto: coperchio senza scelte e con Sospendi sospende con `mem`, con solo `freeze` usa `freeze`, Spegni spegne, Non fare niente non fa niente; senza `/sys/power/state` dice che il computer non sa sospendersi; col tasto di accensione senza labwc spegne; con `resurgo-installa-disco` acceso non sospende (con un programma di nome simile sì); col blocco già preso non fa niente; un argomento sconosciuto esce con l'uso.
- `resurgo-luce` con un `/sys/class/backlight` finto (acpi_video0 firmware a 7 passi e intel_backlight raw): sceglie quello del BIOS, si ferma al massimo e a 1, senza quello del BIOS usa l'altro.
- labwc 0.20 senza schermo (headless) in un container, col pannello compilato e `inattivo=1`: il pannello prende `ext_idle_notifier_v1`, chiede l'avviso dopo 60 secondi e dopo 60 secondi arriva `idled`; cambiando il file a `inattivo=0` l'avviso si toglie entro 10 secondi, e il pannello resta vivo. Nel container non c'è batteria, quindi non ha chiamato `resurgo-sospendi`.
- `resurgo-shell` (r34) si compila per aarch64; pannello e impostazioni anche con `-Wall -Wextra` senza avvisi nuovi.
- `build/prova/sospensione.start` (`PROVA=sospensione`): dice sulla seriale se acpid gira, quali `/dev/input/event*` legge, gli script di acpid, `/sys/power/state` e `mem_sleep`, cosa farebbero il coperchio (senza scelte e con le tre scelte) e il tasto di accensione passando dagli script di acpid, poi sospende davvero per 10 secondi con la sveglia dell'orologio (`wakealarm`, come fa rtcwake, che in BusyBox non c'è e in util-linux pesa 6 MB) e dice se dopo ci sono rete, PipeWire, WirePlumber, pannello e ora. Non l'ho ancora fatta girare: l'immagine la costruisce la tappa finale.

Non provato: niente su un portatile vero, quindi né un coperchio vero, né il tasto di accensione che arriva a labwc come `XF86PowerOff` (e che acpid lo veda insieme a labwc), né il risveglio da S3 di wi-fi, audio e schermo. La pagina Batteria e coperchio non l'ho vista a schermo (nel container non c'è batteria, quindi non compare). acpid di BusyBox apre i `/dev/input/event*` solo quando parte e si ferma al primo numero che manca: una tastiera USB attaccata dopo non la guarda, ma coperchio e tasto di accensione ci sono già all'avvio. Su qualche portatile il kernel cambia la luce da solo col tasto (acpi_video), e allora `resurgo-luce` la sposta di due passi. Al risveglio `resurgo-sospendi` fa rinnovare l'indirizzo della rete via cavo (vedi Rete via cavo). Il pannello sospende anche mentre si guarda un video muto o si legge, se nessuno tocca niente per i minuti scelti e il programma non chiede di restare sveglio.

## Le lingue

Resurgo parla italiano, inglese, francese, spagnolo, tedesco e portoghese (del Portogallo). Il codice resta in italiano: le altre lingue sono traduzioni.

**Dove si sceglie.** Nel benvenuto, per prima cosa, una tendina con i nomi delle lingue scritti nella loro lingua (Italiano, English, Français, Español, Deutsch, Português): la finestra si rifà subito nella lingua scelta, e con Inizia il desktop riparte (labwc esce, tty1 rientra da solo) e arriva tutto in quella lingua; una riga lo dice prima. Nelle Impostazioni, pagina Aspetto, in cima, la stessa tendina: vale dal prossimo avvio, e la frase che lo dice è nella lingua scelta. Nell'installatore la tendina sta in basso a sinistra finché non si comincia a scrivere sul disco: la finestra riparte subito in quella lingua.

**Come funziona.** La scelta è una riga in `~/.config/resurgo/lingua` (`it`, `en`, `fr`, `es`, `de`, `pt`). Senza scelta vale `/etc/resurgo/lingua`, che `costruisci.sh` scrive da `LINGUA=` (di partenza `it`): così si può fare una chiavetta già in un'altra lingua. `/etc/profile.d/resurgo.sh` la legge all'accesso e mette `LANG` (`en_US.UTF-8`, `fr_FR.UTF-8`, ...) e la tastiera di labwc (`XKB_DEFAULT_LAYOUT`: it, us, fr, es, de, pt); prima stavano fissi in `labwc/environment`, che vinceva. Dal vivo la casa sta in memoria, e l'installatore la copia sul disco con tutto `/var`: la lingua scelta sulla chiavetta resta sul sistema installato.

- **Le finestre** (pannello, impostazioni, benvenuto, installatore, `resurgo-apri`, Favilla): gettext con `glib/gi18n-lib.h`, dominio `resurgo` (`shell/po`) e `favilla` (`favilla/po`). Niente `textdomain()`: senza un `.mo` italiano GLib smetterebbe di tradurre anche le parole di GTK. I `.po` diventano `.mo` con `msgfmt` quando si compila il pacchetto (gettext solo in makedepends).
- **Gli script del sistema** (`resurgo-programmi`, `resurgo-installa-disco`, `resurgo-scarica-aggiornamento`, `resurgo-stampanti`, `resurgo-condividi`, l'avviso di `resurgo-avvio`): BusyBox non ha gettext e il pacchetto gettext pesa 15 MB, quindi c'è `resurgo-testo` (66 KB, in `shell/testo.c`): prende la frase italiana con i `%s` e gli argomenti, e la scrive nella lingua scelta. Le regole di doas lasciano passare `LANG` (`setenv { LANG }`), così lo script risponde nella lingua della finestra; i servizi che partono senza `LANG` (all'avvio, come root) prendono la lingua dell'utente del desktop (uid 1000).
- **Il catalogo dei programmi**: nomi e descrizioni restano in `programmi-catalogo` in italiano e sono frasi del dominio `resurgo`: le Impostazioni e `resurgo-apri` li traducono quando li mostrano, gli script quando dicono "KeePassXC e LibreOffice sono installati".
- **I `.desktop`** di `shell/applicazioni`: `msgfmt --desktop` ci mette `Name[en]=` e `Comment[en]=` dai `.po` quando si compila. Le app web di Favilla hanno i nomi tradotti scritti nell'APKBUILD.
- **Il menu del tasto destro sul desktop** (labwc): `resurgo.sh` rifà `~/.config/labwc/menu.xml` a ogni accesso con le parole tradotte, solo se è suo (riga `resurgo-lingua`).
- **Favilla**: chiede ai siti la lingua scelta e poi l'inglese (`Accept-Language`, `webkit_web_context_set_preferred_languages`); a DuckDuckGo passa `kl=` (it-it, us-en, fr-fr...) e a SearXNG `language=`; Mwmbl non ha la lingua. La nuova scheda (`nuova.html`) resta in italiano nel file: Favilla mette le frasi tradotte quando la serve. Il controllo dell'ortografia in Favilla non c'è, quindi niente da cambiare.
- **Le traduzioni di GTK, GLib, WebKit, pcmanfm**: prima tenevo solo l'italiano, ora anche francese, spagnolo, tedesco e portoghese (l'inglese di GTK è già nei programmi). La cartella `en` resta: lì ci sono `resurgo.mo` e `favilla.mo`, e la pulizia gira dopo l'installazione dei nostri pacchetti. E `musl-locales`, per i nomi dei giorni e dei mesi nelle date di GTK e pcmanfm.
- **Rifare le traduzioni**: `build/lingue.sh` (in un container Alpine) rifà `resurgo.pot` e `favilla.pot` dal codice, dagli script, dal catalogo e dai `.desktop`, li fonde nei `.po`, dice quante frasi mancano e quali traduzioni hanno spazi in testa o in coda diversi dall'italiano (il codice attacca frasi come " e " e "Disco esterno. " a quelle vicine).

Le traduzioni le ho scritte io, frase per frase, con le parole che usano i sistemi in quella lingua (Settings, Paramètres, Configuración, Einstellungen, Definições). Nell'immagine: circa 2,3 MB di traduzioni di GTK e degli altri (0,9 MB compressi in erofs), 0,26 MB di `musl-locales`, 0,37 MB di `.mo` nostri (0,09 compressi), 66 KB di `resurgo-testo`: in tutto circa 3 MB, 1,3 MB compressi. Il pacchetto `resurgo-shell` passa da 267 a 379 KB, `favilla` cresce di 10 KB. Memoria: niente che resti acceso; un `.mo` si legge solo nella lingua in uso.

### Come l'ho provato

- `resurgo-shell` (r35) e `favilla` (r19) si compilano per aarch64 senza avvisi nuovi; i `.mo` delle cinque lingue sono dentro i due pacchetti (`usr/share/locale/*/LC_MESSAGES/resurgo.mo` e `favilla.mo`), e i `.desktop` hanno `Name[en]=` e gli altri.
- `msgfmt -c` su tutti i `.po`: 505 frasi del dominio `resurgo` e 59 di `favilla` tradotte in ogni lingua, con gli stessi `%s` e `%d` dell'italiano.
- In un container Alpine 3.24 aarch64 coi file dei pacchetti: `resurgo-testo Impostazioni` con `LANG=en_US.UTF-8` scrive "Settings", e così nelle altre lingue; una frase con due `%s` li mette al posto giusto; senza `LANG` prende la lingua da `~/.config/resurgo/lingua` dell'uid 1000, se no da `/etc/resurgo/lingua`.
- Un programmino con la stessa via delle finestre (setlocale, bindtextdomain, `_()` di gi18n-lib) e i `.mo` installati: in inglese "Settings" e "This computer is suited to light programs.", "New tab" da Favilla, in tedesco "Einstellungen"; e GTK resta tradotto anche in italiano ("A_nnulla"), cosa che con `textdomain()` si perdeva.
- Il controllo degli spazi di `lingue.sh`, provato da solo sui `.po`: trovava cinque frasi portoghesi senza lo spazio finale o iniziale (" e ", "Disco externo. "...), ora corrette in `resurgo-shell` r37; le altre lingue erano già a posto.
- `nomi()`, `finale` e `gb()` di `resurgo-programmi` e `resurgo-installa-disco` con `resurgo-testo`: "KeePassXC and LibreOffice are installed.", "KeePassXC und LibreOffice", "4.2 GB" in inglese e "4,2 GB" nelle altre.

Non provato: l'immagine non l'ho rifatta, quindi non ho visto con `ls` che `usr/share/locale/en/LC_MESSAGES` contenga `resurgo.mo` e `favilla.mo` (prima la pulizia li cancellava e in inglese restava tutto in italiano). Niente a schermo, né in labwc né nella macchina virtuale. Non ho visto la tendina del benvenuto, delle impostazioni e dell'installatore, il desktop che riparte con Inizia, la tastiera che cambia, il menu del tasto destro rifatto, le frasi lunghe tedesche e francesi nei pulsanti e nelle pagine a 1024x600, e Favilla che manda `Accept-Language`. Restano in italiano: le cartelle della casa (Documenti, Immagini, Scaricati... e "Da Windows", che le traduzioni chiamano col loro nome), le righe di mantice nella pagina Questo computer, la frase di GRUB quando un altro PC parte dalla rete, gli errori di `resurgo-aggiorna` dentro l'avviso di un aggiornamento fallito, i siti delle app web (ilmeteo.it, liberliber.it, it.wiktionary.org). Il portoghese è quello del Portogallo, non c'è il brasiliano. La tastiera segue la lingua, non si sceglie a parte (svizzera, belga, inglese UK).

## Reti con la pagina di accesso

In albergo, in treno o in biblioteca il Wi-Fi si collega, ma internet non va finché non si entra da una pagina della rete. Prima Resurgo non se ne accorgeva: Favilla apriva i siti in HTTPS e diceva solo che non si collegavano.

Ora lo guarda `resurgo-dns`, nello stesso giro in cui controlla il DNS: niente processi nuovi e 0 MB (c'è già `wget` di BusyBox). Chiede in chiaro `http://detectportal.firefox.com/success.txt`, la stessa pagina che usa Firefox, senza mandare niente di nostro. Se torna `success` la rete è libera. Se torna un rimando, o un'altra pagina, la rete ha la pagina di accesso: l'indirizzo del rimando (solo `http://` o `https://`, se no la pagina di prova, che la rete rimanda comunque al suo portale) va in `/run/resurgo-portale`. Senza nessuna risposta non decide e riprova al giro dopo. Controlla quando cambia la rete (gateway o DNS), ogni 30 secondi finché la pagina c'è, e ogni 10 minuti, perché certe reti la rimettono quando scade il tempo. Il DNS c'era già: dove il cifrato non passa, `resurgo-dns` usa quello della rete e la pagina si risolve. Il dominio di prova non è tra quelli bloccati da Favilla (né in `dns-blocco.conf` né in `blocco.json`).

Il pannello rilegge il file ogni 10 secondi (`shell/pannello.c`): finché c'è mostra il pulsante "Accedi alla rete", accanto alla rete, che apre Favilla su quell'indirizzo; la prima volta la apre da solo. Quando si è entrati, al giro dopo il file sparisce e il pulsante con lui. Quando cambia la rete il file si cancella prima della prova, così il pulsante della rete di prima non resta se la prova non ha risposta. Il pacchetto `resurgo-shell` cresce di 1 KB; memoria: niente di più che resti acceso.

### Come l'ho provato

- In un container alpine:3.24 arm64, `portale` di `resurgo-dns` da solo contro un finto server con `nc`: rete libera (file tolto), rimando 302 e 307 (file con l'indirizzo, il registro scrive una volta sola), pagina diversa al posto della prova (file con la pagina di prova), rimando a `file://` (scartato), nessuna risposta (non decide), e la pagina vera di Mozilla (rete libera).
- Nello stesso container, `resurgo-dns` intero con unbound cifrato verso Quad9: con `unbound-control local_data` la pagina di prova va a un finto portale, e il file compare entro 15 secondi; tolto il finto portale, sparisce entro 30.
- `resurgo-shell` (r38) si compila per aarch64 senza avvisi. Il pannello sotto labwc senza schermo (`WLR_BACKENDS=headless`), con un finto `favilla` che scrive cosa gli arriva: apre Favilla una volta quando il file compare, non la riapre finché il file resta, la riapre quando il file torna dopo essere sparito, e non apre un indirizzo `file://`.
- `build/prova/portale.start` (`PROVA=portale`) fa lo stesso finto albergo nella macchina virtuale e dice sulla seriale il file, se Favilla è aperta e il DNS in uso. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: un portale vero (albergo, treno), il pulsante visto a schermo, Favilla che apre davvero la pagina. Le reti che chiudono tutto il DNS esterno e non rispondono nemmeno col loro non si riconoscono (resta "nessuna risposta"); con `DNS=ricorsivo` unbound chiede ai server radice, che dietro un portale di solito non rispondono, quindi anche lì il portale si vede solo se la rete risponde lei al DNS. Se il pannello riparte (cambio di stile) mentre la pagina c'è, Favilla si riapre una volta.

## Videochiamate

Meet, Jitsi, Zoom e Teams dal browser vogliono WebRTC. Il WebKitGTK di Alpine 3.24 (2.48.7, aarch64) è compilato senza: l'ho provato in un container, una pagina servita da `localhost` (contesto sicuro) vede `RTCPeerConnection` indefinito e `navigator.mediaDevices` indefinito, anche accendendo `enable-media-stream`. Quindi in Favilla non c'è getUserMedia e nessuna pagina può chiedere webcam o microfono: non c'è nessun permesso da collegare. Ricompilare WebKit con WebRTC vorrebbe gst-plugins-bad con webrtc, libnice e srtp, decine di MB, e una compilazione di WebKit per ogni architettura: non l'ho fatto.

Le chiamate si fanno con Firefox (x86) o LibreWolf (x86_64, aarch64) del catalogo, che hanno WebRTC e chiedono loro il permesso per webcam e microfono.

- **Favilla** (`favilla/favilla.c`, r20): quando una pagina di chiamata arriva nella scheda davanti (meet.google.com, meet.jit.si, 8x8.vc, teams.microsoft.com, teams.live.com, whereby.com, e `/wc/` di zoom.us, cioè la chiamata dal browser), la barra dice "Favilla non sa fare le videochiamate: aprila con LibreWolf" e Apri la passa al browser. Se non è installato, Installa apre le Impostazioni sulla pagina dei programmi (come per Video dai siti). Le frasi sono in gettext nelle cinque lingue.
- **Webcam**: `costruisci.sh` toglieva tutto `drivers/media`. Ora restano le webcam USB (`media/usb/uvc`, `media/common/uvc.ko`, `media/common/videobuf2`, `media/v4l2-core`, `media/mc`): 20 moduli, 660 KB, il resto (TV, schede di acquisizione) va via come prima. udev li carica quando si attacca una webcam (84 alias USB in `modules.alias`). Firefox e LibreWolf leggono `/dev/video*` da soli, e l'utente è già nel gruppo `video`. Le telecamere di PipeWire (spa v4l2, libcamera) restano fuori: servirebbero solo ai programmi di Flathub che passano dal portale.
- **Microfono**: c'era già, PipeWire con pipewire-pulse.

In più: 0,66 MB di moduli nell'immagine, circa 1 KB in Favilla. Memoria: niente finché non si attacca una webcam.

### Come l'ho provato

- `favilla` (r20) si compila per aarch64 senza avvisi; `build/lingue.sh` non trova frasi senza traduzione.
- In un container Alpine 3.24 arm64 con Xvfb, Favilla su una pagina finta servita come `meet.jit.si` (in `/etc/hosts`): la barra compare con Installa e Non ora; con un finto `librewolf` nel PATH compare con Apri, e Apri lo lancia con l'indirizzo della pagina. Su `localhost` la barra non compare.
- Con `linux-lts` 6.18.66 nel container: la potatura lascia 20 moduli in `drivers/media`, `depmod` va e `modprobe --show-depends uvcvideo` trova tutta la catena (i2c-core, usbcore, mc, videobuf2, videodev, uvc).
- `build/prova/webcam.start` (`PROVA=webcam`) dice sulla seriale quanti moduli ci sono, se `uvcvideo` si carica, se c'è `/dev/video` e il gruppo `video`. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: una webcam vera, una chiamata vera in Firefox o LibreWolf dentro Resurgo, x86 e x86_64 (i moduli sono gli stessi del kernel lts, la potatura non dipende dall'architettura). LibreWolf nel catalogo è per i computer completi: su un x86_64 normale le Impostazioni lo mostrano come troppo pesante. Il kernel `virt` non ha i driver delle webcam.

## Chiavette, dischi esterni e telefoni

Prima una chiavetta attaccata non si vedeva da nessuna parte: pcmanfm trova i dischi solo con udisks2 e gvfs, e nell'immagine non ci sono. Metterli costava circa 4 MB e due servizi in più (udisks2 col suo polkit). Ho fatto senza: una regola di udev e uno script, con `mount` di BusyBox e `ntfs-3g`, `blkid` e `exfat` che nel sistema c'erano già.

- **`resurgo-dispositivi`** (`build/sistema/`, in `/usr/sbin`). La regola `90-resurgo-dispositivi.rules` lo chiama per ogni disco o partizione che compare o sparisce, staccato da udev con `setsid` (così `ntfs-3g` resta acceso finché il disco è montato). Lo script monta solo quello che sta su USB o è una scheda SD nel lettore (l'eMMC interna no), che ha un filesystem noto (vfat, exfat, ntfs, ext2/3/4) e che non è già montato. Le etichette di Resurgo (`AVVIO`, `dati`, `sistema*`) restano fuori, anche quando Resurgo parte proprio da una chiavetta. Monta in `/run/media/<etichetta>` (la radice è in sola lettura; senza etichetta il nome del modello, se no `sdb1`; due uguali diventano `NOME 2`), con `nosuid,nodev,noatime` e, per vfat, exfat e ntfs, i file dell'utente (uid 1000). Un ext2/3/4 nuovo (cartella principale di root e vuota, a parte `lost+found`) passa all'utente; uno con dentro dei file resta com'è. Un NTFS di un Windows ibernato si apre in sola lettura. Scrive `dispositivo|cartella` in `/run/resurgo-dispositivi`, con un blocco (`flock`) perché udev manda le partizioni insieme.
- **Togli in sicurezza**: `resurgo-dispositivi togli NOME`, dal pannello con doas (una regola, `/etc/doas.d/resurgo-dispositivi.conf`). Accetta solo un nome che sta nell'elenco, poi `sync` e `umount`. Esce con 2 se il disco è ancora in uso. Se la chiavetta si stacca senza toglierla, udev lo dice e lo script la smonta lo stesso (`umount -l`) e la toglie dall'elenco.
- **Il pannello** (`shell/pannello.c`, resurgo-shell r39) guarda `/run/resurgo-dispositivi` con inotify (e nel giro dei 10 secondi). Finché c'è un disco mostra l'icona del disco accanto alla rete. Il clic apre un menu con, per ogni disco, "Apri NOME" (pcmanfm sulla cartella) e "Togli NOME in sicurezza". Poi una finestra dice "Puoi staccare NOME.", oppure che è ancora in uso e di chiudere i file aperti da lì. Un disco nuovo si apre da solo in pcmanfm; quelli già attaccati quando il pannello parte no, se no si aprirebbero a ogni accesso. Le frasi sono in gettext, tradotte nelle cinque lingue.
- **Telefoni** (MTP): Alpine ha solo `gvfs-mtp`. `jmtpfs` e `simple-mtpfs` non ci sono. E gvfs non pesa 5 MB come pensavo: si porta dietro gnome-online-accounts, quindi gtk4 e libadwaita, 41 MB in tutto (misurato in un container x86_64 e aarch64 con pcmanfm e WebKit già installati). Per questo non sta nell'immagine. È il programma **Telefoni** del catalogo (`gvfs gvfs-mtp libmtp-udev`, fascia leggero). `69-libmtp.rules` riconosce il telefono, e la nostra regola lo dà al gruppo dell'utente (`MODE 0660`): senza logind nessuno lo farebbe. Dopo l'installazione `resurgo-programmi` fa rileggere le regole a udev, e il pannello, che riparte, fa rileggere i servizi al bus della sessione (`ReloadConfig`), così gvfs parte senza uscire. Il telefono si vede nella colonna di sinistra di File. Non si apre da solo.

In più: nell'immagine circa 5 KB (script, regola, 3 KB nel pannello). Memoria: niente che resti acceso, solo `ntfs-3g` (circa 1 MB) finché un disco NTFS è montato. Telefoni: 41 MB su disco se lo si installa, e gvfs solo mentre si usa.

### Come l'ho provato

- In un container alpine:3.24 arm64 con dischi finti (file su loop; `esterno` forzato a sì, perché un loop non è USB): vfat ed exfat con la stessa etichetta con lo spazio (`MIA CHIAVE` e `MIA CHIAVE 2`), NTFS con ntfs-3g, `AVVIO` saltato, ext4 con `|` e `/` nell'etichetta (diventa `xyz`). L'utente scrive su vfat, exfat e NTFS; su ext4 no (la radice del disco è di root). Lo stesso disco una seconda volta non si rimonta. Con doas, come utente: `togli` con un file aperto esce con 2, poi con 0, e il file c'è ancora quando si rimonta; `togli ../etc` e un nome che non c'è escono con 1; `udev` via doas non fa niente (doas toglie `DEVNAME`). Il disco staccato senza toglierlo sparisce dall'elenco e da `/proc/mounts`.
- Così ho trovato un errore: `ntfs-3g` si teneva il blocco e il disco dopo restava fermo per sempre. Ora parte senza.
- Con `udevd` vero nel container: `udevadm trigger` di add e remove su un loop monta e smonta, quindi la regola e il `sh -c` con `setsid` funzionano.
- `resurgo-shell` r39 si compila per aarch64 senza avvisi, `build/lingue.sh` non trova frasi senza traduzione. Il pannello sotto labwc senza schermo: scritto il file, l'icona del disco compare nella barra e pcmanfm si apre da solo sulla cartella; il bus della sessione scrive "Reloaded configuration".
- `build/prova/dispositivi.start` (`PROVA=dispositivi`, con `CHIAVETTA=1` per `prova-qemu.sh`, che ora attacca e stacca una chiavetta USB finta da 64 MB quando la seriale dice `MISURA chiavetta attacca` o `stacca`) prova tutto il giro nella macchina virtuale: montata, pcmanfm aperto, l'utente che scrive, togli in uso e no, staccata e riattaccata, staccata senza toglierla, e una foto del pannello. Ho provato in un container che qemu attacca e stacca la chiavetta dal monitor. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: una chiavetta, un disco USB e una scheda SD veri (il controllo USB/SD su `/sys` è provato solo a mente), il menu del disco e la finestra "Puoi staccare" a schermo (sotto labwc senza schermo non si clicca), un telefono vero con Telefoni. Un disco ext4 già usato su un altro Linux si apre ma ci scrive solo il proprietario di prima (root o un altro uid). Un disco NTFS di Windows ibernato è in sola lettura: lo dice solo la copia di sicurezza. Le partizioni di Windows sul disco interno non si montano (non sono USB): per quelle serve ancora il terminale.

## Copia di sicurezza

Prima i documenti stavano solo sul disco del computer: se il disco vecchio si rompeva, si perdevano. Ora si copiano su una chiavetta o un disco esterno, dalle Impostazioni o da soli quando lo si collega. Niente pacchetti nuovi: `cp` di BusyBox con `-u`, che copia solo i file nuovi o cambiati, e il montaggio di `resurgo-dispositivi` (vedi sopra).

- **`resurgo-copia`** (`shell/`, in `/usr/bin`, nel pacchetto `resurgo-shell` r40) gira come utente, senza doas. Copia tutto quello che si vede nella casa (Documenti, Immagini, Musica, Scaricati, Video, `Da Windows`, e le cartelle fatte dalla persona; le cartelle nascoste no) in `Resurgo-copia/` sul disco. Il disco si riconosce dall'UUID, letto da `/dev/disk/by-uuid` (lo fa udev, e l'utente lo legge senza permessi in più), così vale anche se cambia la cartella in `/run/media`. Le scelte e l'ultima copia stanno in `~/.config/resurgo/copia` (`uuid`, `nome`, `automatica`, `ultima`, `saltati`), gli errori di `cp` in `copia.errori` accanto. Un blocco (`flock`) evita due copie insieme. Dice com'è andata con il codice d'uscita: fatta, disco non collegato, già in corso, disco dove non si scrive (ext4 già usato, di root), fatta ma con file saltati, disco pieno, NTFS in sola lettura (7: "Windows non è stato spento del tutto", lo vede da `fuseblk` e `ro` in `/proc/mounts`).
- Su FAT ed exFAT `cp` si lamenta dei permessi e dei collegamenti simbolici che non può fare: non sono file persi e non si contano. Si contano i file che il disco non accetta (su FAT, per esempio, un nome con `:` o `?`): la pagina dice quanti sono.
- **Impostazioni**, pagina "Copia di sicurezza" (`shell/impostazioni.c`): il disco da scegliere tra quelli attaccati (quello scelto resta, con "non collegato", anche quando non c'è), l'ultima copia, l'interruttore "Quando colleghi questo disco" e "Fai la copia adesso". Si rilegge quando si attacca o si stacca un disco.
- **Il pannello** (`shell/pannello.c`): quando compare un disco nuovo chiede a `resurgo-copia collegato` se è quello scelto con la copia da sola accesa. Se sì, una finestra dice "Copio i tuoi documenti su NOME. Non staccarlo finché non ho finito." e alla fine com'è andata.
- Quello che si cancella dal computer resta sul disco, e la pagina lo dice. Per toglierlo anche dalla copia servirebbe rsync (circa 400 KB): non l'ho messo. Non c'è una barra di avanzamento: `cp` non la dà, e la pagina dice solo "Copio".

In più: 0 MB di pacchetti; `resurgo-shell` cresce di 17 KB installato (script, pagina, frasi nelle cinque lingue). Memoria: niente che resti acceso, solo `sh` e `cp` di BusyBox mentre copia.

### Come l'ho provato

- In un container alpine:3.24 arm64 con dischi finti su loop e un finto `/dev/disk/by-uuid`: `dischi`, `scegli`, `automatica`, `collegato` (sì per il disco scelto, no per un altro e con la copia da sola spenta); copia su FAT (collegamento e permessi non contati), un nome con `:?` su FAT (esce con 5, `saltati=1`), un file cambiato e uno nuovo ricopiati e uno uguale no (stessa data), un file cancellato dalla casa che resta sul disco, exFAT, ext4 di root (4), disco pieno (6, e l'ultima copia non cambia), copia già in corso (3), disco staccato (2).
- `resurgo-shell` r40 si compila per aarch64 senza avvisi; `build/lingue.sh` non trova frasi senza traduzione. Sotto labwc senza schermo, con il pacchetto installato e una chiavetta FAT finta: scritta la riga in `/run/resurgo-dispositivi`, il pannello apre File e fa la copia da solo, e la finestra dice "Copia di sicurezza fatta su CHIAVE."; un altro disco non scelto non riceve niente. Foto della pagina in italiano e in inglese, e nei tre casi senza disco, da scegliere e scelto ma staccato.
- `build/prova/copia.start` (`PROVA=copia`, con `CHIAVETTA=1`) fa lo stesso nella macchina virtuale con la chiavetta USB finta di qemu: scelta, staccata, riattaccata, copia da sola, foto della finestra, copia a mano, memoria. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: il clic su "Fai la copia adesso" e sull'interruttore (sotto labwc senza schermo non si clicca; la copia a mano passa dallo stesso `resurgo-copia fai` provato sopra), un disco USB vero, una copia grande (quanto ci mette su un PC vecchio con una chiavetta USB 2), `/dev/disk/by-uuid` vero dentro Resurgo.

## Password e blocco dello schermo

Resurgo entra senza password (`login -f` su tty1) e la password di `resurgo` era bloccata (`!` in `/etc/shadow`): chiunque riapriva il portatile trovava tutto aperto. Ora nelle Impostazioni c'è la pagina **Password e blocco**, su tutti i computer: una password e due scelte, spente di partenza, "Quando si risveglia dalla sospensione" e "Se non lo usi" (Mai, dopo 5 minuti, dopo 15 minuti). Il computer si accende ancora senza password: la password serve solo a sbloccare lo schermo dentro la sessione.

- **`/etc/shadow` in `/var`.** `/etc` sta nel sistema in erofs, in sola lettura. `costruisci.sh` sposta `shadow` in `/var/lib/resurgo/shadow` (root, gruppo `shadow`, 640, come prima) e mette al suo posto un collegamento. La copia iniziale arriva così nella partizione dati (e in `var-iniziale.tar` quando `/var` sta in memoria); l'installatore la porta sul disco con il resto di `/var`, quindi una password messa nel sistema dal vivo resta. Chi aggiorna con A/B tiene il suo `/var`, che non l'ha: c'è una copia di partenza in `/usr/share/resurgo/shadow` e `resurgo-avvio` la mette in `/var/lib/resurgo` se manca.
- **`resurgo-password-utente`** (`build/sistema/`, in `/usr/sbin`) gira con doas, regola esatta senza argomenti; la password arriva sullo standard input, mai negli argomenti. `chpasswd` di BusyBox non va bene: dopo `shadow` riscrive anche `/etc/passwd`, che è in sola lettura, e finisce con un errore. Quindi `cryptpw -m sha512` di BusyBox fa l'impronta, awk la mette nella riga di `resurgo` in un file nuovo accanto (permessi giusti prima di spostarlo) e `mv` lo mette al posto del vecchio. Scrive dove punta `/etc/shadow` (`readlink -f`): dal vivo `/` si scrive e un programma installato con `useradd` di shadow-utils può rimettere `/etc/shadow` come file normale (l'`adduser` di BusyBox segue il collegamento); così si scrive sempre il file che legge swaylock. Poi `/var/lib/resurgo/password-utente` dice al pannello e alle impostazioni che una password c'è. Senza quel file le scelte del blocco restano spente e il pannello non blocca: lo schermo non si sbloccherebbe più. Non chiede la password vecchia: chi ha la sessione aperta può già fare tutto il resto.
- **swaylock-shadow** (67 KB, dipendenza di `resurgo-shell`): swaylock senza PAM, setgid `shadow`, legge `/etc/shadow` attraverso il collegamento. swaylock normale vorrebbe linux-pam. cairo, gdk-pixbuf e xkbcommon c'erano già. Usa ext-session-lock, che labwc 0.20 ha: se swaylock si chiude male lo schermo resta bloccato. Si apre con lo sfondo grigio scuro e il cerchio sempre visibile; Invio a vuoto non conta come tentativo.
- **Dopo i minuti**: il pannello chiede a labwc un secondo avviso `ext-idle-notify`, con i minuti di `blocca_dopo=` in `~/.config/resurgo/energia` (riletto ogni 10 secondi come `inattivo=`), e allora apre swaylock. Se è già aperto non ne apre un altro.
- **Al risveglio**: tutte le strade della sospensione (menu, tasto di sospensione, minuti a batteria, coperchio da acpid come root) passano da `resurgo-sospendi`. Se in `energia` c'è `blocca_risveglio=1` e la password c'è, manda `SIGRTMIN` al pannello (`pkill -RTMIN`), aspetta fino a 3 secondi che swaylock ci sia, poi un secondo ancora, e sospende. Nel pannello il segnale passa da una pipe, perché `g_unix_signal_add` non prende `SIGRTMIN`. La prima riga di `main` ignora `SIGRTMIN`, `SIGUSR1`, `SIGUSR2` e `SIGHUP` finché i gestori non ci sono: prima il segnale chiudeva il pannello se arrivava mentre ripartiva (cambio di stile, dopo un'installazione).
- **Il portachiavi**: la password dell'utente non cambia quella del portachiavi di Favilla (gnome-keyring), che resta senza password e non cifrato, come prima. Senza PAM non c'è niente che lo apra con la password di accesso; chi vuole le password cifrate ha KeePassXC.

In più: swaylock-shadow 67 KB; `resurgo-shell` passa a r41 e cresce di 7 KB installato (pagina, segnale, frasi nelle cinque lingue); lo script 1 KB. In tutto meno di 0,1 MB. Memoria: niente finché lo schermo non è bloccato; da bloccato swaylock, misurato in un container, 8,7 MB di RSS di cui 0,7 MB suoi (il resto sono librerie già caricate dal pannello) più 0,7 MB del processo che controlla la password, e l'immagine dello schermo (3,7 MB a 1280x720).

### Come l'ho provato

- In un container alpine:3.24 arm64 con la radice in sola lettura (`--read-only`) e `/var` scrivibile, `shadow` spostato come in `costruisci.sh`: `resurgo-password-utente` dall'utente con doas mette una password con spazi e due punti (uscita 0, impronta `$6$`, `shadow` resta root:shadow 640, l'utente non lo legge); vuota esce con 1; con un argomento doas lo rifiuta. Così ho visto che `chpasswd` falliva su `/etc/passwd`.
- Sotto labwc senza schermo, con `resurgo-shell` r41 installato: `pkill -RTMIN` al pannello apre swaylock e lo schermo si blocca (foto: grigio col cerchio); un secondo segnale non ne apre un altro; con `wtype` una password sbagliata lascia bloccato, quella giusta sblocca e il pannello resta vivo. Con `blocca_dopo=1` lo schermo si blocca da solo dopo un minuto.
- `resurgo-sospendi` con `RESURGO_PROVA=1` e un `/sys/power/state` finto: blocca solo con `blocca_risveglio=1` e la password, anche dal coperchio; spento o senza password sospende e basta.
- La pagina a schermo in italiano e in inglese, con la password (scelte accese) e senza (scelte spente). `resurgo-shell` r41 si compila per aarch64 senza avvisi; `build/lingue.sh` non trova frasi senza traduzione.
- `build/prova/blocco.start` (`PROVA=blocco`) fa lo stesso nella macchina virtuale: collegamento e permessi di `shadow`, `/etc` in sola lettura, password messa via doas, cosa farebbe `resurgo-sospendi`, il blocco col segnale e la memoria di swaylock. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: il clic su "Metti la password" e sulle scelte (sotto labwc senza schermo la tastiera non arriva alla finestra; il pulsante chiama lo stesso comando provato sopra), una sospensione vera con il blocco, un portatile vero col coperchio. Il secondo di attesa prima di sospendere è una stima: swaylock acceso non vuol dire schermo già coperto, e su un PC molto lento al risveglio si potrebbe vedere un attimo il desktop. swaylock scrive in inglese le poche parole dentro il cerchio ("verifying", "wrong", "Caps Lock"). Un pacchetto nuovo che in un aggiornamento aggiunge un utente di sistema non finisce in `shadow` (sta in `/var`, che l'aggiornamento non tocca): a quegli utenti non serve una password. La password non si toglie dalla pagina: per non bloccare basta lasciare le scelte spente.

## Internet dal telefono col cavo

I driver c'erano già: il kernel lts di Alpine ha `rndis_host`, `cdc_ether`, `cdc_ncm` (Android e le chiavette 4G che fanno da scheda di rete), `ipheth` (iPhone) e `usbnet`, e `costruisci.sh` non li toglie. Mancava chi accendesse la rete: `/etc/network/interfaces` conosce solo `eth0`, e una scheda che compare dopo l'avvio restava spenta.

- **`resurgo-rete-cavo`** (`build/sistema/`, in `/usr/sbin`). La regola `90-resurgo-rete-cavo.rules` lo chiama per ogni scheda di rete col cavo che compare: tipo Ethernet, non senza fili (iwd), non un ponte, una vlan o una scheda finta (`/devices/virtual`), non un modem wwan (vorrebbe ModemManager). Lo script accende la scheda e fa partire `udhcpc` di BusyBox, staccato con `setsid`, con il file `/run/udhcpc.NOME.pid` (lo stesso nome che usa ifupdown per `eth0`, così non ne partono due). I DNS della rete vanno in `/run/dns-rete` come per `eth0` (`/etc/udhcpc/udhcpc.conf`), e `resurgo-dns` li segue. Quando la scheda sparisce ferma `udhcpc`. Le schede di `/etc/network/interfaces` (`eth0`) le lascia a `networking` all'avvio; se compaiono dopo, le accende lui. Lo stesso giro vale per le schede di rete USB e per una seconda scheda col cavo.
- **iPhone**: `ipheth` da solo non basta, l'iPhone accende la sua rete solo dopo l'abbinamento ("Autorizza questo computer"), che fa `usbmuxd`. Nell'immagine ci sono `usbmuxd` e `usbmuxd-udev` con `libimobiledevice`, `libusbmuxd`, `libplist` e `libimobiledevice-glue` (`libusb` c'era già). La regola del pacchetto lancia `usbmuxd` quando si attacca un iPhone e lo chiude quando si stacca. Ma `usbmuxd` apre `/var/run/usbmuxd`, e con l'iPhone già attaccato all'accensione udev lo lancia prima che `/var` sia montata: per questo `costruisci.sh` mette in `/etc/udev/rules.d` una copia della regola che passa da `resurgo-rete-cavo iphone`, che aspetta `/var` (fino a 2 minuti) e poi lancia `usbmuxd`. Gli abbinamenti restano in `/var/lib/lockdown`.
- Sul telefono si accende "Tethering USB" (Android) o "Hotspot personale" (iPhone). Il pannello mostra l'icona della rete col cavo, come per `eth0`. Con il telefono e il Wi-Fi insieme vince il telefono (la strada di `udhcpc` ha la priorità 200 più il numero della scheda, quella di iwd 300).

In più: nell'immagine 0,7 MB (usbmuxd 130 KB, libimobiledevice 258 KB, libplist 130 KB, libimobiledevice-glue 129 KB, libusbmuxd 65 KB, misurati con `apk info -s` su aarch64; la regola e lo script 3 KB). Memoria: `udhcpc` 0,6 MB di RSS per scheda finché il telefono è attaccato; `usbmuxd` solo finché c'è un iPhone (la sua memoria non l'ho misurata, senza iPhone non parte).

### Come l'ho provato

- In un container alpine:3.24 arm64 con eudev: `udevadm test` dice che la regola non scatta su una veth (`/devices/virtual`) né su un ponte, e che senza il filtro dei virtuali scatta con `resurgo-rete-cavo add usb0`.
- Lo script da solo, con un telefono finto: una coppia veth con l'altra metà in un altro spazio di rete e `udhcpd` di BusyBox che dà indirizzo, strada e DNS. Dopo 3 secondi `usb0` ha `192.168.42.14/24`, la strada `default via 192.168.42.129 dev usb0 metric 213`, `/run/dns-rete` col DNS del telefono, e il telefono risponde al ping. Un secondo `add` non fa partire un altro `udhcpc`; `eth0` di `interfaces` prima di `networking` non lo tocca, dopo sì; un nome con `/` esce con 1; il `remove` ferma `udhcpc`, toglie il file e la strada.
- `resurgo-rete-cavo iphone` con un `usbmuxd` finto e `/var/run` tolto: aspetta, e parte con `--user usbmux --enable-exit` appena `/var/run` torna. La copia della regola di `usbmuxd-udev` con `sed` cambia le due righe giuste (se il pacchetto cambia, `costruisci.sh` si ferma).
- `build/prova/telefono.start` (`PROVA=telefono`, con `TELEFONO=1` per `prova-qemu.sh`, che ora attacca e stacca un telefono finto, `usb-net` di qemu con la sua rete, quando la seriale dice `MISURA telefono attacca` o `stacca`): toglie la strada di `eth0`, attacca il telefono, dice driver, indirizzo, strada, DNS, se internet passa dal telefono, la memoria di `udhcpc`, e cosa succede allo stacco e quando lo si riattacca. Vale sui PC (kernel lts): il kernel virt della macchina aarch64 non ha i driver USB di rete. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: un telefono vero, Android o iPhone, e una scheda di rete USB vera; l'abbinamento dell'iPhone e `usbmuxd` vero; il driver che il kernel sceglie davvero per ogni telefono (`rndis_host` o `cdc_ncm`). Resurgo non sa che il telefono è una rete a consumo: gli aggiornamenti scaricano lo stesso. Staccato il telefono, `/run/dns-rete` resta col suo DNS finché un'altra rete non lo riscrive (`resurgo-dns` lo usa solo se il DNS cifrato non passa). I modem USB che non fanno da scheda di rete (wwan, QMI, MBIM, PPP) non vanno.

## Rete via cavo: il cavo attaccato dopo e il risveglio

Prima: `eth0` lo accendeva `networking` all'avvio (ifupdown-ng, che lancia `udhcpc -b`). Senza cavo, `udhcpc` prova cinque volte, poi va in sottofondo e riprova ogni 20 secondi: attaccato il cavo, l'indirizzo arrivava dopo 14-15 secondi. Al risveglio dalla sospensione ripartiva solo iwd. Il kernel non avvisa udev quando si attacca il cavo (cambia solo `carrier`), ifplugd non c'è nel BusyBox di Alpine e `ip monitor` vorrebbe iproute2.

- **Servizio `resurgo-rete-cavo`** (runlevel default, dopo `networking`): `resurgo-rete-cavo guarda`, un ciclo di `sh` che ogni 2 secondi legge `/sys/class/net/*/carrier`. Quando una scheda passa a 1 e ha il suo `udhcpc` (`/run/udhcpc.NOME.pid`): senza indirizzo ferma `udhcpc` e lo rilancia con gli stessi argomenti di ifupdown-ng (`-b -R -p`), perché `udhcpc` mentre cerca ignora `USR1`; con l'indirizzo gli manda `USR1` e lui lo rinnova. Vale per `eth0`, il telefono e le schede USB. Nel registro: "cavo attaccato a NOME".
- **`resurgo-sospendi`**: subito dopo il risveglio manda `USR1` a ogni `/run/udhcpc.*.pid`. Sulla stessa rete l'indirizzo resta; su un'altra rete `udhcpc` prova a rinnovare tre volte e dopo circa 12 secondi ne chiede uno nuovo.
- `build/prova-qemu.sh` usa `-netdev`/`-device` con id `cavo` al posto di `-nic` (stessa scheda), e stacca o riattacca il cavo (`set_link`) quando la seriale dice `MISURA cavo stacca` o `attacca`.

In più: 0 MB (lo script cresce di 1 KB, il servizio 0,3 KB). Memoria: un `sh` di BusyBox sempre acceso, 1,1 MB di RSS di cui 152 kB suoi (il resto è BusyBox condiviso); processore 2 tick in 50 secondi.

Provato in un container alpine:3.24 arm64 (`--privileged`), con lo script vero, `udhcpc` di BusyBox 1.37 e `udhcpd` (busybox-extras) in un altro spazio di rete dietro una coppia veth:

- Cavo attaccato 8 secondi dopo `udhcpc` partito senza cavo: senza il servizio l'indirizzo arriva dopo 14-15 s, con il servizio dopo 0-1 s.
- Cavo spostato su un'altra rete (10.0.1.0/24 → 10.0.2.0/24): il servizio manda `USR1`, nuovo indirizzo dopo 15 s, con strada e `/run/dns-rete` giusti.
- `USR1` come al risveglio, con la rete cambiata sotto (10.0.3.0/24): nuovo indirizzo dopo 14 s; sulla stessa rete l'indirizzo non cambia.
- Prima ho provato solo `USR1` anche per la scheda senza indirizzo: `udhcpc` lo ignora finché cerca (nel registro nessun discover fino ai 20 s), per questo il servizio lo rilancia.

`build/prova/cavo.start` (`PROVA=cavo`): dice se il servizio gira e quanta memoria usa, stacca il cavo, riaccende `eth0` senza cavo (`ifdown`/`ifup`), lo riattacca e dice dopo quanti secondi c'è l'indirizzo, poi sospende 10 s con la sveglia dell'orologio e dice l'indirizzo dopo. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

Non provato: una scheda vera e un cavo vero (alcune schede accendono `carrier` qualche secondo dopo), il servizio OpenRC dentro Resurgo, una sospensione vera con il cavo. Con l'indirizzo, un cavo spostato su un'altra rete aspetta ancora circa 12 secondi (rilanciare `udhcpc` sarebbe più veloce, ma a ogni cavo che balla toglierebbe l'indirizzo e chiuderebbe i collegamenti aperti). Le schede accese a mano senza `udhcpc` (indirizzo fisso) il servizio non le tocca.

## Controllo dei dischi all'avvio

Prima nessuno controllava i dischi: `fstab` ha il passo 2 per `/avvio` e `/var`, ma il servizio `fsck` di OpenRC non è in nessun runlevel. `resurgo-aggiorna` scrive kernel e initramfs con un nome provvisorio e poi rinomina, quindi i file restano interi, ma la corrente che manca a metà può lasciare la FAT di AVVIO sporca (le due copie della tabella diverse, cluster persi) e il kernel la monta lo stesso.

- **`resurgo-dischi`** (sysinit, prima di `localmount`): dopo aver fatto `/dev/resurgo/avvio` e `/dev/resurgo/dati` lancia `fsck.vfat -a -w` su AVVIO ed `e2fsck -p` sui dati. Su un ext4 pulito `e2fsck -p` legge solo il superblocco. Non tocca una partizione già montata (il servizio rilanciato a mano), e come prima non fa niente quando Resurgo parte da un file o dalla rete (`resurgo.vivo=`).
- **L'esito** va nel registro del kernel, perché a quel punto syslog non è ancora partito (anche il `logger` di "non trovata" che c'era già si perde): "resurgo: controllo avvio: a posto", "corretta" (fsck esce con 1, o 2 per `e2fsck`) o "errori rimasti (codice N)". Il rapporto lo copia nella sezione dei dischi.
- `build/prova/dischi.start` (`PROVA=dischi`): dice sulla seriale l'esito dell'avvio, smonta `/avvio`, cambia un byte della prima tabella FAT, rilancia il servizio due volte (deve dire "corretta" e poi "a posto") e rimonta `/avvio`. Fatta girare il 04/12/2026, vedi Le prove nella macchina virtuale.

In più: 0 MB (`dosfstools` ed `e2fsprogs` erano già nell'immagine, il servizio cresce di 1 KB). Memoria: niente che resti acceso. Tempo: 0,01 s per le due partizioni pulite in un container.

Provato in un container alpine:3.24 arm64 (`--privileged`), con la funzione vera del servizio su due file loop (FAT da 128 MB fatta come in `costruisci.sh`, ext4 da 300 MB): pulite dicono "a posto"; con un byte cambiato nella prima tabella FAT dice "corretta" ("FATs differ", cluster recuperati) e al giro dopo "a posto"; montate (`mount` di BusyBox lascia in `/proc/mounts` il nome `/dev/resurgo/...`) le salta.

Non provato: una corrente tolta davvero durante un aggiornamento, un ext4 con errori veri. Se `e2fsck` trova errori che con `-p` non può correggere lo scrive e basta: il sistema parte, e nessuno lo dice a schermo. Su un disco grande e rovinato il controllo può durare minuti con lo schermo nero.

## Il disco quasi pieno

Con `/var` pieno il sistema smette di funzionare senza dire niente: non si salvano file, le impostazioni, l'ora, gli aggiornamenti. Ora il pannello (`shell/pannello.c`, `resurgo-shell` r42) guarda una volta al minuto lo spazio libero dove sta la casa (`statvfs` sulla cartella di casa, cioè `/var`; dal vivo da file o dalla rete è la memoria). Se è quasi pieno compare accanto alla rete un pulsante "Il disco è quasi pieno: 41.8 MB liberi", e sotto i 100 MB la frase diventa rossa. Il clic apre Scaricati in File, dove di solito c'è quello che si può togliere. Quando si libera spazio il pulsante sparisce al giro dopo.

Quasi pieno vuol dire: meno del 5% libero, ma non sopra i 2 GB (su un disco da 500 GB il 5% sono 25 GB, troppi per allarmare; la stessa regola di GNOME); oppure meno di 500 MB, se sono meno di un quarto del disco (dal vivo la casa sta in memoria e su un PC con 1 GB è grande mezzo giga: senza questa condizione l'avviso ci sarebbe sempre).

In più: 0 MB, nessun processo, una trentina di righe nel pannello; il pacchetto r42 pesa 398 KB, `resurgo-pannello` 67 KB.

### Come l'ho provato

In un container alpine:3.24 arm64 col pacchetto r42 compilato, labwc 0.20 senza schermo e la casa su un tmpfs da 300 MB: con 100 MB liberi niente pulsante; riempito fino a 40 MB, entro un minuto il pulsante rosso "Il disco è quasi pieno: 41.8 MB liberi" (screenshot con `grim`); svuotato, al minuto dopo sparisce. Il pannello resta vivo. Le due frasi sono tradotte nei cinque `.po` (`msgfmt -c` senza errori).

Non provato: il clic che apre Scaricati in pcmanfm, la frase senza il rosso (con 300 MB scatta solo sotto i 75 MB, già sotto i 100), un disco vero dentro Resurgo, il contrasto alto. Non c'è una prova `PROVA=`: riempire `/var` di proposito sull'immagine rischia di rompere l'avvio della prova stessa.

## Foto dello schermo e PDF

- **Tasto Stamp**: labwc (`shell/labwc/rc.xml`) lancia `grim`, che fa la foto di tutto lo schermo e la salva in `Immagini/Schermo-AAAA-MM-GG-hhmmss.png`. Il nome della cartella e del file resta in italiano in tutte le lingue, come le altre cartelle della casa. Non si vede nessun segno che la foto è stata fatta, e non c'è il modo di fotografare solo una zona (servirebbe `slurp`, 66 KB, con Maiusc+Stamp).
- **I PDF li apre Favilla**: il WebKitGTK di Alpine ha dentro PDF.js, e i PDF dai siti li mostrava già. Ora `mimeapps.list` mette Favilla dopo Evince per `application/pdf`, e `favilla.desktop` dice che sa aprire i PDF (così compare anche in "Apri con"). Se c'è Evince, installato da Programmi, si usa quello. Favilla (r21) ora accetta anche un percorso al posto di `file://`: da File i PDF arrivavano come `/home/.../foglio.pdf` e WebKit diceva che non poteva mostrarli. `resurgo-apri` non chiede più Evince perché trova Favilla prima.

In più: `grim` 66 KB (le librerie che usa c'erano già). Favilla per i PDF: 0 MB, ma un PDF aperto tiene acceso WebKit, circa 130 MB di memoria in più in un container (Evince ne vuole meno, sui PC con 1 GB conviene ancora).

Provato in un container alpine:3.24 arm64 con `resurgo-shell` r43 e `favilla` r21, labwc 0.20 senza schermo: `wtype -k Print` salva la foto in `Immagini`; `gio mime application/pdf` dice `favilla.desktop`; `gio open` su un PDF apre Favilla con PDF.js (barra in italiano, pagina giusta, foto con `grim`). Non provato: il tasto vero su una tastiera vera dentro Resurgo, il doppio clic in File, un PDF grande o con moduli, la stampa del PDF da PDF.js, la memoria su un PC vecchio.

## Le prove nella macchina virtuale

04/12/2026. Immagine aarch64 costruita sul Mac come sempre (`costruisci.sh` in un container alpine:3.24 arm64, col repository nostro: mesa r100, mantice r9, favilla r21, `resurgo-shell` r45): "aarch64 v1: disco 663 MB (sistema 275 MB in partizioni da 1024), aggiornamento 212 MB". Prima, sul ramo delle lingue, era 669 MB (sistema 281 MB), aggiornamento 225 MB: le cose di questo ramo pesano pochi KB e il resto della differenza viene dai pacchetti di Alpine aggiornati. Docker Desktop oggi non montava le cartelle del Mac (`mkdir /host_mnt: file exists`), quindi ho copiato il progetto nel container con `docker cp`, senza `-v`.

Le prove sono girate in QEMU senza KVM (`prova-qemu.sh aarch64`, 1 GB, 2 processori, disco da 4 GB), tre-cinque insieme. Tutte arrivano al desktop.

- `PROVA=shell`, la prova generale: benvenuto, menu, quattro pagine delle impostazioni a schermo, i permessi di doas giusti, 0 errori di GTK.
- `PROVA=dischi`: all'avvio AVVIO e dati "a posto"; con la FAT sporcata "corretta" e poi "a posto"; `/avvio` si rimonta. `fsck.vfat -a` lascia in AVVIO il file `FSCK0000.REC` coi cluster recuperati: non dà fastidio a GRUB, resta lì.
- `PROVA=blocco`: `/etc/shadow` collegato a `/var`, `/etc` in sola lettura, password messa via doas (`$6$`), argomenti in più rifiutati, swaylock col segnale: 9 MB, 1,5 MB di memoria disponibile in meno. Il secondo segnale non apre un secondo blocco. La prova contava due swaylock perché swaylock ha un figlio che controlla la password: ora conta solo quelli che non sono figli di un altro swaylock.
- `PROVA=cavo`: il servizio guarda (1 MB), staccato il cavo l'indirizzo va via, riattaccato torna dopo 3 secondi con la strada. La sospensione non l'ha provata: l'orologio della macchina virt di QEMU non ha la sveglia.
- `PROVA=dispositivi`: la chiavetta si monta in `/run/media/CHIAVETTA` e si apre in File, l'utente ci scrive, "togli" dice 2 col file aperto e 0 dopo, riattaccata il file c'è ancora, staccata senza toglierla sparisce dall'elenco. 749 MB liberi alla fine.
- `PROVA=copia`: qui c'era un difetto. La chiavetta di QEMU è formattata intera, senza partizioni, e il kernel vede anche una `sda1` finta con lo stesso uuid; udev dava `/dev/disk/by-uuid` a `sda1`, montata era `sda`, e quando la si riattaccava `resurgo-copia` non la riconosceva più (niente copia da sola, a mano usciva con 2). Ora vale anche il collegamento a una partizione del disco montato intero (`resurgo-shell` r45). Rifatta: riattaccata la chiavetta la copia parte da sola, il file c'è, 0 errori, a mano esce con 0.
- `PROVA=orologio`: fuso italiano, ora presa da internet; senza Windows l'orologio del computer è in UTC, con `windows_efi` in grubenv passa all'ora locale, tolto torna in UTC.
- `PROVA=portale`: col finto albergo `/run/resurgo-portale` ha l'indirizzo e Favilla si apre da sola; tolto, il file sparisce entro 30 secondi.
- `PROVA=telefono` e `PROVA=webcam`: sul kernel virt di aarch64 non ci sono i driver USB di rete né quelli delle webcam (0 moduli), quindi qui dicono solo questo. Vanno rifatte su x86_64 col kernel lts.

`prova-qemu.sh` si fermava solo con "MISURA fine", ma le prove nuove scrivono "MISURA 95 s: fine" e aspettavano tutto il tempo: ora vale anche quella.

## Cosa manca

- ~~Favilla non sa ancora scaricare file~~: fatto il 02/12/2026, vedi [modalita-web.md](modalita-web.md).
- ~~Gli aggiornamenti da internet~~: fatto il 03/12/2026, vedi sopra. Manca la prova dentro Resurgo con un rilascio vero su GitHub, e non si riconoscono le reti a consumo.
- ~~Un controllo della partizione AVVIO (FAT) all'avvio~~: fatto il 04/12/2026, anche per i dati, vedi sopra. `PROVA=dischi` passa; manca la prova con la corrente tolta davvero; gli errori che restano finiscono solo nel registro e nel rapporto, non a schermo.
- ~~Le altre lingue~~: fatto il 03/12/2026, vedi sopra. Manca la prova a schermo (benvenuto, impostazioni, installatore, desktop che riparte, tastiera); manca il controllo nell'immagine che la cartella `en` abbia i nostri `.mo`; restano in italiano le cartelle della casa, le righe di mantice e i siti delle app web; la tastiera non si sceglie a parte dalla lingua.
- ~~La sospensione sui portatili~~: fatto il 03/12/2026, vedi sopra. Manca la prova con `PROVA=sospensione` e su un portatile vero (coperchio, tasto di accensione, risveglio di wi-fi, audio e schermo); con le cuffie bluetooth si sospende anche mentre suona.
- ~~I video senza WebKit~~: fatto il 03/12/2026, Favilla li apre in mpv (programma Video dai siti), vedi [modalita-web.md](modalita-web.md). La scheda video decodifica solo sui PC Intel (driver i965 nel programma, sugli x86); su Radeon, NVIDIA e aarch64 decodifica il processore finché il nostro mesa non ha `gallium-va`. Manca la prova dentro Resurgo e su un PC vero.
- ~~L'ora giusta sui PC con la pila dell'orologio scarica~~: fatto il 03/12/2026, vedi sopra. Manca la prova vera con `PROVA=ora`.
- ~~Il fuso orario e l'orologio con Windows sullo stesso disco~~: fatto il 04/12/2026, vedi sopra. `PROVA=orologio` passa; manca la prova con un Windows vero; il fuso segue la lingua e non si sceglie; dalla chiavetta il kernel scrive l'orologio in UTC; l'ora dentro Favilla e Firefox non è provata a schermo.
- ~~Audio e Bluetooth~~: fatto il 03/12/2026, vedi sopra. Manca la prova su un PC vero (suono, cuffie bluetooth), le tastiere bluetooth che chiedono un codice e il firmware bluetooth Broadcom BCM20702.
- ~~Stampare~~: fatto il 03/12/2026, vedi sopra. Manca la prova con una stampante vera e la pagina a schermo; le stampanti vecchie in rete (senza IPP) non si trovano e una stampante non si toglie dalla pagina.
- ~~I preferiti dei browser di Windows~~: fatto il 03/12/2026, l'installatore li porta nella nuova scheda di Favilla e in `Da Windows/Preferiti.html`, vedi [installazione-progetto.md](installazione-progetto.md). Manca la prova con un Windows vero e con Favilla dentro Resurgo.
- Gli scatti nella finestra del Mac non li ho misurati da fuori: dentro Resurgo il processore è quasi fermo.
- ~~Testo grande e contrasto alto~~: fatto il 03/12/2026, vedi sopra. Manca la prova a schermo (GTK che cambia subito, labwc, lo zoom di Favilla) e i programmi non GTK non li seguono.
- ~~Wi-Fi con la pagina di accesso (albergo, treno, biblioteca)~~: fatto il 04/12/2026, vedi sopra. `PROVA=portale` passa; manca la prova con un portale vero; non si riconoscono le reti che non lasciano passare nessun DNS.
- Videochiamate in Favilla: non si possono fare, il WebKitGTK di Alpine è senza WebRTC e senza getUserMedia (provato il 04/12/2026, vedi sopra). Favilla manda le chiamate a Firefox o LibreWolf, e nell'immagine ci sono i driver delle webcam USB. Manca la prova con una webcam vera e con `PROVA=webcam` su x86_64 (il kernel virt di aarch64 non ha i driver).
- ~~Chiavette, dischi esterni e telefoni~~: fatto il 04/12/2026, vedi sopra. `PROVA=dispositivi` passa; manca la prova con chiavette, dischi USB, schede SD e telefoni veri; i dischi ext4 già usati altrove restano del proprietario di prima, un NTFS ibernato si apre in sola lettura e lo dice solo la copia, le partizioni del disco interno non si aprono da File.
- ~~Copia di sicurezza dei documenti~~: fatta il 04/12/2026, vedi sopra. `PROVA=copia` passa (dopo aver corretto i dischi senza partizioni); manca la prova con un disco vero; i file cancellati dal computer restano nella copia (servirebbe rsync); niente barra di avanzamento; sui dischi ext4 già usati altrove non si scrive; non si sceglie quali cartelle copiare.
- ~~Password e blocco dello schermo~~: fatto il 04/12/2026, vedi sopra. `PROVA=blocco` passa; manca una sospensione vera col blocco e il clic nella pagina; la password non cifra il portachiavi e non si toglie dalla pagina.
- ~~Internet dal telefono col cavo~~: fatto il 04/12/2026, vedi sopra. Manca `PROVA=telefono` su x86_64 (il kernel virt di aarch64 non ha i driver) e la prova con un telefono vero (Android e iPhone); la rete del telefono non si riconosce come rete a consumo; i modem USB wwan non vanno.
- ~~La rete via cavo dopo la sospensione e col cavo attaccato dopo~~: fatto il 04/12/2026, vedi sopra. `PROVA=cavo` passa, tranne la sospensione (QEMU aarch64 non ha la sveglia); manca la prova con una scheda e un cavo veri; un cavo spostato su un'altra rete prende il nuovo indirizzo dopo circa 12 secondi.
- ~~Un avviso quando il disco della casa è quasi pieno~~: fatto il 04/12/2026, vedi sopra. Manca la prova del clic su Scaricati e dentro Resurgo con un disco vero; si apre solo Scaricati, non c'è una pagina che dica cosa occupa spazio; il pannello non guarda AVVIO né gli altri dischi.
- ~~Foto dello schermo col tasto Stamp e un lettore PDF di partenza~~: fatto il 04/12/2026, vedi sopra. Manca la prova dentro Resurgo con una tastiera vera e il doppio clic in File; niente foto di una zona sola né avviso che la foto è fatta; un PDF in Favilla usa più memoria di Evince.
