# Installare Resurgo: il progetto

30/11/2026. Questo documento fissa cosa devono rispettare tutti i pezzi dell'installazione: la chiavetta, il programma per Windows e la rete. La guida per chi installa è un'altra (`docs/installare.md`).

## Tre strade, un installatore solo

Tutte e tre finiscono nello stesso installatore, che gira dentro Resurgo:

- **dalla chiavetta**: il PC parte dalla chiavetta, Resurgo gira da lì e propone di installarsi;
- **da dentro Windows**: un programma per Windows libera spazio sul disco (lo fa Windows stesso), copia Resurgo in `C:\Resurgo\` e aggiunge Resurgo al menu di avvio. Al riavvio Resurgo parte da quei file e l'installatore usa lo spazio liberato;
- **dalla rete**: un PC con Resurgo condivide il suo sistema in rete. Il PC da installare parte dalla rete (PXE), Resurgo gira dalla rete e l'installatore fa il resto.

L'installatore ha due parti: il motore (`/usr/sbin/resurgo-installa-disco`, gira come root, nessuna interfaccia) e la finestra (`resurgo-installa`, GTK come il resto della shell). La finestra non tocca i dischi: chiede tutto al motore.

## Il disco installato

Quattro partizioni, come sulla chiavetta:

| partizione | contenuto | grandezza |
| --- | --- | --- |
| AVVIO | FAT32: GRUB, `grub.cfg`, `grubenv`, kernel e initramfs dei due sistemi in `/A` e `/B`, i rapporti | 128 MB |
| sistemaA | il sistema in erofs | 1 GiB |
| sistemaB | vuota finché non arriva un aggiornamento | 1 GiB |
| dati | ext4: `/var`, con le case | il resto |

- **Tabella**: GPT sui PC UEFI, MBR sui PC col BIOS, come la tabella che il disco ha già quando ci sono altri sistemi. Su MBR con Windows le partizioni primarie possono non bastare (sono al massimo quattro): allora Resurgo va in una partizione estesa, con le sue quattro come logiche.
- **Riconoscere le proprie partizioni**: con la chiavetta ancora attaccata ci sono due AVVIO, due sistemaA, due dati. Le etichette non bastano più. `grubenv` contiene `parteA` e `parteB` (PARTUUID dei due sistemi) e `avvio` (UUID della FAT di AVVIO). GRUB cerca AVVIO per UUID. `resurgo-aggiorna` trova la partizione da scrivere con `parte$NUOVO`. Se queste variabili mancano (immagini vecchie) si torna al comportamento di prima.
- **Cambiato rispetto al primo progetto (30/11, motore):** `root=PARTUUID=` non funziona con l'initramfs di Alpine. `nlplug-findfs` trova il dispositivo, ma poi l'init fa `mount PARTUUID=... /sysroot` con il `mount` di busybox, che conosce solo `LABEL=` e `UUID=` (anche `findfs` di busybox). Allora:
  - ogni sistema scritto su un disco riceve un **UUID erofs nuovo** (16 byte a 1024+48 nel superblocco, come l'etichetta: si può perché il sistema è fatto con `nosbcrc`). Lo scrivono `costruisci.sh` (sistema A dell'immagine), il motore (sistema A del disco installato) e `resurgo-aggiorna` (il sistema che scrive). Va in `grubenv` come `uuidA`/`uuidB`, e GRUB passa `root=UUID=$uuidX`. Due dischi aggiornati alla stessa versione non si confondono;
  - `grubenv` ha anche `dati` (UUID dell'ext4 dei dati). GRUB passa `resurgo.avvio=UUID=... resurgo.dati=UUID=...`. Il servizio `resurgo-dischi` (sysinit, prima di localmount) li trova con `findfs` e fa `/dev/resurgo/dati` e `/dev/resurgo/avvio`, che sono in `fstab` al posto delle etichette. Senza queste variabili usa ancora le etichette;
  - `parteA`/`parteB` restano PARTUUID: servono a `resurgo-aggiorna` per trovare la partizione da scrivere, che può essere vuota. Prima di scrivere controlla anche che `parte$ATTIVO` sia proprio la partizione montata su `/`: se no, AVVIO non è la sua e si ferma;
  - sul disco installato `grubenv` ha `installato=1` (così il motore sa che `dal_vivo` è `installato`), e `windows=<UUID NTFS>` (BIOS) o `windows_efi=<UUID della ESP>` (UEFI) quando c'è Windows. `grub.cfg` è lo stesso per immagine e disco installato (`/usr/share/resurgo/grub.cfg` nel sistema): con `windows` o `windows_efi` mostra il menu di cinque secondi.
- **Chi usa `/var` in memoria** (`resurgo.vivo=file:` e `nbd:`): `fstab` monta `/dev/resurgo/dati`. Se l'initramfs monta `/var` da solo, `resurgo-dischi` non serve, ma localmount proverà a montare `/dev/resurgo/dati` se il collegamento c'è: senza `resurgo.dati=` cerca `LABEL=dati`, e con una chiavetta Resurgo attaccata la troverebbe. In quei modi conviene passare `resurgo.dati=none` (non si trova, niente collegamento) o togliere la riga.
- **GRUB**: il motore genera GRUB per quel disco con `grub-mkimage`/`grub-mkstandalone`, con dentro la ricerca per UUID. Sul BIOS: `boot.img` nell'MBR e `core.img` nel buco dopo l'MBR. Su UEFI senza Windows: AVVIO è la partizione di sistema EFI e GRUB va in `EFI/BOOT/BOOTX64.EFI` (o `BOOTIA32.EFI`). Su UEFI con Windows: GRUB va nella partizione EFI di Windows, in `EFI/Resurgo/`, e si aggiunge una voce di avvio con `efibootmgr`, messa prima di Windows. Il menu di GRUB allora mostra anche Windows.
- **Con Windows sul BIOS**: GRUB nell'MBR, con un menu di cinque secondi: Resurgo (predefinito) e Windows (che riparte dal settore di avvio della partizione di Windows).

## Lo spazio

- Resurgo ha bisogno di almeno 5 GiB: 128 MB di AVVIO, i due sistemi da 1 GiB e almeno 2,8 GiB per i dati. Ne consiglio almeno 20.
- Quando resta accanto a Windows, a Windows resta lo spazio che usa più un margine: il più grande tra 10 GiB e il 15% di quello che usa. Il resto si può dare a Resurgo.
- Windows non si può restringere quando:
  - è ibernato o ha l'avvio rapido attivo: il disco risulta "sporco". La finestra spiega di spegnere Windows del tutto (Maiusc + Arresta), oppure lo fa il programma per Windows;
  - è cifrato con BitLocker;
  - `ntfsresize` trova errori: si consiglia di far partire `chkdsk` da Windows.
- La finestra mostra sempre lo spazio in GB, con una barra del disco prima e dopo.

## I documenti di Windows

Se c'è un Windows, l'installatore può copiare le cartelle di ogni utente (Desktop, Documenti, Immagini, Musica, Video, Download) nella casa di Resurgo, sotto `Da Windows/<nome utente>/`. Con "accanto a Windows" la copia è diretta. Con "usa tutto il disco" i documenti vanno copiati prima di cancellare Windows. Si copiano nei dati della chiavetta, che si allargano a tutta la chiavetta, e da lì finiscono nel disco installato. Se lo spazio non basta, il piano lo dice prima di cominciare.

Con i documenti vengono anche i preferiti dei browser di ogni utente: Chrome ed Edge (il file `Bookmarks` di ogni profilo), Firefox (`places.sqlite`) e Internet Explorer (i file `.url` in `Favorites`). Valgono anche le cartelle di Windows XP, comprese quelle tradotte dell'XP italiano (`Impostazioni locali/Dati applicazioni`, `Dati applicazioni`, `Preferiti`), cercate senza badare a maiuscole e minuscole. Finiscono in due posti: nei preferiti di Favilla (`~/.local/share/favilla/preferiti`, vedi [modalita-web.md](modalita-web.md)), accanto a quelli che c'erano, e in `Da Windows/Preferiti.html`, nel formato che Firefox e LibreWolf sanno importare. Solo indirizzi http e https, senza doppioni dello stesso browser. Per leggere i database non serve `sqlite3` (2 MB): c'è `favilla-sql`, una cinquantina di righe di C nel pacchetto di Favilla che usa la libsqlite3 già voluta da WebKit. Il json di Chrome lo legge `json_tree` di sqlite. `places.sqlite` si copia prima di leggerlo, insieme al suo `-wal`, dove stanno i preferiti che Firefox non ha ancora riversato. La copia si fa nella cartella `Da Windows` sul disco di arrivo e poi si cancella, non in `/run`: `places.sqlite` tiene anche la cronologia, spesso decine di MB, e `/run` sta in RAM ed è un quinto della memoria. Se lì non c'è spazio per la copia, i preferiti di quel profilo Firefox si saltano. Provato solo con database piccoli, non con una cronologia grande. Nell'immagine pesa 67 KB (aarch64).

Provato il 03/12/2026 in un container alpine arm64 con le funzioni vere dell'installatore e `favilla-sql` del pacchetto: un finto Windows 10 con due profili di Chrome (con un doppione, una cartella, un titolo con tab, `&` e `<`, un `javascript:`), Edge, un Firefox con un preferito solo nel `-wal` e uno `place:`, i `.url` con `URL=` e `url=` e una sottocartella; poi un finto XP italiano. Tutto al posto giusto, i doppioni via, il `javascript:` e il `place:` scartati, l'html con l'escape. Non provato: un Windows vero, i nomi con lettere accentate su ntfs-3g, il vecchio Edge (prima del 2020, che tiene i preferiti in un database ESE che non si legge) e i Chrome portatili.

## Il motore: `resurgo-installa-disco`

Gira come root (la finestra lo chiama con `doas -n`). Tre comandi.

`resurgo-installa-disco elenca` scrive un oggetto JSON:

```json
{
  "firmware": "bios|uefi",
  "dal_vivo": "chiavetta|windows|rete|installato",
  "disco_di_avvio": "/dev/sdb",
  "ram_mb": 1024,
  "dischi": [
    {
      "dev": "/dev/sda",
      "modello": "ST500DM002",
      "byte": 500107862016,
      "rimovibile": false,
      "tabella": "dos|gpt|",
      "primarie_libere": 2,
      "libero_byte": 0,
      "sistemi": [
        {"tipo": "windows", "nome": "Windows 7", "partizione": "/dev/sda2",
         "byte": 499000000000, "usati_byte": 61000000000, "cedibili_byte": 420000000000,
         "ridimensionabile": true, "motivo": "",
         "utenti": [{"nome": "Mario", "documenti_byte": 4200000000}]}
      ]
    }
  ]
}
```

`cedibili_byte` è il massimo che Windows può dare a Resurgo (0 se non si può restringere). `motivo` spiega in italiano, con parole normali, perché un sistema non si può ridimensionare. Il disco da cui Resurgo sta girando c'è, senza la possibilità di installarci sopra; dalla chiavetta ha anche `"rimovibile": true` (le chiavette usb non sempre lo dicono al kernel). Su un Resurgo installato il suo disco resta `"rimovibile": false`. Partito da `C:\Resurgo` (`dal_vivo` `windows`) è proprio il disco su cui si installa, nello spazio liberato.

`resurgo-installa-disco piano --disco /dev/sda --modo tutto|accanto|libero [--resurgo-gb N] [--documenti]` non tocca niente e scrive:

```json
{
  "ok": true,
  "motivo": "",
  "resurgo_byte": 64424509440,
  "windows_byte_prima": 499000000000,
  "windows_byte_dopo": 434000000000,
  "dati_byte": 61000000000,
  "documenti_byte": 4200000000,
  "passi": ["Windows passa da 499 GB a 434 GB", "Resurgo prende 64 GB", "..."]
}
```

- `tutto`: cancella il disco.
- `accanto`: restringe Windows di `--resurgo-gb`.
- `libero`: usa lo spazio non partizionato che c'è già, per esempio quello liberato dal programma per Windows.

`resurgo-installa-disco installa` (stessi argomenti) scrive righe:

```
PASSO 2 7 Restringo Windows
PERCENTO 35
FATTO Resurgo è installato. Togli la chiavetta e riavvia.
ERRORE Windows non si è ristretto: è ancora tutto com'era.
```

Esce con 0 se è andata. Ogni ERRORE dice anche in che stato è rimasto il disco. Prima di scrivere qualsiasi cosa il motore rifà i controlli del piano.

## La finestra: `resurgo-installa`

Sta in `shell/installa.c`, nel pacchetto resurgo-shell. Pagine: dove (i dischi, senza `disco_di_avvio`), come (accanto, libero, tutto), spazio (solo accanto), documenti (solo se Windows ha utenti con documenti), riepilogo (i `passi` del piano), avanzamento, fine. Da tastiera: Alt+A avanti, Alt+D indietro, Alt+I installa, frecce sul cursore dello spazio.

Cose decise scrivendola, che il motore deve rispettare:

- `--resurgo-gb N` è in GB da 1000³, gli stessi che la finestra mostra, sempre con una cifra dopo la virgola sotto i 10 GB. Il cursore va a GB interi, da 6 (i 5 GiB minimi arrotondati in su).
- Il massimo del cursore è `cedibili_byte` di Windows; la proposta è quella del motore, metà di `cedibili_byte` e almeno 20 GB se ci sono. Poi chiede il piano: se il piano dice `"ok": false`, mostra `motivo` in rosso e Installa resta spento.
- `motivo` (di un sistema e del piano) viene mostrato così com'è: deve dire anche cosa fare, per esempio "Accendi Windows e spegnilo tenendo premuto Maiusc mentre clicchi Arresta".
- La riga `FATTO` viene mostrata così com'è: deve dire cosa fare dopo (dalla chiavetta "Togli la chiavetta e riavvia", dalla rete o da Windows qualcos'altro).
- Una riga `ERRORE` vale come esito anche se il motore poi esce con 0; senza `FATTO` né `ERRORE`, o con un'uscita diversa da 0, la finestra dice che l'installazione non è riuscita. Tutte le righe del motore finiscono in `/tmp/resurgo-installa.log`.
- La finestra chiama `doas -n /usr/sbin/resurgo-installa-disco` (regola in `/etc/doas.d/resurgo-installa.conf`, scritta da `build/costruisci.sh` insieme al motore, senza password e con qualsiasi argomento). L'utente non ha password nemmeno sul sistema installato: il motore deve rifiutare `installa` quando `dal_vivo` è `installato`, e scrivere solo sul disco indicato, mai su quello da cui gira.
- La voce di menu "Installa Resurgo" e il pulsante nel benvenuto compaiono solo dal vivo: `resurgo.vivo=` nella riga del kernel, oppure `/` su un disco usb o rimovibile (`shell/dal-vivo.h`; `RESURGO_DAL_VIVO=1` o `0` lo forza). Con `resurgo.vivo=` la finestra parte da sola al posto del benvenuto (`shell/labwc/autostart`).
- `RESURGO_MOTORE=percorso` fa usare un altro motore, senza doas. Il motore finto per le prove è `build/prova/motore-finto` (casi `MOTORE_CASO=win7|ibernato|vuoto|piccolo`), la prova è `PROVA=installa` con `DISCO=usb` in `prova-qemu.sh`.

## Resurgo che gira da un file o dalla rete

L'initramfs di Resurgo sa far partire il sistema anche da:

- `resurgo.vivo=file:<UUID della partizione>:<percorso>`: un file sistema.img (erofs) dentro una partizione NTFS o FAT, montato in loop. Serve al programma per Windows;
- `resurgo.vivo=nbd:<ip>:<porta>`: il sistema esportato in rete con nbd. Serve all'installazione in rete.

In questi casi `/var` è in memoria (tmpfs), parte da una copia di `/var` presa quando l'immagine è stata costruita (`/usr/share/resurgo/var-iniziale.tar`), e al desktop parte da sola la finestra dell'installatore. Dalla chiavetta invece Resurgo gira normalmente, e l'installatore si apre dal benvenuto o dal menu.

Come funziona: `build/sistema/initramfs-vivo` è letto dall'init di Alpine prima di cercare la radice. Prepara il dispositivo (loop sul file, o `nbd-client` dopo il DHCP) e lo passa come `root=`, con `overlaytmpfs`: il sistema erofs sta in `/media/root-ro` e sopra c'è un overlay in memoria. Prima di `switch_root` monta `/var` in tmpfs e toglie da `fstab` le partizioni di Resurgo (con un altro Resurgo attaccato monterebbe le sue); anche `resurgo-dischi` non fa niente. Il motore vede il sistema in `/media/root-ro` e dice `dal_vivo` `windows` o `rete`.

Con `file:` la partizione è montata in sola lettura (`ntfs3`, o `vfat`) e resta in `/media/vivo`: lì, accanto a `sistema.img`, il programma per Windows lascia `scelte.json`. L'UUID è quello che mostra `blkid` (per NTFS sono 16 cifre esadecimali, il numero di serie del volume, maiuscole o minuscole va bene), il percorso parte dalla radice della partizione con `/`, per esempio `resurgo.vivo=file:0772DAF97D08D769:/Resurgo/sistema.img`.

GRUB 2.14 non sa caricare un kernel da NTFS: le letture fino a 64 byte di un file non residente falliscono con `run offset out of range` (`fs/ntfs.c`, `read_data`). Per questo kernel e initramfs stanno in un'immagine FAT, `avvio.img`, che GRUB apre con `loopback` e legge a settori interi:

```
loopback avvio /Resurgo/avvio.img
linux (avvio)/vmlinuz resurgo.vivo=file:<UUID>:/Resurgo/sistema.img modules=erofs quiet
initrd (avvio)/initramfs
boot
```

La prova è `build/prova-vivo.sh file` (vedi lì come si fanno `avvio.img` e GRUB nell'MBR).

## La rete

Sul PC che condivide: `resurgo-condividi` (anche come pulsante nelle impostazioni) avvia:

- dnsmasq in modalità proxy DHCP, che non disturba il router di casa: risponde solo alle richieste di avvio da rete;
- un server TFTP con GRUB per la rete (BIOS e UEFI), il kernel e l'initramfs;
- nbd-server, che esporta in sola lettura la partizione del sistema in uso.

Il PC da installare va acceso "dalla rete" (di solito F12 o una voce nel BIOS). GRUB per la rete (`/usr/share/resurgo/rete/core.0` per il BIOS, `efi.0` per UEFI) è fatto da `costruisci.sh` con i moduli dentro, e legge `grub/grub.cfg` che `resurgo-condividi` scrive quando parte, con `resurgo.vivo=nbd:<questo pc>:10809`. Il servizio non parte da solo: lo accendono le impostazioni (pagina "Altri computer") con `doas rc-service resurgo-condividi start|stop`. La prova è `build/prova-vivo.sh rete`: un router finto, il server, e un PC che parte dalla rete, installa Resurgo sul suo disco vuoto col motore e riparte da lì. Provato in QEMU il 30/11 (BIOS, kernel virt, 1 GB di RAM): il client arriva al desktop con l'installatore aperto 19,6 secondi dopo l'avvio del kernel (53 secondi dall'accensione alla fine della prova, installazione compresa), usa 138 MB di RAM con `/var` in memoria; l'installazione sul disco vuoto (modo `tutto`) dura 3,4 secondi, e il disco poi parte da solo (desktop a 14,3 secondi). Da un file: desktop a 18,8 secondi, 134 MB di RAM. Foto: `foto/vivo-file.png`, `foto/rete-client.png`.

Due cose trovate provando. GRUB per la rete legge la configurazione dal server TFTP che gli dice il DHCP del router, non da questo PC: per questo `resurgo-condividi` fa GRUB quando parte, con `(tftp,<indirizzo>)/grub` dentro. E iPXE (QEMU e alcune schede) non riceve la risposta del menu PXE sulla porta 4011: a lui dnsmasq dà subito il file di avvio (`dhcp-boot`, riconosciuto dalla classe utente `iPXE`). UEFI dalla rete non è provato: l'OVMF di Alpine non parte dalla rete.

## Il programma per Windows

Sta in `windows/`, e funziona da Windows 7 SP1 a Windows 11. È uno script PowerShell con una finestra (WinForms), lanciato da `Installa Resurgo.cmd`, che chiede i permessi di amministratore. Nessun programma da compilare. Fa queste cose:

1. **Controlla:** che ci sia abbastanza spazio, che il disco non sia cifrato con BitLocker, che tipo di avvio ha il PC, e se l'avvio rapido o l'ibernazione sono attivi. Se lo sono, li spegne, ma solo col permesso dell'utente.
2. **Fa scegliere quanto spazio dare a Resurgo,** con le stesse regole di sopra.
3. **Restringe C:** con gli strumenti di Windows (`diskpart shrink`), che lo fanno anche col disco in uso.
4. **Copia** `avvio.img` (kernel e initramfs in FAT, vedi sopra perché), `sistema.img` e GRUB in `C:\Resurgo\`, e scrive lì le scelte fatte (`scelte.json`).
5. **Aggiunge Resurgo all'avvio:**
   - BIOS: una voce nel menu di Windows che carica GRUB (`bcdedit`, applicazione `bootsector` con `lnxboot.img` più `core.img`);
   - UEFI: GRUB nella partizione EFI e una voce di avvio.
6. **Riavvia,** se l'utente vuole.

L'installatore, avviato con `resurgo.vivo=file:...`, propone il disco di Windows e il modo `libero` sullo spazio liberato, e da `/media/vivo/Resurgo/scelte.json` prende la scelta dei documenti. Alla fine non cancella niente su NTFS: rimonta `/media/vivo` in scrittura solo per **rinominare** `sistema.img` in `sistema.img.installato` (cambia solo il nome nella tabella di NTFS, i dati del file, che è ancora la radice del sistema in uso, non si muovono) e lo rimette in sola lettura. Il resto lo fa Windows al primo avvio: la pulizia (sotto) non trova più `sistema.img` e toglie la cartella e la voce nel menu di Windows. È la via sicura: niente cancellazioni su NTFS da Linux mentre il file è in uso, e niente modifiche al BCD da Linux. Se il rimontaggio non riesce (Windows non spento del tutto), resta tutto com'è e la riga `FATTO` dice di togliere la cartella con "Togli Resurgo".

### Come è fatto (30/11/2026)

I file, in `windows/`: `Installa Resurgo.cmd` (chiede l'amministratore con `Start-Process -Verb RunAs` e lancia `installa.ps1` con `-STA -ExecutionPolicy Bypass`), `installa.ps1` (la finestra), `pulisci.ps1` (toglie tutto), `LEGGIMI.txt` (la guida per chi lo usa). `build/pacchetto-windows.sh x86_64` mette accanto al programma, in `out/windows-x86_64/`, i file di Resurgo presi da un disco costruito: `sistema.img` (solo i blocchi di erofs della partizione sistemaA, circa 400 MB), `avvio.img` (FAT con `vmlinuz` e `initramfs` da `AVVIO/A`), `resurgo.ldr` (GRUB per il BIOS: `lnxboot.img` più `core.img`), `grubx64.efi` (GRUB per UEFI), `grub.cfg`, `versione.txt`, l'icona.

- **GRUB** per UEFI ha dentro solo tre righe: cerca il file `/Resurgo/sistema.img` su tutti i dischi e legge `/Resurgo/grub.cfg` (per il BIOS vedi sotto: la stessa `grub.cfg` sta in `avvio.img`). Lì `probe --fs-uuid` dà l'UUID di C:, `loopback avvio /Resurgo/avvio.img` apre il FAT col kernel e il kernel parte con `resurgo.vivo=file:<uuid>:/Resurgo/sistema.img modules=erofs`. **L'UUID di NTFS che dà GRUB è in minuscolo** (16 cifre), `blkid` lo scrive in maiuscolo: l'initramfs lo deve confrontare senza badare alle maiuscole.
- **BIOS**: bootmgr carica come settore di avvio solo un file piccolo: con un `resurgo.ldr` da 150 KB (GRUB con tutti i moduli dentro) dice `0xc000007b`. Per questo `core.img` ha dentro solo `biosdisk part_msdos part_gpt ntfs fat loopback search` (43 KB con `lnxboot.img`): cerca `/Resurgo/avvio.img`, lo apre con `loopback` e prende da lì (`prefix=(avvio)/grub`) i moduli e `grub.cfg`, che stanno dentro `avvio.img`. Da NTFS GRUB legge solo `avvio.img`, a settori interi. La voce si fa con `bcdedit /create /d "Resurgo" /application bootsector`, `device partition=C:`, `path \Resurgo\resurgo.ldr`, `/displayorder /addlast`. Windows resta la voce predefinita: Resurgo si sceglie nel menu di Windows.
- **UEFI**: GRUB va in `\EFI\Resurgo\dawindows.efi` nella partizione EFI (montata con `mountvol S: /S`), la voce con `bcdedit /copy {bootmgr} /d "Resurgo"` e `path`, messa prima di Windows in `{fwbootmgr}`. Il menu di GRUB mostra Windows (predefinito, 10 secondi) e Resurgo. Il nome `dawindows.efi` è apposta diverso da quello che metterà l'installatore in `EFI/Resurgo/`: la pulizia toglie solo il suo. Con Secure Boot attivo il programma si ferma e spiega come spegnerlo (GRUB non è firmato).
- **Lo spazio**: usati = dimensione di C: meno lo spazio libero, più i file di Resurgo da copiare. Margine = il più grande tra 10 GiB e 15% degli usati. Il massimo per Resurgo è il più piccolo tra "C: meno usati meno margine" e quello che `diskpart shrink querymax` dice di poter liberare (meno i file da copiare), arrotondato al GiB sotto. Sotto 5 GiB non si installa, e la finestra dice quale dei due limiti è il problema e cosa fare. Su MBR con già quattro partizioni primarie si ferma.
- **L'ordine**: prima copia i file (se la copia va male, basta cancellarli), poi restringe C: (`shrink desired=N minimum=N`, controllando dopo che C: sia davvero più piccola), poi la voce di avvio, poi `scelte.json`. Se un passo va male rimette tutto com'era: toglie voce e file e, se C: era già stata ristretta, la riallarga con `extend`.
- **`C:\Resurgo\scelte.json`** (UTF-8 senza BOM): `versione`, `firmware` (bios|uefi), `tabella` (dos|gpt), `disco_windows` (numero del disco per Windows), `resurgo_byte`, `windows_byte_prima`, `windows_byte_dopo`, `documenti` (true se l'utente vuole i documenti in Resurgo), `voce_avvio` (il GUID della voce), `file_efi`, `data`.
- **La pulizia**: `%ProgramData%\Resurgo\` tiene `voce.txt` e una copia di `pulisci.ps1`, che parte a ogni avvio di Windows (operazione pianificata "Resurgo", come SYSTEM). Finché `C:\Resurgo\sistema.img` c'è non fa niente. Quando non c'è più toglie la voce di avvio, `dawindows.efi`, la cartella e se stessa. Così **all'installatore di Resurgo basta rinominare `C:\Resurgo\sistema.img`**: la cartella e la voce nel menu di Windows spariscono al primo avvio di Windows, senza toccare il BCD da Linux. Il pulsante "Togli Resurgo" fa la stessa cosa subito. Lo spazio liberato resta libero, e la finestra dice come ridarlo a Windows (Gestione disco, Estendi volume).
- **Ibernazione**: se `HibernateEnabled` è 1 o c'è `hiberfil.sys`, la finestra chiede il permesso e fa `powercfg /h off` (spegne anche l'avvio rapido).
- **BitLocker**: `Win32_EncryptableVolume` (vale anche per la cifratura del dispositivo di Windows 11 Home), e `manage-bde -status` dove WMI non c'è.
- **BIOS o UEFI**: `$env:firmware_type` da Windows 8, su Windows 7 `winload.efi` in `bcdedit /enum {current}`.

Le prove: `build/prova-windows.sh` (Windows in QEMU/KVM, con `windows/prova/autounattend.xml` per installarlo senza domande, compresso e su MBR col BIOS, e `windows/prova/avvia.cmd` che fa i giri di prova a ogni accesso). Con `RESURGO_PROVA=installa:GB[:riavvia]` o `togli`, `installa.ps1` fa tutto da solo e scrive `MISURA windows ...` su COM1; `RESURGO_GUASTO=voce` lo fa fallire dopo aver ristretto C:. Dentro Resurgo la prova è `build/prova/misura-windows` (immagine con `PROVA=windows`).

Provato il 30/11/2026 con Windows 11 LTSC 24H2 (valutazione) in QEMU, BIOS, disco MBR da 40 GiB:
- il programma vede BIOS e MBR, niente BitLocker né ibernazione, C: da 39 GB con 15 GB usati, al massimo 13 GB per Resurgo (`foto/windows-programma-spazio.png`);
- col guasto voluto dopo il restringimento, C: torna com'era (42168479744 byte prima e dopo), niente cartella né voce;
- installa (8 GB): C: passa a 33578545152 byte, la voce è nel menu, la cartella c'è (`foto/windows-programma-fatto.png`). "Togli Resurgo" toglie voce e cartella, poi `extend` ridà lo spazio a C:;
- al riavvio il menu di Windows mostra Resurgo (`foto/windows-menu.png`). Scelto, GRUB parte da `resurgo.ldr` e Resurgo arriva al desktop da file in 25 secondi con l'installatore aperto, sul disco di Windows e col modo "Nello spazio libero" (8,6 GB) già scelto (`foto/windows-resurgo-dove.png`, `windows-resurgo-come.png`, `windows-resurgo-documenti.png`, `windows-resurgo-riepilogo.png`);
- l'installazione nel modo libero (in una partizione estesa: Windows ha già tre primarie) dura meno di 20 secondi e rinomina `sistema.img` (`foto/windows-resurgo-fine.png`). Il disco installato parte da solo (desktop a 14 secondi) e il motore dice `"rimovibile": false` (`foto/windows-resurgo-installato.png`);
- al riavvio GRUB mostra Resurgo e Windows (`foto/windows-grub.png`). Windows parte, la pulizia all'avvio toglie `C:\Resurgo` e la voce del menu, e si arriva al desktop (`foto/windows-desktop-dopo.png`).

Non provati: UEFI (né il programma né GRUB da `dawindows.efi`), Windows 7, BitLocker, l'ibernazione accesa (nella macchina virtuale era già spenta).
