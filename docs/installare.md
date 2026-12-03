# Installare Resurgo

Ci sono tre modi. Tutti finiscono nello stesso installatore, che fa le stesse domande.

| modo | quando conviene | cosa serve |
| --- | --- | --- |
| dalla chiavetta | quasi sempre | una chiavetta da 4 GB o più |
| da dentro Windows | il PC ha Windows e non sai farlo partire da una chiavetta | Windows da 7 SP1 a 11, 5 GB liberi |
| dalla rete | devi installare tanti PC, per esempio in una scuola | un PC che ha già Resurgo, i PC sulla stessa rete |

Prima di cominciare, in ogni caso, salva una copia dei file importanti. L'installatore non tocca quello che non deve, ma con i dischi la prudenza non è mai troppa. Se è un portatile, attaccalo alla corrente.

## Lo spazio

- Resurgo vuole almeno 5 GB. Con 20 o più si sta comodi.
- Se lo metti accanto a Windows, Windows tiene lo spazio che usa più un margine (10 GB, o di più se Windows usa tanto disco). Il resto lo puoi dare a Resurgo.
- Lo spazio lo scegli con un cursore. Due barre mostrano il disco prima e dopo.

## 1. Dalla chiavetta

1. Scrivi l'immagine sulla chiavetta (vedi `docs/prova-su-pc-vero.md`, la parte "Scrivere la chiavetta").
2. Accendi il PC dalla chiavetta. Resurgo parte da lì e puoi provarlo senza installare niente.
3. Quando vuoi installarlo: dal benvenuto, oppure dal menu, "Installa Resurgo".

L'installatore ha poche pagine.

**Dove.** I dischi del PC, con cosa c'è sopra. La chiavetta non compare.

![Scelta del disco](foto/installa-dove.png)

**Come.** "Accanto a Windows" se c'è Windows, oppure "Usa tutto il disco", che cancella tutto quello che c'è. Se Windows non si può restringere, la scelta è spenta e sotto c'è scritto perché e cosa fare. Di solito è perché Windows non è spento del tutto. In quel caso riaccendi Windows e spegnilo tenendo premuto il tasto Maiusc mentre clicchi su Arresta.

![Accanto a Windows o tutto il disco](foto/installa-come.png)

**Spazio.** Solo se resta Windows. Sposti il cursore e vedi subito quanto resta a Windows e quanto va a Resurgo.

![Quanto spazio dare a Resurgo](foto/installa-spazio.png)

**Documenti.** Se c'è Windows, Resurgo può copiare Desktop, Documenti, Immagini, Musica, Video e Download di ogni utente. Li trovi nella cartella "Da Windows". Con loro vengono i preferiti di Chrome, Edge, Firefox e Internet Explorer: li vedi nella nuova scheda di Favilla, e in "Da Windows" c'è Preferiti.html da importare in Firefox. Con "Usa tutto il disco" è l'unico modo per non perderli.

**Riepilogo.** Cosa succederà, passo per passo. Quello che viene cancellato è in rosso. Con "Usa tutto il disco" devi spuntare "Ho capito che il disco verrà cancellato".

![Riepilogo](foto/installa-riepilogo.png)

**Installazione e fine.** Dura meno di un minuto su un disco normale. Alla fine togli la chiavetta e riavvia. Se resta Windows, all'accensione compare un menu per cinque secondi: Resurgo è la scelta già pronta, Windows è lì sotto.

## 2. Da dentro Windows

1. Copia sul PC la cartella "Resurgo per Windows" (per esempio sul Desktop).
2. Doppio clic su "Installa Resurgo.cmd". Windows chiede il permesso di amministratore: rispondi Sì.
3. Nella parte "Controlli" ogni riga deve essere verde. Se una è rossa, sotto c'è cosa fare:
   - ibernazione o avvio rapido attivi: premi "Spegnila";
   - BitLocker attivo: va tolto da Windows prima;
   - Secure Boot attivo (solo PC recenti): va spento nelle impostazioni del firmware.

![I controlli del programma per Windows](foto/windows-programma-controlli.png)

4. Sposta il cursore per scegliere lo spazio di Resurgo e premi "Installa". Windows restringe il disco C: (lo fa Windows stesso, i tuoi file restano dove sono) e copia Resurgo nella cartella `C:\Resurgo`.

![Lo spazio nel programma per Windows](foto/windows-programma-spazio.png)

5. Riavvia. Nel menu di Windows compare "Resurgo": sceglilo.

![Il menu di avvio di Windows con Resurgo](foto/windows-menu.png)

6. Parte Resurgo con l'installatore già aperto e lo spazio liberato già scelto. Da qui è come con la chiavetta.
7. Al riavvio successivo c'è il menu di Resurgo, con Resurgo e Windows. La prima volta che riaccendi Windows, la cartella `C:\Resurgo` sparisce da sola.

Se cambi idea prima di installare, riapri il programma e premi "Togli Resurgo": tolgo la voce dal menu e la cartella. Lo spazio liberato resta libero. Per ridarlo a C: si usa Gestione disco di Windows ("Estendi volume").

Il programma per Windows mostra i GB come Esplora file. Resurgo li conta in modo leggermente diverso, per cui lo stesso disco può sembrare un po' più grande in Resurgo (per esempio 39 GB contro 42). Lo spazio è lo stesso.

## 3. Dalla rete

Sul PC che ha già Resurgo:

1. Collegalo alla rete col cavo, sulla stessa rete dei PC da installare.
2. Impostazioni, "Altri computer": accendi "Installa Resurgo su altri computer di questa rete". Il router di casa continua a fare il suo lavoro: Resurgo risponde solo ai PC che partono dalla rete.

Su ogni PC da installare:

1. Collegalo alla stessa rete col cavo.
2. Accendilo e scegli di partire dalla rete. Di solito si fa con F12 all'accensione, oppure c'è una voce nel BIOS che si chiama "Network boot", "PXE" o "LAN".
3. Resurgo parte dalla rete con l'installatore già aperto. Da qui è come con la chiavetta.

![Resurgo partito dalla rete, con l'installatore](foto/rete-client.png)

Quando hai finito, rispegni l'interruttore nelle impostazioni.

## Provare l'installazione sul Mac

Sui Mac con Apple Silicon si prova la versione ARM, senza programmi da installare:

```sh
build/prova-sul-mac.sh installa
```

Si apre una finestra con Resurgo partito dalla chiavetta (una copia di `out/resurgo-aarch64.img`), con accanto un disco vuoto da 16 GB che non occupa spazio finché non ci si scrive. Installi dal benvenuto o dal menu, scegli il disco da 16 GB, e alla fine spegni. Poi:

```sh
build/prova-sul-mac.sh installato
```

riparte dal disco installato, senza chiavetta. Prima l'immagine va costruita, in Docker sul Mac:

```sh
docker run --rm --platform linux/arm64 --privileged -v "$PWD":/resurgo -v "$PWD/out":/out -v "$PWD/out/repo/resurgo":/repo:ro -v "$HOME/.resurgo-chiavi":/chiavi:ro alpine:3.24 /resurgo/build/costruisci.sh aarch64
```

L'1/12/2026 l'ho provata così col motore vero, senza finestra (`PROVA=installamac`): dalla chiavetta l'installazione su tutto il disco dura un secondo, e dal disco installato parte il desktop.

## Cosa non è ancora provato

Tutto quello che c'è sopra l'ho provato in macchine virtuali, mai su un PC vero. In particolare non ho ancora provato:

- i PC UEFI quando Resurgo va accanto a Windows;
- la partenza dalla rete sui PC UEFI;
- Windows 7, BitLocker e un Windows ibernato davvero;
- le schede di rete vere (nelle prove l'avvio dalla rete era quello di QEMU).

Se lo provi, i passi per mandare il rapporto sono in `docs/prova-su-pc-vero.md`.
