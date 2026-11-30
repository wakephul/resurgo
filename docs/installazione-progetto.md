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
- **Riconoscere le proprie partizioni**: con la chiavetta ancora attaccata ci sono due AVVIO, due sistemaA, due dati. Le etichette non bastano più. `grubenv` contiene `parteA` e `parteB` (PARTUUID dei due sistemi) e `avvio` (UUID della FAT di AVVIO). GRUB cerca AVVIO per UUID e passa al kernel `root=PARTUUID=...`. `resurgo-aggiorna` trova la partizione da scrivere con `parte$NUOVO`. Se queste variabili mancano (immagini vecchie) si torna al comportamento di prima.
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
         "byte": 499000000000, "usati_byte": 61000000000,
         "ridimensionabile": true, "motivo": "",
         "utenti": [{"nome": "Mario", "documenti_byte": 4200000000}]}
      ]
    }
  ]
}
```

`motivo` spiega in italiano, con parole normali, perché un sistema non si può ridimensionare. Il disco da cui Resurgo sta girando c'è, ma con `"rimovibile": true` e senza la possibilità di installarci sopra.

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

## Resurgo che gira da un file o dalla rete

L'initramfs di Resurgo sa far partire il sistema anche da:

- `resurgo.vivo=file:<UUID della partizione>:<percorso>`: un file sistema.img (erofs) dentro una partizione NTFS o FAT, montato in loop. Serve al programma per Windows;
- `resurgo.vivo=nbd:<ip>:<porta>`: il sistema esportato in rete con nbd. Serve all'installazione in rete.

In questi casi `/var` è in memoria (tmpfs), parte da una copia di `/var` presa quando l'immagine è stata costruita (`/usr/share/resurgo/var-iniziale.tar`), e al desktop parte da sola la finestra dell'installatore. Dalla chiavetta invece Resurgo gira normalmente, e l'installatore si apre dal benvenuto o dal menu.

## La rete

Sul PC che condivide: `resurgo-condividi` (anche come pulsante nelle impostazioni) avvia:

- dnsmasq in modalità proxy DHCP, che non disturba il router di casa: risponde solo alle richieste di avvio da rete;
- un server TFTP con GRUB per la rete (BIOS e UEFI), il kernel e l'initramfs;
- nbd-server, che esporta in sola lettura la partizione del sistema in uso.

Il PC da installare va acceso "dalla rete" (di solito F12 o una voce nel BIOS).

## Il programma per Windows

Sta in `windows/`, e funziona da Windows 7 SP1 a Windows 11. È uno script PowerShell con una finestra (WinForms), lanciato da `Installa Resurgo.cmd`, che chiede i permessi di amministratore. Nessun programma da compilare. Fa queste cose:

1. **Controlla:** che ci sia abbastanza spazio, che il disco non sia cifrato con BitLocker, che tipo di avvio ha il PC, e se l'avvio rapido o l'ibernazione sono attivi. Se lo sono, li spegne, ma solo col permesso dell'utente.
2. **Fa scegliere quanto spazio dare a Resurgo,** con le stesse regole di sopra.
3. **Restringe C:** con gli strumenti di Windows (`diskpart shrink`), che lo fanno anche col disco in uso.
4. **Copia** kernel, initramfs, `sistema.img` e GRUB in `C:\Resurgo\`, e scrive lì le scelte fatte (`scelte.json`).
5. **Aggiunge Resurgo all'avvio:**
   - BIOS: una voce nel menu di Windows che carica GRUB (`bcdedit`, applicazione `bootsector` con `lnxboot.img` più `core.img`);
   - UEFI: GRUB nella partizione EFI e una voce di avvio.
6. **Riavvia,** se l'utente vuole.

L'installatore, avviato con `resurgo.vivo=file:...`, trova `scelte.json`, propone il modo `libero` sullo spazio liberato e, alla fine, toglie `C:\Resurgo\` e sistema la voce di avvio.

### Come è fatto (30/11/2026)

I file, in `windows/`: `Installa Resurgo.cmd` (chiede l'amministratore con `Start-Process -Verb RunAs` e lancia `installa.ps1` con `-STA -ExecutionPolicy Bypass`), `installa.ps1` (la finestra), `pulisci.ps1` (toglie tutto), `LEGGIMI.txt` (la guida per chi lo usa). `build/pacchetto-windows.sh x86_64` mette accanto al programma, in `out/windows-x86_64/`, i file di Resurgo presi da un disco costruito: `sistema.img` (solo i blocchi di erofs della partizione sistemaA, circa 400 MB), `vmlinuz` e `initramfs` da `AVVIO/A`, `resurgo.ldr` (GRUB per il BIOS: `lnxboot.img` più `core.img`), `grubx64.efi` (GRUB per UEFI), `grub.cfg`, `versione.txt`, l'icona.

- **GRUB** ha dentro solo tre righe: cerca il file `/Resurgo/sistema.img` su tutti i dischi e legge `/Resurgo/grub.cfg`. Lì `probe --fs-uuid` dà l'UUID di C: e il kernel parte con `resurgo.vivo=file:<uuid>:/Resurgo/sistema.img rootfstype=erofs ro modules=erofs`. **L'UUID di NTFS che dà GRUB è in minuscolo** (16 cifre), `blkid` lo scrive in maiuscolo: l'initramfs lo deve confrontare senza badare alle maiuscole.
- **BIOS**: la voce si fa con `bcdedit /create /d "Resurgo" /application bootsector`, `device partition=C:`, `path \Resurgo\resurgo.ldr`, `/displayorder /addlast`. Windows resta la voce predefinita: Resurgo si sceglie nel menu di Windows.
- **UEFI**: GRUB va in `\EFI\Resurgo\dawindows.efi` nella partizione EFI (montata con `mountvol S: /S`), la voce con `bcdedit /copy {bootmgr} /d "Resurgo"` e `path`, messa prima di Windows in `{fwbootmgr}`. Il menu di GRUB mostra Windows (predefinito, 10 secondi) e Resurgo. Il nome `dawindows.efi` è apposta diverso da quello che metterà l'installatore in `EFI/Resurgo/`: la pulizia toglie solo il suo. Con Secure Boot attivo il programma si ferma e spiega come spegnerlo (GRUB non è firmato).
- **Lo spazio**: usati = dimensione di C: meno lo spazio libero, più i file di Resurgo da copiare. Margine = il più grande tra 10 GiB e 15% degli usati. Il massimo per Resurgo è il più piccolo tra "C: meno usati meno margine" e quello che `diskpart shrink querymax` dice di poter liberare (meno i file da copiare), arrotondato al GiB sotto. Sotto 5 GiB non si installa, e la finestra dice quale dei due limiti è il problema e cosa fare. Su MBR con già quattro partizioni primarie si ferma.
- **L'ordine**: prima copia i file (se la copia va male, basta cancellarli), poi restringe C: (`shrink desired=N minimum=N`, controllando dopo che C: sia davvero più piccola), poi la voce di avvio, poi `scelte.json`. Se un passo va male rimette tutto com'era: toglie voce e file e, se C: era già stata ristretta, la riallarga con `extend`.
- **`C:\Resurgo\scelte.json`** (UTF-8 senza BOM): `versione`, `firmware` (bios|uefi), `tabella` (dos|gpt), `disco_windows` (numero del disco per Windows), `resurgo_byte`, `windows_byte_prima`, `windows_byte_dopo`, `documenti` (true se l'utente vuole i documenti in Resurgo), `voce_avvio` (il GUID della voce), `file_efi`, `data`.
- **La pulizia**: `%ProgramData%\Resurgo\` tiene `voce.txt` e una copia di `pulisci.ps1`, che parte a ogni avvio di Windows (operazione pianificata "Resurgo", come SYSTEM). Finché `C:\Resurgo\sistema.img` c'è non fa niente. Quando non c'è più toglie la voce di avvio, `dawindows.efi`, la cartella e se stessa. Così **all'installatore di Resurgo basta cancellare `C:\Resurgo\`**: la voce nel menu di Windows sparisce al primo avvio di Windows, senza toccare il BCD da Linux. Il pulsante "Togli Resurgo" fa la stessa cosa subito. Lo spazio liberato resta libero, e la finestra dice come ridarlo a Windows (Gestione disco, Estendi volume).
- **Ibernazione**: se `HibernateEnabled` è 1 o c'è `hiberfil.sys`, la finestra chiede il permesso e fa `powercfg /h off` (spegne anche l'avvio rapido).
- **BitLocker**: `Win32_EncryptableVolume` (vale anche per la cifratura del dispositivo di Windows 11 Home), e `manage-bde -status` dove WMI non c'è.
- **BIOS o UEFI**: `$env:firmware_type` da Windows 8, su Windows 7 `winload.efi` in `bcdedit /enum {current}`.

Le prove: `build/prova-windows.sh` (Windows in QEMU/KVM, con `windows/prova/autounattend.xml` per installarlo senza domande e `windows/prova/avvia.cmd` che fa i giri di prova). Con `RESURGO_PROVA=installa:GB[:riavvia]` o `togli`, `installa.ps1` fa tutto da solo e scrive `MISURA windows ...` su COM1.
