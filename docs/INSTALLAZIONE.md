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
3. In VS Code: icona *Estensioni* → cerca **PlatformIO IDE** → *Installa*. Attendi che finisca
   (installa da solo Python e gli strumenti).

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

1. VS Code → *File → Apri cartella…* → `C:\meshtastic\firmware`.
2. Barra blu in basso: clic sull'ambiente (`Default (firmware)`) → scegli **`env:t-deck-mtdark`**.
3. Clic sulla **spunta ✓ (Build)**.

La prima compilazione scarica il toolchain ESP32 (circa 1 GB): conta 15–30 minuti.
Le successive durano pochi minuti.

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

## Setup: cosa salva davvero

- **Ruolo**: CLIENT / CLIENT_MUTE / CLIENT_HIDDEN / TRACKER. Il ROUTER non è proposto apposta,
  perché Meshtastic lo sconsiglia sui portatili.
- **Modem**: gli 8 preset principali. **Potenza**: 10/14/17/20/22 dBm (22 è il massimo della
  SX1262 del T-Deck; il limite EU per 869.4–869.65 è 27 dBm ERP).
- Le modifiche diventano **ambra** finché non premi **SALVA MODIFICHE**. Cambiare il ruolo fa
  riavviare il nodo. Cambiare il preset ti porta su un'altra "rete": gli altri nodi devono
  usare lo stesso preset.
- **Backlight** e **avvisi audio** si applicano subito e vengono salvati dopo 3 secondi.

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

Cosa **non** ho potuto fare da qui:
- **La compilazione completa per ESP32 e la prova sul T-Deck.** È il primo passo da fare da te.
  Se la build si ferma, apri una *Issue* nella repo con le ultime 30–40 righe del terminale.

Cose da controllare alla prima prova:
1. Il nodo compare e la lista NODI si popola (serve qualche minuto di ascolto).
2. CHAT: invio e ricezione sul canale primario.
3. SCAN: compare lo spettro. Se vedi "Bridge firmware non attivo", la patch firmware non è
   stata applicata.
4. Dopo aver aperto e chiuso SCAN, i messaggi continuano ad arrivare.

## Cosa non c'è (ancora) rispetto alla MUI originale

Mappa con tile offline, traceroute, impostazioni avanzate (WiFi/BT/MQTT/moduli), modalità
programmazione dal logo di avvio, popup dei nuovi messaggi, blocco schermo.
Per tutto questo resta disponibile l'app o la MUI originale (`env:t-deck-tft`).
