# TDeck Dark UI — guida completa

Nuova interfaccia per il T-Deck Plus basata sulla tua bozza: tema scuro, 6 schede
(HOME, CHAT, NODI, RADAR, SCAN, SETUP), uso completo con tastiera e trackball,
analizzatore di spettro 863–870 MHz con waterfall.

È costruita **dentro** il firmware Meshtastic ufficiale (libreria `device-ui`, LVGL 9.6),
quindi resta compatibile con la rete, con l'app e con tutte le funzioni del nodo.

---

## Cosa è cambiato rispetto alla bozza (e perché)

La grafica è la tua, schermata per schermata. Il codice invece è stato riscritto, perché la
bozza non avrebbe compilato o avrebbe dato problemi seri sul dispositivo:

1. **LVGL 9.6, non 8.3.** device-ui usa LVGL 9.6: `lv_canvas_draw_rect`, `LV_IMG_CF_TRUE_COLOR`,
   `lv_scr_load` ecc. non esistono più.
2. **Niente accesso diretto alla radio dalla UI.** Nel firmware attuale la SX1262 è gestita dal
   thread radio con un lock (`RadioSequence`) e un task di lettura RX. La bozza chiamava
   `setFrequency()`/`getRSSI()` dal task grafico: avrebbe corrotto la ricezione dei pacchetti.
   Ora lo sweep gira nel driver SX126x, sotto lock, e **viene saltato** se c'è un pacchetto in
   arrivo o in coda di trasmissione. Alla fine il driver ripristina tutto con `reconfigure()`.
3. **"Invia posizione" vera.** Un pacchetto posizione costruito dalla UI sarebbe partito vuoto
   (0,0). Ora usa `service->trySendPosition()`, lo stesso percorso del menu del firmware.
4. **Numeri decimali.** In device-ui `lv_label_set_text_fmt("%+.1f")` stampa vuoto (LVGL senza
   float nel printf): SNR e dB ora sono formattati con `snprintf`.
5. **Font.** Niente modifiche a `lv_conf.h`: uso i font Montserrat 12/14/20 già presenti in
   device-ui (con accenti), più i font interni di LVGL per le icone.
6. **Dati reali.** Nominativo, nodi, SNR, hop, batteria, GPS, channel utilization, canali e
   cifratura arrivano dal nodo (in alto vedi il *long name* del nodo, non un valore fisso).

---

## Comandi da tastiera / trackball

| Azione | Come |
|---|---|
| Cambiare scheda | trackball **sinistra/destra** sulla barra in basso, oppure tasti **h c n r s i** (o i numeri 1–6) |
| Spostarsi tra gli elementi | trackball **su/giù** |
| Confermare / premere | **click** del trackball (o Invio) |
| Tornare alla barra in basso | **Esc**, oppure trackball sinistra con il campo messaggio vuoto |
| CHAT | si apre già pronta per scrivere; **Invio** = trasmetti |
| SCAN | **p** = reset peak hold, **w** = waterfall on/off |
| NODI | click su un nodo → lo apre nel RADAR |

Funziona anche il touch.

---

## Installazione su Windows (da zero)

### 1. Programmi da installare (una volta sola)

1. **Git for Windows** – <https://git-scm.com/download/win> (opzioni predefinite).
2. **Visual Studio Code** – <https://code.visualstudio.com/>.
3. In VS Code: icona *Estensioni* → cerca **pioarduino IDE** → *Installa*. Attendi che finisca
   (installa da solo Python e gli strumenti). **Non** installare anche "PlatformIO IDE": le due
   estensioni non possono stare attive insieme e il firmware usa la piattaforma pioarduino.

Apri **Git Bash** e abilita i percorsi lunghi (il firmware ne ha molti):

```bash
git config --global core.longpaths true
```

### 2. Scaricare i sorgenti alle versioni giuste

Crea una cartella, ad esempio `C:\meshtastic`. Poi in **Git Bash**:

```bash
mkdir -p /c/meshtastic && cd /c/meshtastic

# questo progetto (patch e guida)
git clone https://github.com/JigenDaisuke/tdeck-dark-ui.git

# firmware alla stessa versione su cui ho preparato la patch
git clone https://github.com/meshtastic/firmware.git
cd firmware
git checkout -b mtdark 0ec0660559f9d74762f78e1c9e9b9a8b5436cfda
git submodule update --init
cd ..

# device-ui alla versione usata da quel firmware
git clone https://github.com/meshtastic/device-ui.git
cd device-ui
git checkout -b mtdark 38cd6a53027349948781767ea0e0aa8bf5079b2f
cd ..
```

Le cartelle `firmware`, `device-ui` e `tdeck-dark-ui` devono stare **una accanto all'altra**: il firmware
trova la UI con il percorso `../device-ui`.

### 3. Applicare le patch

```bash
cd /c/meshtastic/device-ui
git am ../tdeck-dark-ui/patches/device-ui.patch

cd /c/meshtastic/firmware
git am ../tdeck-dark-ui/patches/firmware.patch
```

Se `git am` chiede nome ed email, imposta `git config --global user.name "Il tuo nome"` e
`git config --global user.email "tua@email"` e ripeti.

### 4. Compilare

1. VS Code → *File → Apri cartella…* → `C:\meshtastic\firmware`. Se compare l'avviso
   *"Reopen in Container"*, chiudilo (vedi Problemi noti).
2. Barra blu in basso: clic sull'ambiente (`Default (firmware)`). Nella casella che si apre in
   alto scrivi **`mtdark`** e scegli **`env:t-deck-mtdark`** (gli ambienti sono centinaia).
3. Clic sulla **spunta ✓ (Build)**.

La **prima** compilazione scarica Arduino core, librerie ESP32 ed ESP-IDF e ricompila le librerie
di sistema: sul PC di prova ha richiesto circa **1 ora e mezza**. Durante l'attesa imposta la
**sospensione** del PC su *Mai* (Impostazioni → Sistema → Alimentazione): se il PC va in
sospensione la compilazione si ferma. Alla fine il terminale scrive **SUCCESS** in verde.

In alternativa, dal terminale PlatformIO: `pio run -e t-deck-mtdark`

### 5. Flashare il T-Deck Plus

1. Collega il T-Deck Plus via USB-C e accendilo.
2. Clic sulla **freccia → (Upload)** in basso, oppure `pio run -e t-deck-mtdark -t upload`.
3. Se non trova la porta o l'upload fallisce, metti il T-Deck in **modalità download**: tieni
   **premuto il trackball** e spegni/riaccendi (o premi reset), poi rilascia e ripeti l'upload.
   Il click del trackball è il pin di boot GPIO0.

L'upload scrive solo il programma: configurazione del nodo, canali e messaggi restano.

### Tornare all'interfaccia originale

Compila e carica l'ambiente **`env:t-deck-tft`** (MUI ufficiale), oppure usa il Web Flasher
Meshtastic come al solito.

---

## Lo spettro: come funziona e limiti

- Lo sweep va da 863.0 a 870.0 MHz a passi di 100 kHz (71 punti), misurando l'RSSI istantaneo
  dell'SX1262. In verde scuro è evidenziata la sottobanda Meshtastic EU_868 (869.4–869.65), con
  una linea verde sul tuo canale attivo.
- **Lavora solo con la scheda SCAN aperta.** Ogni sweep dura circa 70 ms (stima: 71 punti × ~1 ms), durante i quali il
  nodo non riceve; poi la radio torna sulla mesh per circa 450 ms. Con SCAN aperta perdi quindi
  circa il 13–15% del tempo di ascolto. Appena cambi scheda lo sweep si ferma.
- Se arriva o deve partire un pacchetto, lo sweep viene saltato e riprovato dopo 120 ms: il
  traffico mesh ha sempre la precedenza.
- L'RSSI non è calibrato in assoluto: è ottimo per confronti (portanti, disturbi, rumore di
  fondo), non come misura strumentale. La misura avviene con la larghezza di banda del preset
  (250 kHz in LongFast), quindi i picchi appaiono "larghi" più del passo.
- La soglia di allarme "HIGH NOISE / SATURATION RISK" scatta quando la **mediana** del rumore
  supera −95 dBm.
- I parametri (passo, tempo di misura per punto, pausa tra sweep) sono in
  `device-ui/include/util/MtDarkBridge.h` (`SpectrumParams`).

## Impostazioni (scheda SETUP)

Un elenco a sezioni: muoviti con il trackball su/giù e premi per aprire una voce. Ogni modifica si
conferma in una finestra; **Esc** la chiude senza cambiare nulla. I comandi inviati al nodo sono gli
stessi della UI ufficiale (`TFTView_320x240`).

| Sezione | Voce | Cosa fa |
|---|---|---|
| Dispositivo | **Nome nodo** | nome lungo e nome breve (max 4 caratteri) |
| | **Ruolo** | CLIENT / CLIENT_MUTE / CLIENT_HIDDEN / TRACKER (il ROUTER non è proposto: Meshtastic lo sconsiglia sui portatili) |
| | **Regione** | tutte le regioni LoRa del firmware; in Italia **EU_868** |
| | **Modem LoRa** | gli 8 preset principali: tutti i nodi della rete devono usare lo stesso |
| | **Potenza RF** | 10/14/17/20/22 dBm (22 è il massimo della SX1262 del T-Deck) |
| Connettività | **Bluetooth** | acceso/spento, con PIN mostrato se fisso |
| | **WiFi** | acceso/spento e *Imposta rete…* (SSID e password). Con il WiFi acceso il firmware spegne il Bluetooth |
| | **GPS** | acceso/spento |
| Schermo e audio | **Luminosità** | cursore, si applica subito |
| | **Spegnimento schermo** | mai / 15 s / 30 s / 1, 2, 5, 10 min |
| | **Avvisi audio** | ON/OFF, si applica subito |
| Sistema | **Informazioni** | ID nodo, hardware, versione firmware |
| | **Riavvia** | riavvio del nodo |
| | **Modalità standard** | riavvia con l'interfaccia classica Meshtastic (BaseUI) e Bluetooth acceso, come la voce della UI ufficiale. Per tornare a questa interfaccia: dall'app imposta *Display → Modalità display* su **Color** |
| | **Spegni** | spegne il T-Deck |

Ruolo, regione, preset, potenza, Bluetooth, WiFi e GPS vengono applicati dal firmware, che
**riavvia il nodo** quando serve. Luminosità, spegnimento schermo e avvisi si salvano dopo 3 secondi
senza riavvio.

---

## Stato delle verifiche (leggere!)

Cosa ho verificato:
- **La UI compila senza errori né warning** (`-Wall -Wextra`) contro LVGL **9.6.0**, la stessa
  versione di device-ui. Le schermate in `screenshots/` sono render reali di quel codice, con dati
  di prova (nodi intorno ad Avellino).
- **L'adattatore Meshtastic** (`TFTView_MTDark`) compila contro gli header reali di device-ui,
  il suo `lv_conf.h` e i protobuf Meshtastic.
- **Le modifiche al firmware** compilano contro i sorgenti reali e RadioLib alla versione
  fissata dal firmware. Il controllo ha già trovato e corretto un errore (accesso a un membro
  privato).
- Ho provato con la tastiera simulata la navigazione e l'invio di un messaggio, e la modifica
  del Setup.

Verificato sul PC reale (5 dicembre 2026):
- **Compilazione completa per ESP32-S3 riuscita**, ambiente `t-deck-mtdark`, Windows 11,
  pioarduino IDE con PlatformIO Core 6.2.0: **0 errori**. I 74 avvisi sono tutti di librerie
  esterne (Adafruit, LovyanGFX, PNGdec, NimBLE…) o di file originali Meshtastic; nessuno nei file
  di questo progetto.

- **Prova sul T-Deck Plus riuscita**: firmware caricato, interfaccia veloce, analizzatore di
  spettro funzionante.

Ancora da fare:
- Provare sull'hardware la scheda SETUP con le impostazioni complete. Se qualcosa non va, apri una
  *Issue* nella repo con una foto dello schermo o le ultime 30–40 righe del terminale.

Cose da controllare alla prima prova:
1. Il nodo compare e la lista NODI si popola (serve qualche minuto di ascolto).
2. CHAT: invio e ricezione sul canale primario.
3. SCAN: compare lo spettro. Se vedi "Bridge firmware non attivo", la patch firmware non è
   stata applicata.
4. Dopo aver aperto e chiuso SCAN, i messaggi continuano ad arrivare.

## Problemi noti e soluzioni

Tutti incontrati durante la prima compilazione reale, con la soluzione che ha funzionato.

### "The PlatformIO IDE extension is also installed… Which extension do you want to keep active?"
Hai installate sia **PlatformIO IDE** sia **pioarduino IDE**. Scegli **pioarduino IDE**, poi in
*Estensioni* **disinstalla PlatformIO IDE** e riavvia VS Code.

### `IncompatiblePlatform: … not compatible with PlatformIO Core v6.2.0-post.1 and depends on PlatformIO Core >=6.2.0`
Bug noto di pioarduino (issue
[pioarduino/platform-espressif32#563](https://github.com/pioarduino/platform-espressif32/issues/563)):
la versione 6.2.0.post1 viene letta come *più vecchia* della 6.2.0 e la piattaforma la rifiuta.
Va installata la 6.2.0 e bloccata lì. Lo script `prepara-windows.bat` lo fa da solo; a mano, con
VS Code aperto, menu *Terminale → Nuovo terminale* e incolla:

```powershell
$c="$env:USERPROFILE\.platformio\pioarduino-constraints.txt"; Set-Content $c "pioarduino==6.2.0"; [Environment]::SetEnvironmentVariable("UV_CONSTRAINT",$c,"User"); $env:UV_CONSTRAINT=$c; & "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m pip install --force-reinstall "pioarduino==6.2.0"; & "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" --version
```

L'ultima riga deve dire **PlatformIO Core, version 6.2.0** (senza "post"). Poi chiudi e riapri
VS Code. Quando pioarduino pubblicherà la versione corretta della piattaforma, il blocco si potrà
togliere eliminando la variabile d'ambiente utente `UV_CONSTRAINT`.

### `MissingPackageManifestError: Could not find one of 'package.json' manifest files in the package`
Un pacchetto è stato scaricato a metà durante un tentativo fallito (da noi era l'Arduino core).
Controlla in `C:\Users\<utente>\.platformio\packages` quale cartella **non** contiene
`package.json` (da noi: `framework-arduinoespressif32`), eliminala e ricompila: verrà riscaricata.

```powershell
Remove-Item -Recurse -Force "$env:USERPROFILE\.platformio\packages\framework-arduinoespressif32"
```

### "Folder contains a Dev Container configuration file. Reopen folder to develop in a container"
Chiudi l'avviso (X o *Don't Show Again*). **Non** usare *Reopen in Container*: servirebbe Docker
e scaricherebbe parecchi GB inutilmente.

### "You don't have permissions to push to meshtastic/firmware… create a fork?"
Clicca **Cancel**. Arriva dal pulsante di sincronizzazione di Git (accanto al nome del branch in
basso a sinistra), non serve per compilare. Il nome del branch deve restare **mtdark**.

### La compilazione sembra ferma su "Unpacking 100%"
Non è ferma: l'archivio delle librerie ESP32 è enorme e su Windows l'antivirus controlla ogni file
estratto. Possono servire 10–15 minuti.

### L'Upload ricompila tutto da capo
Può succedere che pioarduino rilevi cambiamenti nella configurazione dei componenti
("*Session completed with N changes*") e ricompili tutto prima di caricare. Lascialo finire senza
interrompere: il caricamento vero e proprio dura circa un minuto.

## Cosa non c'è (ancora) rispetto alla MUI originale

Mappa con tile offline, traceroute, gestione dei canali (aggiunta/modifica), MQTT e moduli,
lingua e tema, blocco schermo con PIN, backup/ripristino, modalità programmazione dal logo di
avvio, popup dei nuovi messaggi.
Per tutto questo resta disponibile l'app o la MUI originale (`env:t-deck-tft`).
