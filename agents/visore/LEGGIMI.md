# Visore della riduzione passo passo

Mostra una o due run di PELCR a 1 rank, un passo alla volta. Un passo è un messaggio tolto dalla coda.
Per ogni passo si vedono il grafo (nodi con i due lati, archi con i pesi, messaggi in coda), il messaggio
trattato e che cosa è successo. Con due run si vede dove il lavoro si separa.

Pagina pronta: `dd2-visore.html`, dd2 = (δ)(δ)2 con `PELCR_REV=1`, A con `PELCR_MIRROR=0` (orientamento
dall'ordine di arrivo, 553 composizioni), B con l'orientamento dai lati del nodo del fire (`PELCR_MIRROR=3`,
il comportamento normale dal 2026-12-20, 490 composizioni). Le due run sono uguali fino al passo 50; al
passo 51 n13 fa due fire e i nodi nuovi n47 e n48 escono rovesciati in B. Primo ADDREV: passo 148 in B,
317 in A. Si apre nel browser, anche senza rete.

## Per qualunque termine: `make visore`

    make visore FILE=dd2.plcr                          una run, con i default (PELCR_REV=1)
    make visore FILE=dd2.plcr A='PELCR_MIRROR=0' B=    due run: A con PELCR_MIRROR=0, B con i default
    make visore FILE=lean/dd2.lean                     un file nella sintassi di Lean 4
    make visore EXPR='(\x.(x)x)\y.y'                  un termine (anche LEANEXPR='...')
    make visore FILE=dd3.plcr FIRES=2000               ogni run si ferma dopo 2000 composizioni
    make visore FILE=dd3.plcr A='PELCR_RUNS=0' B=      senza e con le catene di unari (nei sorgenti dal 21/12)

- `A` e `B` sono liste di variabili d'ambiente, come le varianti di `aggregazione.sh`; `PELCR_REV=1` se non
  dicono altro. Con uno solo dei due la pagina ha un pannello.
- `agents/visore/visore.sh` (lanciato dal Makefile) prende HEAD con `git archive`, applica `PATCHES` (un
  esperimento) e poi `visore.patch`, e compila una volta sola in una cartella fuori dal repository
  (`$TMPDIR/pelcr-visore-<uid>`, oppure `VISOREBUILD`): dentro il repository `git apply` salterebbe i file.
  Ricompila quando cambiano HEAD, le patch o `Makefile.head`. Le modifiche non committate non ci sono.
- Ogni run è un `make run` a un rank in quella cartella, con il grafo freddo in memoria e
  `PELCR_STEPDUMP`; poi `build_viewer.py`. La pagina va in `OUTPUT/visore/<nome>.html` (il nome dice il
  termine, le patch e le run; `NAME=...` lo sceglie, `TITLE=...` il titolo). I dump si cancellano
  (`KEEP=1` li tiene, compressi).
- Misure nel cloud: dd2 con `A='PELCR_MIRROR=0' B=` dà la stessa pagina di `dd2-visore.html` (stessi dati,
  prima differenza al passo 51) in 8 s compresa la compilazione; dd3 con `catene-unari.patch` e due run nel
  modo 3 circa un minuto, pagina di 6 MB. Un dump tiene il grafo intero a ogni passo (dd3 con
  `PELCR_MIRROR=0`: 2 GB): per termini più grandi conviene `FIRES`.

## Read-back di un passo

Il bottone "read-back" di ogni pannello legge il termine dal grafo del passo mostrato: alla fine la forma
normale, prima un approssimante (⊥ dove non si è ancora osservato niente), anche nella sintassi di Lean, con il
numero di cammini osservati. È lo stesso codice di `make nf` (`agents/readback/pelcr_c_readback.py` con il
decoder in `agents/readback/vendor`), che `build_viewer.py` mette nella pagina; nel browser lo esegue Pyodide
(Python in WebAssembly, v0.26.2 da cdn.jsdelivr.net: circa 10 MB la prima volta, poi dalla cache), in un worker
che si può interrompere. Serve la rete; `?pyodide=<url>` nell'indirizzo della pagina sceglie un'altra copia di
Pyodide. Il grafo passato al decoder è quello che scriverebbe `read_back.c`: tutti i nodi e gli archi del
passo, tranne gli ADDREV tenuti dai nodi; la coda no. Per questo il dump ha, a ogni passo, la radice (`"p"`,
0 finché il primo messaggio non la raggiunge) e le variabili libere (`"f"`). Nel cloud (2026-12-21): dd2 dà
alla fine la stessa forma normale di `make nf` in entrambe le run, `fun x => f (g x) x` pure; a metà dd2 è ⊥
con i cammini osservati che crescono (modo 3: 2 al passo 550, 10 al 680, 18 al 700 e già la forma normale).

## File

- `visore.patch`: il dump per passo. Solo per il visore, non va nei sorgenti; funziona a 1 rank.
  Numero progressivo `lvid` nei nodi (`h/graph.h`, `graph.c`); i nodi rimossi non vengono liberati, così il
  numero resta valido; i nodi del costruttore hanno lo stesso numero prima e dopo la creazione (`dvm.c`);
  eventi testuali in `NodeCombustion`, `EotArrival`, `SinkRemove` e `rev.c`; `LvDump` dopo ogni messaggio
  trattato (`combustion.c`), attivato da `PELCR_STEPDUMP=<file>`.
- `visore.sh`: `make visore` (sopra).
- `build_viewer.py`: dal dump alla pagina.
- `viewer.html`: il modello della pagina (canvas). `viewer-svg.html`: la prima versione (SVG, un'istantanea
  completa per passo), con `build_viewer.py --svg`, solo per run piccole.
- `dd2-m0.jsonl.gz`, `dd2-m3.jsonl.gz`: i dump delle due run di dd2.

## Come si rifà

In una copia del repo (o in un worktree), perché la patch cambia i sorgenti:

    git apply agents/visore/visore.patch
    make gcombustion
    PELCR_REV=1 PELCR_MIRROR=0 PELCR_STEPDUMP=/tmp/dd2-m0.jsonl make run FILE=dd2.plcr
    PELCR_REV=1 PELCR_STEPDUMP=/tmp/dd2-m3.jsonl make run FILE=dd2.plcr
    python3 agents/visore/build_viewer.py dd2-visore.html \
        "dd2 = (δ)(δ)2, 1 rank, PELCR_REV=1: orientamento normale contro modo 3" \
        /tmp/dd2-m0.jsonl "PELCR_MIRROR=0 (normale)" /tmp/dd2-m3.jsonl "PELCR_MIRROR=3 (dai lati del nodo)"

`make run` a un rank tiene il grafo freddo in memoria (senza `PELCR_COLD_SINK`). Nel cloud (2026-12-20) i
dump fatti così sono identici byte per byte a quelli qui. Con una run sola la pagina ha un pannello. Con un
nome che finisce in `.json` `build_viewer.py` scrive solo i dati: `viewer.html` senza dati li legge da un
`data.json` accanto.

dd3 con `PELCR_MIRROR=3`: `PELCR_REV=1 PELCR_STEPDUMP=/tmp/dd3-m3.jsonl make run FILE=dd3.plcr` (9 s, dump di
0,49 GB), poi `build_viewer.py dd3-m3-visore.html "dd3 = (δ)(δ)3, ..." /tmp/dd3-m3.jsonl "PELCR_MIRROR=3"`
(circa 25 s, pagina di 3,1 MB, non nel repo): 8.253 passi, 4.994 composizioni, 3.027 nodi creati, fino a
1.149 nodi, 1.323 archi e 183 messaggi insieme, 98 livelli. La run di dd3 con `PELCR_MIRROR=0` ha un dump di
2 GB (18.816 passi, 9.213 composizioni) e si può aggiungere come seconda run.

## Formato del dump: una riga JSON per passo

    {"s": passo, "c": [composizioni, fires, ottimizzazioni dell'uno, ADDREV inviati, pesi cambiati da ADDREV],
     "p": la radice (0 finché il primo messaggio non la raggiunge), "f": [[id, nome], ...] (solo con variabili libere),
     "m": messaggio trattato nel passo (null al passo 0),
     "n": [[id, freddo, eot sinistro, eot destro], ...],
     "e": [[bersaglio, lato bersaglio, sorgente, lato sorgente, peso, segno, revkeep], ...],
     "q": [messaggio, ...],
     "ev": ["evento", ...]}

- `n`: i nodi vivi, caldi e freddi; il secondo campo è 1 se il nodo è freddo. `q`: la coda (incoming più il
  buffer locale). `ev`: che cosa è successo nel passo (in inglese; la pagina li traduce).
- Messaggio: `[tipo, sorgente, lato sorgente, sto sorgente, bersaglio, lato bersaglio, sto bersaglio, peso,
  in_buffer_locale]`. Tipi: 1 ADD, 3 EOT, 13 ADDREV, 14 EOTADD. EOT: il nodo chiuso è la sorgente, sul lato
  del messaggio. ADDREV: la sorgente è il nodo dove resta B, il bersaglio è v (la sorgente di B). `sto` è il
  valore di PELCR: IN = 1 caldo, OUT = 0 freddo.
- Lati: LEFT = 1, RIGHT = 0. Un arco sta nel nodo bersaglio ed esce dalla sorgente da un lato.
- Segno: 1 PLUS; 0 MINUS (scaricato); 2 ADDREV tenuto dal nodo (REVSIGN). revkeep = 1: arco di peso 1 che
  aspetta il suo ADDREV; l'ottimizzazione dell'uno non può spostarlo.
- Peso vuoto (`""`, mostrato ε): la parola vuota senza il flag di uno.

## La pagina

- Dati per differenze: un fotogramma chiave ogni 256 passi e le differenze fra un passo e il successivo; il
  dump si legge riga per riga (anche `.gz`).
- Layout a strati (predefinito): gli archi vanno dall'alto (sorgente, assioma) al basso (bersaglio, cut).
  Il livello di un nodo, fissato quando compare, è 0 se non ha archi uscenti, altrimenti 1 + il massimo
  livello dei nodi verso cui escono i suoi archi (nel grafo o in coda): il nodo nuovo di un fire sta sopra le
  sorgenti di XJ e XI e la nuova generazione sale. Grafo freddo nella fascia azzurra a sinistra, archi freddi
  (quelli che stanno in un nodo freddo) in blu. In una riga un nodo va al baricentro dei vicini già piazzati,
  sul punto libero più vicino, e poi non si muove più; nessuna sovrapposizione fra nodi presenti insieme.
  Layout libero (a forze, nodi fissi dalla prima comparsa) nel menu, solo per dump sotto i 50 MB.
- Nodo: porta sinistra rossa, destra blu, piena se il lato è chiuso (EOT); grigio se freddo; tratteggiato se
  non ancora creato (i nodi del costruttore nascono con il primo messaggio che arriva). Arco dalla porta della
  sorgente a quella del bersaglio; scaricato puntinato grigio; ADDREV tenuto viola tratteggiato; revkeep un
  anello viola. Coda tratteggiata azzurra (EOTADD con una barretta sulla punta, ADDREV viola, EOT un cerchio
  tratteggiato sulla porta che chiuderà). Messaggio del passo in giallo; verde nuovo, arancio cambiato (segno
  o peso), rosso tolto, rispetto al passo prima.
- Zoom: nodi, scritte e spessori restano della stessa misura sullo schermo finché i nodi non si toccano;
  allontanandosi molto si rimpiccioliscono con il disegno (visione d'insieme). Cursore "nodi", tasti + e −.
- Comandi: frecce (Maiusc ×10), spazio avvia, `d` prima differenza, `f` inquadra, `r` risalto del passo
  (attenua tutto tranne quello che il passo tocca), Esc toglie la selezione; clic su un nodo lo evidenzia nei
  due pannelli; ricerca del prossimo evento (fire, fire con nodo freddo, ottimizzazione dell'uno, prodotto
  nullo, ADDREV, EOT, nodo rimosso); "segui il messaggio" sposta la vista sul nodo che riceve il messaggio;
  "allinea: stesse composizioni" mette B al primo passo con almeno le composizioni di A. Grafico in alto:
  composizioni a ogni passo e differenza A − B; un clic sceglie il passo.
