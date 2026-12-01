# Haiku Softphone

*Altre lingue: [Русский](README.md), [English](README.en.md).*

Un softphone SIP per Haiku OS, basato su [`libre`](https://github.com/baresip/re)
(stack SIP/SDP/RTP; PJSIP non è disponibile su Haiku) e sul Media Kit
(acquisizione e riproduzione audio). Funziona con Asterisk/FreePBX:
registrazione, chiamate in uscita e in entrata, audio G.711 µ-law full
duplex (8 kHz, mono, frame da 20 ms).

Icona nella Deskbar (un gufo), notifiche delle chiamate, registrazione delle
chiamate, filtri audio per il microfono e per le cuffie (anche stereo) con
una finestra di impostazioni, e interfaccia in otto lingue.

## Funzioni

### Chiamate
- Registrazione su un server SIP con autenticazione digest; scheda «Profilo»
  (server, indirizzo AOR, login, password). Il salvataggio riavvia il motore
  senza riavviare il programma.
- Chiamate in uscita: composizione manuale (anche Invio nel campo «Chiama
  a» avvia la chiamata), tastierino numerico, cronologia delle chiamate e
  rubrica da `~/people` (contatti di People; il clic destro permette di
  scegliere il numero di lavoro, di casa o cellulare, o di aggiungerne uno
  nuovo).
- Finché il centralino non risponde, nelle cuffie suona un segnale
  «connessione in corso» (un tuo file: `sounds/connecting.*`, vedi «File di
  configurazione»), poi il tono di chiamata. Il «early media» (183 Session
  Progress) viene riprodotto subito; se il centralino invia solo 180
  Ringing, il telefono genera il tono da sé.
- Chiamate in entrata: 180 Ringing, suoneria, pulsanti «Rispondi»/«Rifiuta».
- **Registrazione della chiamata.** Il pulsante con il cerchio rosso sotto il
  tastierino (durante la chiamata): la prima pressione avvia la registrazione
  (il cerchio lampeggia rosso e grigio), la seconda la ferma; la
  registrazione si ferma anche alla fine della chiamata. File: WAV stereo,
  8 kHz, 16 bit, in `~/config/settings/Haiku-Softphone/recordings/`, con nome
  `Out-AAAA-MM-GG_HH-MM-SS-numero.wav` (`In-` per le chiamate in entrata). Il
  canale sinistro è il microfono dopo i plugin (ciò che sente l'interlocutore),
  quello destro è la voce dell'interlocutore prima dei plugin delle cuffie.
  Ricorda: in molti paesi registrare una chiamata richiede di avvisare
  l'interlocutore.
- **Mute.** Il pulsante con il microfono sotto quello di registrazione:
  microfono nero significa che l'interlocutore ti sente, microfono rosso
  barrato che non ti sente (viene inviato silenzio). L'indicatore di livello
  del microfono continua a mostrare il livello reale. Fuori dalla chiamata
  entrambi i pulsanti non fanno nulla.
- **Cronologia.** Una chiamata registrata è contrassegnata con «R». Doppio
  clic su una riga: richiama. Il clic destro apre un menu: richiama, ascolta
  la registrazione (lettore di sistema), copia il numero, aggiungi alla
  rubrica (una finestra con nome, tipo di numero, numero, email, azienda; il
  file viene creato in `~/people`), mostra la registrazione in Tracker (apre
  la cartella `recordings`).

### Finestre e indicatori
- **Stato nella scheda.** Un punto colorato a sinistra dell'interno: grigio
  significa nessuna risposta, verde registrato, giallo chiamata in entrata,
  blu conversazione in corso, rosso errore o assenza di connessione.
  L'ultimo messaggio è nel suggerimento sopra la scheda.
- **Finestra «Info»** (il pulsante accanto ad «Annulla»): un registro degli
  eventi con i colori dell'indicatore di livello (sfondo verde scuro, testo
  verde, errori arancioni), con le ultime 1000 righe in memoria. «Registra
  su file» scrive tutto in
  `~/config/settings/Haiku-Softphone/log/softphone-AAAA-MM-GG.log` (un file
  al giorno, al massimo 5 MB; indirizzi e numeri restano nel file).
  «Dettagliato» attiva un registro esteso: traccia dei messaggi SIP (prima
  riga, indirizzi, dimensione; le password non vengono mai scritte),
  indirizzo locale e porta RTP, codec e indirizzo dei media, primo pacchetto,
  statistiche RTP ogni 5 s (ricevuti, persi, jitter, inviati) e un totale a
  fine chiamata, oltre alle righe ripetute «Registrazione: 200 OK». Le righe
  dettagliate sono tecniche, in inglese, e non vengono tradotte.
- Le finestre «Info» e «Contatti» si agganciano alla finestra principale e si
  spostano con essa (trascinandole per il bordo si staccano).
- **Deskbar.** Un'icona «occhio di gufo» con un punto di stato (grigio: non
  registrato, verde: registrato, giallo-arancio lampeggiante: chiamata in
  entrata, blu: conversazione, rosso: errore). Il clic mostra o nasconde la
  finestra, il clic destro apre un menu. Chiudere la finestra con il pulsante
  di chiusura minimizza il programma nella Deskbar (le chiamate continuano a
  essere ricevute); «Esci» termina il programma.
- **Notifiche** di Haiku per chiamate in entrata, perse e rifiutate e per
  l'inizio della conversazione; un clic sulla notifica mostra la finestra.
- Indicatore di livello: la traccia sinistra è il microfono, la destra le
  cuffie.

### I menu «Impostazioni» e «Informazioni»
- **Lingua/regione.** «Predefinito» (la lingua del sistema) o una qualsiasi
  delle otto lingue (ciascuna con il proprio nome). La scelta è salvata nel
  file `language` nella cartella delle impostazioni e vale dopo un riavvio (il
  programma propone di riavviare).
- **Audio.** La finestra «Parametri audio» con i pannelli «Microfono» e
  «Cuffie». Una riga è un plugin: un elenco a discesa, un pulsante «-»
  (toglie dalla catena) e un pulsante con l'esagono (impostazioni del
  plugin). Una riga vuota compare in fondo appena la precedente è piena.
  L'ordine delle righe è l'ordine della catena: i file nella cartella dei
  plugin sono numerati secondo la posizione (`10_nome.so`, `20_...`;
  `H10_nome.so` per le cuffie). I plugin vengono copiati da `../plugins` (la
  cartella sopra quella del programma; si trovano i file `*.so` direttamente
  lì e nelle sottocartelle `nome/nome.so`). La nuova catena vale dalla
  chiamata successiva.
- **Impostazioni del plugin** (l'esagono). Una finestra universale: il plugin
  descrive i propri parametri (nome, valore predefinito, «da» e «a», passo,
  descrizione) e la finestra disegna dei cursori (i parametri 0/1 diventano
  caselle di controllo). «Salva» scrive la configurazione del plugin,
  «Ripristina» riporta i valori predefiniti. Se la configurazione non esiste
  ancora, viene creata subito quando il plugin è aggiunto.
- **Informazioni → Guida** apre una breve finestra di aiuto (tradotta in tutte
  le lingue): cos'è il programma, codec, plugin, la libreria su cui si basa il
  SIP, licenza e paternità.

## Struttura del progetto

```
main.cpp, gui.*      l'applicazione e la finestra (BApplication/BWindow),
                     schede, contatti, finestra «Info», cronologia, menu,
                     notifiche
sip_engine.*         il motore: SIP/RTP (libre), Media Kit, G.711,
                     registrazione, catene di plugin; non conosce la finestra
                     (solo messaggi)
recorder.*           registrazione della chiamata in WAV stereo
audio_window.*       la finestra «Parametri audio» (dispositivi, volume, catene di plugin)
audio_devices.*      elenco/apertura dei dispositivi Media Kit, test microfono e cuffie
plugin_settings_window.*  la finestra universale delle impostazioni del plugin
help_window.*        la finestra «Guida»
settings.*           impostazioni del profilo, lingua, cartelle, audio.conf
tray.*, eye_icon.h   l'icona nella Deskbar (replicant) e la sua icona
events.*             testi degli eventi del motore (traducibili)
plugin_api.h         l'interfaccia dei plugin (versione 1)
plugin_host.*        caricamento delle catene di plugin, lettura dei parametri
libre-patches/       patch di libre per Haiku (script + pif.c.diff)
BUILD_LIBRE_ON_HAIKU.md  come compilare libre su Haiku
plugins/             plugin pronti: ognuno ha la propria cartella e il proprio
                     Makefile, common/ (header comuni), Makefile generale, README
icons/               sorgenti delle icone (SVG): il gufo con la cornetta e l'occhio
translations/*.tsv   dizionari di traduzione (en -> lingua)
tools/               mkcatkeys.sh, check_translations.py, make_hpkg.sh (pacchetto)
softphone.rdef       firma, flag, versione e icona dell'applicazione
README.md, README.en.md, README.it.md   la descrizione in tre lingue
LICENSE              la licenza MIT
```

Dipendenze: `main -> gui -> sip_engine`, `gui -> settings`; il motore non
conosce `gui`. La GUI chiama i metodi del motore (`Call`, `Hangup`,
`AnswerIncoming`, `RejectIncoming`, `StartRecording`, `SetMute`, ...); il
motore risponde alla GUI solo tramite un `BMessenger`.

Thread: la GUI; il thread di `libre` (`re_main`); il thread di acquisizione del
Media Kit (`BMediaRecorder`); il thread di riproduzione (`BSoundPlayer`); il
thread di registrazione (`recorder`). Ogni accesso a `libre` da fuori del suo
thread è racchiuso in `re_thread_enter()`/`re_thread_leave()`.

## Compilazione

Servono Haiku con `gcc`, `make`, gli header di sviluppo e una `libre`
compilata in `~/re` (header `~/re/include`, libreria `~/re/build/libre.so`).
La compilazione di `libre` su Haiku (quattro patch e uno script pronto) è
descritta in `BUILD_LIBRE_ON_HAIKU.md`; le patch sono in `libre-patches/`.

Il programma si compila con il makefile-engine di Haiku:

```sh
make catkeys            # locales/en.catkeys dai sorgenti
tools/mkcatkeys.sh      # locales/<lingua>.catkeys da translations/
make                    # il programma (l'icona di softphone.rdef è incorporata)
make bindcatalogs       # incorpora i cataloghi di traduzione
```

Senza traduzioni basta un semplice `make`. Dopo aver modificato le stringhe
`B_TRANSLATE(...)`, controlla i dizionari: `python3 tools/check_translations.py`.
I plugin si compilano a parte (`cd plugins/gate && make`, oppure `make` in
`plugins/` per tutti).

Avvio:

```sh
LD_LIBRARY_PATH=~/re/build ./softphone
```

**Deskbar e `libre.so`.** L'icona nella Deskbar è un replicant: la Deskbar
carica in sé l'eseguibile del programma, quindi `libre.so` deve trovarsi dove
la troverà il loader (per esempio in `~/config/non-packaged/lib/`). Senza
questo il programma parte da un terminale con `LD_LIBRARY_PATH`, ma l'icona
nella Deskbar non compare.

## File di configurazione

Tutto si trova in `~/config/settings/Haiku-Softphone/`:

| File | Cosa |
|---|---|
| `settings` | il profilo: server, AOR, login, password (un `BMessage` serializzato) |
| `language` | la lingua dell'interfaccia dal menu «Lingua/regione» (nessun file: lingua del sistema) |
| `audio.conf` | impostazioni audio generali; `antialias=0` disattiva il filtro passa-basso prima del downsampling |
| `plugins/` | i plugin `*.so` e le loro configurazioni `*.conf` |
| `sounds/connecting.wav` | un tuo suono «connessione in corso» durante la chiamata (anche `.mp3`, `.ogg`, `.flac`, `.aiff`); viene ripetuto in ciclo, quindi metti le pause nel file stesso. Senza file: un tenue segnale «pi-pip» |
| `recordings/` | le registrazioni delle chiamate |
| `log/` | il registro di lavoro (se «Registra su file» è attivo) |
| `call_history.txt` | cronologia delle chiamate (il quinto campo di una riga è il nome delle registrazioni); un vecchio file nella cartella corrente viene migrato da solo |

I vecchi file (`Haiku-Softphone-settings`, `Haiku-Softphone-audio.conf`)
vengono migrati al primo avvio.

## Plugin filtro

Metti un `.so` in `~/config/settings/Haiku-Softphone/plugins/` (oppure scegli
un plugin nella finestra «Parametri audio»): dalla chiamata successiva il suono
passa attraverso di esso. Due catene, secondo il nome del file:

- `10_gate.so`, `20_echo_church.so` ... - il **microfono** (la tua voce, che va
  all'interlocutore);
- `H10_compressor.so`, `H20_stereo_expander.so`, `H30_light_hall.so` ...
  (la lettera `H`) - le **cuffie** (la voce dell'interlocutore).

L'ordine è alfabetico secondo il nome del file. I plugin stereo (con la
funzione `softphone_plugin_process_stereo`) attivano l'uscita stereo nella
catena delle cuffie. La catena consigliata per le cuffie:

    H10_compressor.so -> H20_stereo_expander.so -> H30_light_hall.so

Plugin pronti: low-cut (50-250 Hz), de-esser, gate, due echi, flanger,
«linea disturbata», compressore, espansore stereo, «sala leggera e luminosa»
e due scherzosi: «Michael Jackson» (chorus) e «Robot». La compilazione, i parametri
(`softphone_plugin_params`) e la scrittura di un proprio plugin sono in
`plugins/README.md`. I nomi e le descrizioni dei plugin non vengono tradotti.

## Installazione nel sistema (hpkg)

Il programma è pensato per essere installato da un pacchetto in
`/boot/system/apps/Haiku-Softphone/`:

- i plugin (`*.so`, o in sottocartelle `nome/nome.so`) stanno lì in
  `plugins/`; la finestra «Parametri audio» li cerca prima in `plugins/`
  accanto al programma, poi in `../plugins` (l'albero di compilazione) e
  copia quelli scelti in `~/config/settings/Haiku-Softphone/plugins/`;
- un suono «connessione in corso» predefinito può stare in
  `sounds/connecting.*` accanto al programma (il file dell'utente nella
  cartella delle impostazioni ha la precedenza);
- tutto ciò che è scrivibile (profilo, lingua, cronologia, registrazioni,
  log, configurazioni dei plugin) sta in
  `~/config/settings/Haiku-Softphone/`, quindi la cartella del programma
  resta di sola lettura;
- `libre.so` deve trovarsi dove il loader la trova (per esempio
  `/boot/system/lib/`): serve anche all'icona nella Deskbar.

### Creare il pacchetto

```sh
tools/make_hpkg.sh              # compila tutto e crea il pacchetto
tools/make_hpkg.sh --no-build   # impacchetta ciò che è già compilato
VERSION=0.9.1~beta2 tools/make_hpkg.sh
```

Lo script (da eseguire su Haiku) compila il programma, i cataloghi di
traduzione e tutti i plugin, dispone i file in `package-build/stage` e crea
`package-build/haiku_softphone-<versione>-1-<arch>.hpkg` con `package
create`. Il pacchetto contiene anche `libre.so` (da `~/re/build`, oppure
`LIBRE_DIR=...`); dipendenze: `haiku` e `openssl3`. Per controllare la
disposizione senza creare il pacchetto usa `--stage-only`. Per installare,
copia il `.hpkg` in `~/config/packages/` (per te) o in `/boot/system/packages/`
(per tutti).

## Licenza

© 2026 Stanislav Korobov. Haiku Softphone è software libero con licenza MIT
(il file `LICENSE`). Il SIP
è fornito da [libre](https://github.com/baresip/re) (Creytiv.com, Alfred E.
Heggestad e collaboratori; BSD 3-Clause). Il programma è stato creato con
l'aiuto dell'IA Claude (Anthropic).

## Icone

`icons/softphone_owl.svg` è l'icona dell'applicazione (il suo HVIF è
incorporato in `softphone.rdef`); `icons/softphone_owl_eye.svg` è l'occhio per
la Deskbar (HVIF in `eye_icon.h`; il punto di stato lo aggiunge il programma).
Per cambiare il disegno: Icon-O-Matic -> Import SVG -> modifiche -> Export as
HVIF/rdef, poi aggiornare `softphone.rdef` e/o `eye_icon.h`.

## Traduzioni

I dizionari sono `translations/<lingua>.tsv` (`stringa inglese<TAB>traduzione`):
`ru`, `de`, `fr`, `es`, `it`, `be`, `eo`. Per aggiungere una lingua: un file
`translations/xx.tsv`, il codice in `LOCALES` nel `Makefile`, il nome della
lingua in `tools/mkcatkeys.sh` e una voce nel menu «Lingua/regione»
(`gui.cpp`), poi `tools/check_translations.py`. Le traduzioni in de, fr, es,
it, be ed eo non sono state verificate da madrelingua.

## Limitazioni note

- **Nessuna cancellazione dell'eco (AEC).** Senza cuffie l'interlocutore può
  sentire il proprio eco.
- **Una sola chiamata alla volta.** Una seconda chiamata in entrata riceve
  `486 Busy Here`; non c'è chiamata in attesa né seconda linea. Un solo profilo.
- **La password** è salvata in chiaro nel file delle impostazioni.
- **Una chiamata persa** viene riconosciuta solo se il motore ha visto
  l'annullamento da parte del chiamante (CANCEL); altrimenti la chiamata in
  entrata può «restare appesa» nella finestra.
- **Il ricampionamento del microfono** è un'interpolazione lineare: basta per
  la voce.
- Formati di acquisizione: `B_AUDIO_SHORT`/`FLOAT`/`INT`/`UCHAR`; altrimenti il
  buffer viene scartato (l'indicatore di livello resta a zero).
- Solo G.711 µ-law (in ricezione è accettato anche A-law), nessuna cifratura
  (SRTP/TLS).
- «Mostra in Tracker» apre la cartella delle registrazioni ma non seleziona il
  file.

## Diagnostica audio

Se l'indicatore di livello non si muove durante la chiamata:
1. In Cortex controlla che il nodo dell'applicazione sia collegato
   all'ingresso audio di sistema.
2. Il registro («Info») mostra il formato di acquisizione e le catene di filtri
   quando la chiamata è stabilita; se il formato non è tra quelli elencati
   sopra, la causa è lì.
3. Se l'audio va in una sola direzione, guarda come viene costruito il
   pacchetto RTP (`rtp_send()` in `sip_engine.cpp`: prima del payload vanno
   riservati `RTP_HEADER_SIZE` byte). Attiva «Dettagliato» nella finestra
   «Info»: mostra il SIP e le statistiche RTP.
4. Se sospetti un plugin, toglilo nella finestra «Parametri audio» (il
   pulsante «-») o elimina il suo file da `plugins/`; gli errori di
   caricamento vengono stampati nel terminale.
