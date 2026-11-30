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
