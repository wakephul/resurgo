# Resurgo per iPhone

Un prototipo: l'iPhone diventa un computerino da scrivania. Il desktop va sul monitor, il telefono fa da trackpad, e si scrive con una tastiera Bluetooth o con quella del telefono.

Dentro non c'è Linux. Su iPhone non si può virtualizzare, ed emulare Resurgo sarebbe lento (vedi più sotto). È Resurgo in modalità "solo internet": il browser è quello di iOS, lo stesso motore di Safari, e va alla velocità del telefono.

## Come si usa

- un dito sul trackpad muove il puntatore, più veloce se si va veloci;
- un tocco clicca;
- due dita scorrono la pagina;
- clic sulla barra dell'indirizzo: si scrive un indirizzo o una ricerca, poi invio;
- clic su un campo di testo della pagina: la tastiera del telefono si apre da sola, e si chiude cliccando altrove. Con una tastiera Bluetooth si scrive e basta;
- Indietro, Tastiera e Home sono i tre pulsanti sotto. La r in basso a sinistra sul monitor torna alla Home.

Senza monitor il desktop si vede in piccolo sopra il trackpad, così si può provare anche senza cavo.

## Cosa serve

- l'iPhone, da iOS 17 in poi;
- per il monitor: l'adattatore AV digitale da Lightning a HDMI (l'iPhone 11 Pro ha la porta Lightning), oppure AirPlay verso una Apple TV o un televisore che lo supporta;
- una tastiera Bluetooth, facoltativa;
- un Mac con Xcode e un Apple ID (va bene quello gratuito).

## Installarlo sul telefono

1. Collega l'iPhone al Mac col cavo, sbloccalo e rispondi "Autorizza".
2. Apri il progetto:
   ```sh
   open iphone/Resurgo.xcodeproj
   ```
3. In Xcode: Settings › Accounts, aggiungi il tuo Apple ID.
4. Clicca il progetto Resurgo a sinistra, poi la scheda Signing & Capabilities, e in Team scegli il tuo nome. Se dice che l'identificativo `org.resurgo.iphone` è già preso, cambialo in qualcosa di tuo, per esempio `org.resurgo.iphone.tuonome`.
5. In alto scegli il tuo iPhone come destinazione e premi Run (⌘R).
6. La prima volta l'iPhone chiede di attivare la modalità sviluppatore: Impostazioni › Privacy e sicurezza › Modalità sviluppatore, poi si riavvia.
7. Poi va detto che ti fidi di te stesso: Impostazioni › Generali › VPN e gestione dispositivi, scegli il tuo Apple ID e premi "Autorizza".

Con l'Apple ID gratuito l'app dura 7 giorni: poi si rifà il passo 5. Con l'account sviluppatore a pagamento dura un anno e si può mettere su TestFlight.

## Provarlo nel simulatore

```sh
cd iphone && xcodegen && cd ..
xcodebuild -project iphone/Resurgo.xcodeproj -scheme Resurgo -destination "platform=iOS Simulator,name=iPhone 11 Pro" -derivedDataPath out/iphone build CODE_SIGNING_ALLOWED=NO
```

Nel Simulator il monitor esterno si accende dal menu I/O › External Displays.

## Perché non Resurgo vero, emulato

Il 27/11/2026 ho fatto girare Resurgo ARM in QEMU sul Mac (M5), con il JIT, cioè come andrebbe in UTM su un iPhone col JIT acceso. Arriva al desktop in circa 50 secondi, Wikipedia si apre in 2,9 secondi, il Post in 19 e Repubblica in 30. Su un PC x86 in macchina virtuale con KVM, quindi senza emulazione, gli stessi siti ci mettono 0,7, 3,6 e 2,7 secondi. L'A13 dell'iPhone 11 Pro è più lento dell'M5, e senza JIT (UTM SE, quella dell'App Store) va peggio ancora. Linux al posto di iOS si può avviare solo sugli iPhone fino all'X (A11), con un difetto della ROM di avvio che dall'A12 non c'è più.

## Cosa manca

- clic dentro i riquadri incorporati (iframe) di altri siti: il clic va alla pagina, non al riquadro;
- tasto destro, trascinare, selezionare il testo;
- più finestre o schede;
- le app web si possono aggiungere solo cambiando il codice;
- non l'ho ancora provato su un iPhone vero con un monitor vero. Nel simulatore, col monitor esterno a 1920×1080, funzionano puntatore, clic, barra dell'indirizzo, scrittura nei campi delle pagine, invio e scorrimento.

![Il monitor esterno nel simulatore: Wikipedia su Roma, con la ricerca "colosseo" scritta dal telefono](../docs/foto/iphone-monitor.png)
