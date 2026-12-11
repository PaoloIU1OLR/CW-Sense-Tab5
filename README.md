# CW Sense Tab5

![CW Sense](tools/splash_cwsense.png)

**IT** · [EN](#english)

Decodifica del CW **dai microfoni del M5Stack Tab5**, con un motore di deduzione che cerca di *capire* il QSO come farebbe un operatore esperto, non solo di trascrivere i segni.

Progetto di IU1OLR. Nasce dall'esperienza di **OLR Suite Tab5** (CW Assist) e **TABSdr**.

## Funzioni (v0.4)
- **Ascolto dai due microfoni del Tab5**: si appoggia il Tab5 vicino all'altoparlante della radio. I due microfoni si possono usare sommati (predefinito: il tono arriva a tutti e due, il rumore di ciascuno no, quindi si legge meglio), il migliore dei due, solo il sinistro o solo il destro. Amplificazione regolabile (x1, x2, x4, x8) e misuratore di livello.
- **Decoder CW** con ricerca automatica del tono, oppure vicino a 600/700/800 Hz. Sensibilità 1–9. Il filtro si stringe da solo alle velocità medie e basse, per leggere meglio i segnali deboli.
- **Vista a chat del QSO**: i passaggi di una stazione a sinistra, quelli dell'altra a destra. Durante la trasmissione la stazione si riconosce dal segnale (tono, livello, velocità). A passaggio finito si usa il contenuto: chi dice "DE X" è X, e chi comincia col nominativo dell'altro senza DE è la stazione non nominata. Se ancora non basta, si alterna col passaggio precedente. Ogni fumetto mostra il nominativo dedotto e la confidenza; se è sbagliato, basta toccarlo per spostarlo.
- **Vista Chat / Vista Testo**: la chat a fumetti si può disattivare (utile nelle chiamate rapide, quando i passaggi delle due stazioni si incrociano). In vista testo il QSO scorre come in un decoder classico, con le stesse correzioni e deduzioni. La chat si scorre col dito (barra di scorrimento a destra).
- **Salva QSO**: il QSO si salva in un file di testo sulla SD (`/cwsense/qso_AAAAMMGG_HHMM.txt`), una riga per passaggio con chi trasmette e il testo, senza percentuali o misure.
- **Il tuo nominativo** si imposta toccandolo in alto nella scheda del QSO: viene evidenziato, corretto anche se decodificato con un errore e riconosciuto quando qualcuno chiama te.
- **Motore di deduzione**:
  - **Parole attaccate** divise: `CQCQDEIU1OLR` → `CQ CQ DE IU1OLR`, `NAMEJEAN` → `NAME JEAN`, `F5ROXF5ROXK` → `F5ROX F5ROX K`. **Parole spezzate** riunite: `IU1 OLR` → `IU1OLR`, `DEF 5ROX` → `DE F5ROX`.
  - **Correzione dal contesto**: i nominativi si "votano". Una volta confermato `IK1ABC`, un `IK1ABG` o un `IK1A*C` diventa `IK1ABC`, anche nei passaggi già scritti. Si correggono anche gli errori nelle pause tra le lettere (`NNQ` ha gli stessi segni di `CQ`). Le parole corrette sono sottolineate.
  - **Scheda del QSO**: per ciascuna stazione nominativo, nome, QTH, RST dato, referenza POTA/SOTA/WWFF e locatore, ognuno con la sua confidenza (sale quando un dato viene ripetuto o confermato dall'altro, es. "TU MARIO"). Mostra anche la fase del QSO: CQ, risposta, scambio, saluti.
  - **Nuovo QSO** riconosciuto da solo quando compare un terzo nominativo.
- **Demo**: QSO di prova a due stazioni con toni, livelli e velocità diversi, parole attaccate, evanescenza e rumore. Si sente anche dall'altoparlante.
- **Cuffie**: con le cuffie inserite l'altoparlante si spegne.
- **Rotazione automatica** dello schermo anche in verticale (chat sopra, scheda del QSO sotto, tasti su due righe), oppure fissa orizzontale/verticale dal tasto "Rot."; luminosità a 5 livelli; schermata d'avvio con il cervello-rete neurale, versione e data di compilazione.
- Interfaccia in **italiano e inglese**.
- Impostazioni su SD in `/cwsense.txt`. Nominativo e lingua si leggono anche da `/suite_config.txt` della OLR Suite, senza mai modificarlo.

## Installazione
Nella cartella [`releases`](releases) c'è `CWSense_Tab5_v0.2.bin`: solo l'applicazione, da installare dalla SD con **M5Launcher**.

## Installazione
- **Dal browser**: web flasher IU1OLR → https://paoloiu1olr.github.io/iu1olr-firmware/
- **M5Launcher**: nella cartella [`releases`](releases) c'è `CWSense_Tab5_v0.4.bin` (solo l'applicazione), da copiare sulla SD.
- **esptool / M5Burner**: nella cartella [`bin`](bin) c'è l'immagine completa `CWSense_Tab5_v0.4_merged.bin` (da scrivere all'indirizzo 0x0).

## Compilazione
- **PlatformIO** (consigliato): il progetto è nella cartella [`platformio`](platformio), da copiare in una cartella **senza spazi** (ESP-IDF non li accetta), es. `Documenti\PlatformIO\Projects\CWSense_PIO`. `src_dir` punta alla cartella dello sketch. Il file usa la stessa configurazione del core della OLR Suite Tab5.
- **Arduino IDE 2.x**: core M5Stack esp32 3.3.x, scheda M5Stack Tab5, PSRAM abilitata. Aprire `CWSense_Tab5/CWSense_Tab5.ino`. Librerie: M5Unified, M5GFX.

La cartella `test` contiene una prova da eseguire sul PC (`g++ -O2 -I../CWSense_Tab5 test_host.cpp`): genera un QSO, lo decodifica e mostra cosa ha dedotto il motore.

## Licenza
Uso non commerciale. Per usare o modificare parti sostanziali del codice contattare IU1OLR (GitHub @PaoloIU1OLR).

---

## English

CW decoding **from the M5Stack Tab5's microphones**, with a deduction engine that tries to *understand* the QSO the way an experienced operator would, not just transcribe the dots and dashes.

Project by IU1OLR, built on the experience of **OLR Suite Tab5** (CW Assist) and **TABSdr**.

### Features (v0.4)
- **Listens through the Tab5's two microphones**: place the Tab5 near the radio's speaker. The two microphones can be summed (default: the tone reaches both while each mic's own noise does not, so it reads better), or you can use the better one, the left one or the right one. Adjustable gain (x1, x2, x4, x8) and a level meter.
- **CW decoder** with automatic tone search, or locked near 600/700/800 Hz. Sensitivity 1–9. The filter narrows by itself at medium and low speeds, so weak signals read better.
- **Chat view of the QSO**: one station's overs on the left, the other's on the right. While a station transmits it is recognised by its signal (tone, level, speed). When the over ends, the content decides: whoever says "DE X" is X, and an over that starts with the other station's callsign without DE belongs to the station that is not named. If that is still not enough, the over alternates with the previous one. Each bubble shows the deduced callsign and a confidence; tap it to move it if it is wrong.
- **Chat view / Text view**: the bubble chat can be turned off (handy in fast exchanges, when the two stations' overs overlap). In text view the QSO scrolls like a classic decoder, with the same corrections and deductions. Scroll with your finger (scrollbar on the right).
- **Save QSO**: the QSO is saved to a text file on SD (`/cwsense/qso_YYYYMMDD_HHMM.txt`), one line per over with the sender and the text, no confidence or measurements.
- **Your callsign** is set by tapping it at the top of the QSO card: it is highlighted, corrected even when decoded with an error, and recognised when someone calls you.
- **Deduction engine**:
  - **Run-together words** are split: `CQCQDEIU1OLR` → `CQ CQ DE IU1OLR`, `NAMEJEAN` → `NAME JEAN`, `F5ROXF5ROXK` → `F5ROX F5ROX K`. **Broken words** are joined: `IU1 OLR` → `IU1OLR`, `DEF 5ROX` → `DE F5ROX`.
  - **Context correction**: callsigns are "voted". Once `IK1ABC` is confirmed, `IK1ABG` or `IK1A*C` becomes `IK1ABC`, also in overs already on screen. Letter-spacing errors are fixed too (`NNQ` has the same elements as `CQ`). Corrected words are underlined.
  - **QSO card**: for each station the callsign, name, QTH, RST sent, POTA/SOTA/WWFF reference and locator, each with its own confidence (it rises when a value is repeated or confirmed by the other station, e.g. "TU MARIO"). It also shows the QSO phase: CQ, answer, exchange, closing.
  - **New QSO** detected automatically when a third callsign appears.
- **Demo**: a two-station test QSO with different tones, levels and speeds, run-together words, fading and noise. It also plays through the speaker.
- **Headphones**: the speaker turns off while headphones are plugged in.
- **Automatic screen rotation** including portrait (chat on top, QSO card below, buttons on two rows), or fixed landscape/portrait from the "Rot." button; 5 brightness levels; boot screen with the neural-network brain, build version and date.
- **Italian and English** interface.
- Settings on SD in `/cwsense.txt`. Callsign and language are also read from OLR Suite's `/suite_config.txt`, which is never modified.

### Install
- **From the browser**: IU1OLR web flasher → https://paoloiu1olr.github.io/iu1olr-firmware/
- **M5Launcher**: the [`releases`](releases) folder contains `CWSense_Tab5_v0.4.bin` (application only), to be copied to the SD card.
- **esptool / M5Burner**: the [`bin`](bin) folder contains the full image `CWSense_Tab5_v0.4_merged.bin` (write it at address 0x0).

### Build
- **PlatformIO** (recommended): the project is in the [`platformio`](platformio) folder; copy it to a folder **without spaces** (ESP-IDF does not accept them), e.g. `Documents\PlatformIO\Projects\CWSense_PIO`. `src_dir` points to the sketch folder. It uses the same core configuration as OLR Suite Tab5.
- **Arduino IDE 2.x**: M5Stack esp32 core 3.3.x, M5Stack Tab5 board, PSRAM enabled. Open `CWSense_Tab5/CWSense_Tab5.ino`. Libraries: M5Unified, M5GFX.

The `test` folder contains a PC test (`g++ -O2 -I../CWSense_Tab5 test_host.cpp`): it generates a QSO, decodes it and prints what the engine deduced.

### License
Non-commercial use. To use or modify substantial parts of the code, contact IU1OLR (GitHub @PaoloIU1OLR).
