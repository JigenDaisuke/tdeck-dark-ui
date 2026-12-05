# TDeck Dark UI

**Interfaccia scura alternativa per [Meshtastic®](https://meshtastic.org) su LILYGO T-Deck / T-Deck Plus**
*Alternative dark user interface for Meshtastic® firmware on the LILYGO T-Deck / T-Deck Plus*

![Panoramica](screenshots/00_overview.png)

> Progetto amatoriale indipendente, **non affiliato né approvato da Meshtastic LLC**.
> Independent hobby project, **not affiliated with or endorsed by Meshtastic LLC**.

## Cos'è

Una nuova "vista" per la libreria [`device-ui`](https://github.com/meshtastic/device-ui) usata dal
firmware Meshtastic sui dispositivi con schermo TFT. Gira **dentro** il firmware ufficiale: il nodo
resta pienamente compatibile con la rete Meshtastic, l'app e le altre funzioni.

- **6 schede**: HOME · CHAT · NODI · RADAR · SCAN · SETUP
- **Tastiera e trackball**: tutto si usa senza touch (il touch funziona comunque)
- **Analizzatore di spettro 863–870 MHz** con peak hold e waterfall, misurato dalla SX1262
- **Radar**: distanza e azimut dei nodi rispetto alla tua posizione GPS
- **Chat**: canali e messaggi diretti, con conferma di consegna
- **Impostazioni complete**: nome del nodo, ruolo, regione, preset, potenza, Bluetooth, WiFi (con
  rete e password), GPS, luminosità, spegnimento schermo, avvisi, informazioni, riavvio, spegnimento
  e **riavvio in modalità standard** (BaseUI), con gli stessi comandi della UI ufficiale

| HOME | CHAT | NODI |
|---|---|---|
| ![](screenshots/01_home.png) | ![](screenshots/02_chat.png) | ![](screenshots/03_nodi.png) |
| **RADAR** | **SCAN** | **SETUP** |
| ![](screenshots/04_radar.png) | ![](screenshots/05_scan.png) | ![](screenshots/07_setup.png) |
| **SETUP – Sistema** | **Scelta di un'opzione** | **Modalità standard** |
| ![](screenshots/08_setup_sistema.png) | ![](screenshots/09_dialog_scelta.png) | ![](screenshots/11_dialog_modalita_standard.png) |

## Stato

⚠️ **Sperimentale.**

- ✅ **Compila per ESP32-S3**: build completa riuscita il 5 dicembre 2026 su Windows 11 con
  VS Code + pioarduino IDE (PlatformIO Core 6.2.0), **0 errori**; i 74 avvisi sono tutti di
  librerie esterne o di file originali Meshtastic, nessuno nel codice di questo progetto.
- ✅ **Provato sul T-Deck Plus** (5 dicembre 2026): l'interfaccia è **veloce** e l'**analizzatore di
  spettro funziona**.
- ⏳ **Da provare sull'hardware**: la nuova scheda SETUP con le impostazioni complete.

Usalo a tuo rischio e segnala i problemi nelle *Issues*.

Versioni di riferimento:

| Componente | Commit |
|---|---|
| meshtastic/firmware | `0ec0660559f9d74762f78e1c9e9b9a8b5436cfda` |
| meshtastic/device-ui | `38cd6a53027349948781767ea0e0aa8bf5079b2f` |

## Installazione facile su Windows

1. Installa **Git for Windows**, **Visual Studio Code** e l'estensione **pioarduino IDE**
   (non "PlatformIO IDE": il firmware usa la piattaforma pioarduino, e le due estensioni non possono
   stare attive insieme).
2. Scarica [`scripts/prepara-windows.bat`](https://github.com/JigenDaisuke/tdeck-dark-ui/raw/main/scripts/prepara-windows.bat) e aprilo con un doppio clic:
   prepara tutto in `C:\meshtastic` (firmware, device-ui e patch applicate) e blocca pioarduino
   alla versione 6.2.0 (vedi [Problemi noti](docs/INSTALLAZIONE.md#problemi-noti-e-soluzioni)).
   Lancialo con VS Code **chiuso**.
3. In VS Code apri la cartella `C:\meshtastic\firmware`, scegli l'ambiente **`t-deck-mtdark`** e compila.
   La **prima** compilazione scarica e prepara tutto: conta **1–1,5 ore**.

Qualcosa non va? Leggi **[Problemi noti e soluzioni](docs/INSTALLAZIONE.md#problemi-noti-e-soluzioni)**.

## Installazione (in breve, da terminale)

```bash
# le tre cartelle devono stare una accanto all'altra
git clone https://github.com/JigenDaisuke/tdeck-dark-ui.git
git clone https://github.com/meshtastic/firmware.git
git clone https://github.com/meshtastic/device-ui.git
cd device-ui && git checkout -b mtdark 38cd6a53027349948781767ea0e0aa8bf5079b2f
git am ../tdeck-dark-ui/patches/device-ui.patch && cd ..
cd firmware  && git checkout -b mtdark 0ec0660559f9d74762f78e1c9e9b9a8b5436cfda && git submodule update --init
git am ../tdeck-dark-ui/patches/firmware.patch
pio run -e t-deck-mtdark -t upload
```

Guida passo-passo per Windows (VS Code + PlatformIO), comandi da tastiera e dettagli tecnici:
**[docs/INSTALLAZIONE.md](docs/INSTALLAZIONE.md)**

## Aggiornare a una nuova versione

Chiudi VS Code e rilancia `scripts/prepara-windows.bat`: scarica l'ultima versione delle patch e la
riapplica. Poi riapri VS Code e ricompila `t-deck-mtdark` (molto più veloce della prima volta).

## Contenuto della repo

| Percorso | Contenuto |
|---|---|
| `patches/device-ui.patch` | la nuova vista (`MTDARK_VIEW`) per device-ui |
| `patches/firmware.patch` | sweep di spettro sicuro nel driver SX126x, thread bridge, ambiente `t-deck-mtdark` |
| `src/` | i file nuovi in chiaro, per consultazione |
| `screenshots/` | schermate 640×480 (render ×2 del display 320×240) |
| `docs/` | guida completa in italiano |

## Prestazioni

La UI è pensata per l'ESP32-S3: gli oggetti grafici vengono creati una volta sola e poi si
aggiornano solo i testi che cambiano davvero. Misure sul banco di prova (stesso codice, PC):

| Operazione | Prima | Ora |
|---|---|---|
| Aggiornamento lista nodi (60 nodi) | 6 067 µs | 105 µs |
| Pixel inviati al display per aggiornamento lista | 51 238 | 5 610 |
| Barra di stato con valori invariati | 94 µs | 3 µs |
| Cambio scheda | 1 770 µs | 613 µs |

## Come funziona lo spettro

La UI non tocca mai la radio. Quando la scheda SCAN è aperta chiede uno sweep al firmware, che lo
esegue nel driver SX126x sotto il lock radio. Lo sweep viene saltato se c'è traffico mesh in arrivo
o in coda, e al termine la radio viene riconfigurata come prima. Uno sweep (71 punti) dura circa 70 ms,
uno ogni ~0,5 s, e **solo con SCAN aperta**.

## Licenza

GPL-3.0, come il firmware Meshtastic e device-ui da cui deriva. Vedi [LICENSE](LICENSE).

## Marchi

Meshtastic® is a registered trademark of Meshtastic LLC. Meshtastic software components are released
under various licenses, see GitHub for details. No warranty is provided - use at your own risk.

Autore: IU8UUT (Tony) — Avellino
