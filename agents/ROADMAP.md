# Roadmap

_Ultimo aggiornamento: 2026-12-19. Branch di lavoro: `addrev-frontend` (5a1a54f, uguale a origin:
`addrev-order.patch`, `scripts/test_classes.sh`, `pelcrexamples/dd2succ.plcr`).
I resoconti con tutti i numeri sono nei documenti del progetto claude.ai "PELCR" (`claude/PELCR-*.md`,
elenco in `MEMORY.md`); qui stato e passi aperti._

## In corso

### Accumulo degli unari: ADDREV (`PELCR_REV=1`)

Stato: committato in 083b586 (2026-11-26), sopra EOTADD (329904f), dentro `addrev-frontend`. Meccanismo di
Marco: una catena di archi unari diventa un solo arco. Per ora niente safe operators, solo l'accumulo degli unari.

- [x] Un rank: read-back 88/88, 582 termini casuali, 17/17 nf e Obs = EX
- [x] Limite all'accumulo: `PELCR_REV_CAP` (REVLETTERS = 8), MAXLETTERS = 64
- [x] dd4 da 3,86 M a 0,93 M composizioni; dd5 completo sul Mac (211 s, 252,7 M composizioni, 16,9 GB)
- [x] dd6 completo su iulia (2026-12-07, vedi sotto)
- [x] Più rank: crash in `RevArrive` corretto da `addrev-order.patch` (5a1a54f, 2026-12-19).
      Campo `revkeep` in `struct edge`: l'arco che aspetta un ADDREV non viene spostato dall'ottimizzazione
      dell'uno. Stress dd2succ a 4 e 8 rank con PELCR_REV=1: 0882246 9 crash su 60 run, la patch 0
      (`OUTPUT/addrev-order-2026-12-19/risultati.txt`). Va spuntata anche la voce in Safe-PELCR (Marco)
- [ ] Più rank: lavoro e grafo finale cambiano con NP e da una run all'altra (dd4 a 2 rank fra 173.000 e 482.000
      composizioni): uno speedup va riportato con le composizioni
- [ ] A un rank PELCR_REV=1 fa circa tre volte le composizioni di 2–8 rank (dd4: 934.344 contro 300.000–370.000,
      anche in 0882246): capire da dove viene la differenza
- [ ] Separare i contatori del lavoro: composizioni ordinarie, composizioni/concatenazioni ADDREV e
      one-optimization (conservando `edge_compositions` per compatibilità). I contatori devono essere azzerati
      per termine, riportati nei log/stats e aggregati anche dal backend persistente; servono per spiegare perché
      un limite o un'aggregazione ADDREV più aggressiva cambia il numero totale di composizioni.
- [ ] dd-n I I come banco di prova: BOHM lo riduce con poche interazioni, PELCR supera 5 GB già a dd3 I I
- Riferimento, non da implementare per ora: bozza dei safe operators speculativi su DVR (`Ped000628.tex`,
  copia in `agents/paper/`; paper: vedi la sezione "Paper sui safe operators in DVR")
- [x] ADDREV senza limite (= composizioni di ADDREV con l'aggregazione speculativa delle catene di w), 2026-12-14:
      quasi le stesse composizioni del limite 8 (dd4 −0,7 %, dd2 I I −19 %, dd3 I I uguale e sempre oltre 5 GB);
      risultati in `OUTPUT/addrev-nocap-2026-12-14/` e `claude/PELCR-safe-operators-bozza.md`
- [x] Test delle regole della bozza (copia nel cloud, 2026-12-14; patch e risultati in
      `OUTPUT/safe-rules-2026-12-14/`): senza tag risultati sbagliati (dd2 su succ/0 dà 2), con il tag tradotto in
      DVR (due varianti) corrette ma 0 cancellazioni; senza ADDREV ogni peso ha al più una lettera w
- [x] SR solo dove ADDREV fa incontrare i pesi (idea di Marco, 2026-12-14): sbagliato anche così (dd2 su succ/0
      dà 2); la lettera di sotto di ogni sequenza cancellabile viene sempre annichilata più avanti dal suo duale
      (dd2 I I: 53 sequenze, 255 incontri), quindi non è safe e un aggregato speculativo si scioglierebbe sempre
- [ ] Trovare le lettere mai annichilate ("chiuse per sempre", per esempio nei pesi del grafo finale) e vedere
      se formano sequenze cancellabili: è lì che agirebbero le SR di Asperti
- [ ] Tag di safeness fedele in DVR (regola (ii): duplicazione da λ/@) e contrazione di cammini con la condizione
      delle SR, più generale di ADDREV: senza queste due cose le regole della bozza non si possono provare
- [ ] dd3 I I: dopo le 39 famiglie (prima di 100.000 composizioni) il grafo cresce di circa 0,6 nodi per
      composizione; ADDREV scatta circa 1.000 volte, l'ottimizzazione dell'uno circa l'1 %. Classificare i residui
      di quella fase in una copia strumentata

### Test in tre classi (`scripts/test_classes.sh`)

Stato: driver scritto e provato nel cloud il 2026-12-19 (NP 1, 2, 4; PELCR_REV 0 e 1): 0882246 e la patch danno
gli stessi risultati su tutti i test, nello stress 9 crash contro 0. Ogni run passa da un target del Makefile.
Classi: A risultato leggibile (read-back attraverso il backend; riga `Result` per i termini con costanti, solo le
famiglie per quelli con risultato strutturato), B solo il grafo condiviso (JSON e GML dal frontend), C SINK che
conta (frontend con `PELCR_COLD_SINK=count`; job MPI con scarto locale, `make bench`). Dettagli in
`claude/PELCR-frontend-backend.md`, risultati in `OUTPUT/addrev-order-2026-12-19/`.

- [x] Commit di patch, driver ed esempio: 5a1a54f (Marco, 2026-12-19). Restano fuori i CSV cancellati di `LOGS/`
      e `parser.output`
- [ ] Tutti i test su iulia (Marco; dalle sessioni di Claude iulia non si raggiunge). Dopo `git pull`:
      `make gcombustion shared crypto`; `MPIRUNFLAGS` come in MEMORY ("Macchine"); il decoder del read-back:
      `OUTPUT/cloud-transfer/ndpelcr-0f17c0f2.tar.gz` (dal repo ND-PELCRVM, commit 0f17c0f2) copiato e scompattato
      su iulia, `export NDPELCR_PYTHON=<dove>/code/ND-VM-PELCR/python`. Poi le tre invocazioni nell'intestazione
      dello script (tutto a NP 1–128; dd5 in classe C a 16–128 rank; dd6 a 128). Per il confronto: un worktree a
      0882246 con lo stesso script e `pelcrexamples/dd2succ.plcr`, la stessa invocazione, poi
      `scripts/test_classes.sh compare <cartella 0882246> <cartella patch>`

### Paper sui safe operators in DVR: indicazioni per l'agente

Stato: Marco ha chiesto di iniziare dalla sezione 3. Prima prova locale in `agents/paper/sezione-3.md` (2026-12-14). Restano aperti il passaggio alle reti e il trattamento dei moltiplicativi.
- 2026-12-15: il progetto del paper prosegue in `~/marco.live/TEX/2026/Safe-PELCR/`. La bozza in `agents/paper/` è un collegamento. Le note qui sono copie storiche.
- 2026-12-14: Marco chiede i safe per PELCR. Priorità a `agents/paper/teorema-26-pelcr.md` (separazione dei nomi in product1). Nota DVR generale accantonata. Cancellazione e certificato locale aperti.
- 2026-12-14: `agents/paper/sr12-locale-pelcr.md`. Cancellazione bilaterale dimostrata in product1. Il bilancio delle lunghezze esclude residui identici per la cancellazione unilaterale riuscita. Aperta la conservazione di Obs con residui diversi.
Prima della stesura distinguere la commutazione locale dalla conservazione dei prodotti nulli e dei residui.
Un agente scrive una nuova versione della bozza di Marco
"Sharing Graphs, Safe Rules and Directed Virtual Reduction" (`Ped000628.tex`, circa giugno 2000).

**Da leggere prima di tutto**
- `agents/README.md`, `agents/MEMORY.md` (sezione "Safe operators speculativi") e questa ROADMAP.
- `agents/paper/bozza-Ped000628.tex`: copia della bozza. Mancano le figure (`.pstex_t`, `.eepic`), il file
  `affiliation` e i `.bib` (`../INPUTS/...`).
- `agents/paper/note-di-lettura.md`: lettura della bozza, correzioni, definizione di "speculativo" ed esperimenti
  del 2026-12-14 (copia di `claude/PELCR-safe-operators-bozza.md` del progetto claude.ai, che può essere più nuovo).
- Risultati: `OUTPUT/addrev-nocap-2026-12-14/`, `OUTPUT/safe-rules-2026-12-14/` (con la patch sperimentale,
  `PELCR_SAFE=1|2|3|4`), confronto con BOHM e HVM in `agents/hvm/README.md`.
- Fonti esterne, da chiedere a Marco (non vanno nel repo): A. Asperti, J. Chroboczek, "Safe Operators: Brackets
  Closed Forever", AAECC 8(6):437–468, 1997, doi:10.1007/s002000050083 (Def. 13, Teoremi 25–27, pag. 466);
  A. Asperti, S. Guerrini, "The Optimal Implementation of Functional Programming Languages", CUP 1998, cap. 9
  (Def. 9.3.1, Fig. 9.16, Oss. 9.3.3, §9.4, Teorema 9.4.2).
- Per la parte sulla macchina: `h/weight.h` (lettere {x, m}), `symbolic.c` (`product1`, `WeightConcat`),
  `combustion.c` (`NodeCombustion`, ottimizzazione dell'uno), `rev.c` (ADDREV), `agents/ND-PELCR.md`.

**Primo passo: domande e indice per Marco, prima di scrivere**
1. Destinazione e formato (rivista, workshop o arXiv; classe LaTeX; lunghezza). Lingua: inglese come la bozza?
2. Autori e affiliazioni.
3. Contributo centrale: le regole statiche corrette su DVR con dimostrazione, la versione speculativa
   (aggregazione con memoria delle fusioni e scioglimento, soglie B e T), o entrambe.
4. Parte sperimentale: includere i test su PELCR del 2026-12-14, anche quelli negativi? Rifarli su godel o sul Mac?
5. Quanto spazio dare a EOTADD e ADDREV come contrazione dei cammini.

Poi un indice (una riga per sezione: cosa definisce, dimostra o misura) da far approvare. Niente stesura prima.

**Correzioni da fare in ogni caso** (dettagli in `note-di-lettura.md`, "Punti da verificare")
- SR3: condizione h' = h−1 invece di h = h' (così coincide con la regola (3) di Asperti–Chroboczek e il risultato
  è il bracket di peso 2 del libro). SR4, con un croissant sotto, non ha corrispondente nelle fonti: toglierla,
  restringerla o dimostrarla con un argomento in più.
- Proposizione sulle SR: con α0 = !^(n+d) w(i,k) sopra α1 = !^n w(j,h), cammino e arco composto coincidono per ogni
  contro-arco fuori dal livello di α1 solo se 0 ≤ d ≤ h−1. La dimostrazione deve trattare anche il livello di α0.
- Completare il teorema "tag safe ⇒ safe" (riga 931), seguendo il Teorema 9.4.2 del libro; dimostrare o togliere
  lemma e proposizione sulla trasparenza (righe 943–949).
- Regola (ii) del tag in DVR (duplicazione da un λ o da un'applicazione): è il gap che la bozza segnala. I test
  dicono che "compone con un contro-arco che comincia con p o q" non funziona. Se non si trova la traduzione,
  dichiararla problema aperto.
- Refusi e segnaposti: righe 816, 835, 836 (formule), 641–646 (γ e β per lo stesso arco, "FIGURE-amalgamation"),
  165 ("BLA BLA"), 482 ("α if full"), 699–701 (splitness dell'esempio non verificata).
- Figure: ridisegnarle in TikZ, o lasciare un segnaposto esplicito che dice cosa mostrano.
- Bibliografia: nuovo `refs.bib` con le voci citate (Lev78, Lamping90, DanosRegnier93, DPR97, AspertiChr97,
  Petrich84, Girard95, GuerriniTCS99) più Asperti–Guerrini 1998 e PELCR (Pedicini–Quaglia), ogni voce verificata
  su DBLP o sull'editore, senza dati inventati.

**Fatti che il paper non deve contraddire** (numeri solo dai file sopra, con file e data)
- 2026-12-18: questi fatti sono del 14 dicembre. Le misure più recenti stanno in Safe-PELCR (`agents/fusioni.md`,
  `agents/combustioni.md`) e le precisano: il conteggio delle annichilazioni del 14 non separa le discendenze ed
  è superato dalla misura delle discendenze; su 2 2 2 2 I I il limite di ADDREV conta molto (1.661 composizioni
  con le fusioni e limite 32768, contro 52.857 con limite 8).
- In PELCR, senza contrazione dei cammini, ogni peso residuo ha al più una lettera w: le regole safe agiscono solo
  su cammini contratti (oggi solo ADDREV).
- Senza tag le regole danno risultati sbagliati (dd2 su succ/0 dà 2 invece di 256), anche applicate solo dove
  ADDREV fa incontrare i pesi; con il tag tradotto nei due modi provati i risultati sono giusti, ma nessuna regola
  scatta.
- Nei punti d'incontro di ADDREV la lettera di sotto di ogni sequenza cancellabile viene sempre annichilata più
  avanti dal suo duale: non è "chiusa per sempre".
- L'aggregazione senza perdita non riduce le composizioni (ADDREV senza limite: dd4 −0,7 %).
- PELCR non è competitivo con BOHM su dd-n I I: su dd3 I I BOHM fa 1.523 interazioni, PELCR supera 5 GB.

**Regole di lavoro**
- Lavorare in `agents/paper/` (`paper.tex`, `refs.bib`, `figures/`); compilare con `latexmk -pdf`; non toccare
  i sorgenti di PELCR; niente commit né push senza richiesta.
- Ogni enunciato nuovo con dimostrazione, oppure marcato come congettura. Tenere la notazione della bozza (L*,
  dvr, !, w_{i,e}, lift, mux) e la sua struttura dove regge.
- Aggiornare questa voce e la MEMORY a ogni passo (stato, risposte di Marco, decisioni).

**Consegna**
- [ ] Risposte di Marco alle domande e indice approvato
- [ ] `agents/paper/paper.tex` con `refs.bib` e figure, compilato senza errori, con il PDF
- [ ] Elenco delle correzioni fatte rispetto alla bozza e dei punti lasciati aperti

### Frontend e backend

Stato: fase 1 il 2026-11-27 (`frontend-backend` 8ed1dbb; con ADDREV in `addrev-frontend`); verifica con
read-back il 2026-12-09 (`claude/PELCR-frontend-backend.md`, `claude/PELCR-verifica-backend-2026-12-09.md`).

- [x] `make serve NP=… PORT=…`, `make run|nf FILE=… BACKEND=host:porta`; fine del termine come invariante
      (debiti dei lati dei nodi freddi del frontend), non come quiescenza globale
- [x] Verifica: 88 termini con backend di 1–4 rank; con ADDREV 582 termini a 2 e 4 rank, dd2 = 256, dd3 con la
      stessa osservazione (328 cammini)
- [x] Grafo freddo fuori dalla memoria: `PELCR_COLD_SINK=count|<dir>` (0882246, 2026-12-06)
- [ ] Garbage: il backend continua a calcolare il garbage di un termine (kdd); va risolto prima di tenere il
      backend sempre acceso
- [ ] Più canali insieme (pulizia, statistiche e chiavi del costruttore per canale)
- [ ] Costanti e funzioni esterne (compongono sui nodi freddi)
- [ ] Formato dei messaggi portabile e frontend remoto; connessioni dirette dai rank per i risultati grandi
- [ ] Frontend SINK con scarto locale nei rank del backend (oggi gli archi freddi viaggiano fino al frontend anche
      con `PELCR_COLD_SINK=count`). Disegno in `claude/PELCR-frontend-backend.md`; prima va dimostrato che i debiti
      di EOT raggruppati per rank non anticipino la fine del termine
- [ ] Frontend con la sintassi di Lean (proposta nello stesso documento): prima solo la sintassi (`fun x => t`,
      applicazione per giustapposizione, `def`, `#reduce`, `choice t u` per `[t + u]`), poi un metaprogramma Lean
      che esporta le `Expr` senza tipi. Tocca i sorgenti: serve il consenso di Marco

### Dati distribuiti (serve al confronto completo con BOHM)

Stato: disegno del 2026-12-12, nessun codice (`claude/PELCR-dati-distribuiti.md`). Decisioni di Marco:
frammento a un argomento verificato in anticipo; ogni dato ha un rank ospite fisso, nome (ospite, indice);
f(x) si calcola sull'ospite di x; all'incontro gli archi si riallocano sull'ospite (meccanismo tipo ADDREV);
garbage con messaggi di decremento all'ospite; libreria delle funzioni linkata su ogni rank.

- [ ] Controllo del frammento al parsing (`BuildF2Arg`, `BuildXF2Arg`)
- [ ] Tabella delle funzioni comune a tutti i rank
- [ ] Nome globale del dato nella lettera X (oggi 18 bit di indice)
- [ ] Riallocazione all'incontro funzione–dato, compreso il caso dei nodi freddi
- [ ] Misura proposta: incontri KONST–FUNC remoti a 1, 2, 4 rank

### Prestazioni e parallelismo

- [ ] Dopo la separazione dei contatori, confrontare `PELCR_REV_CAP` e `NP` usando sia i tempi sia il lavoro per
      categoria; il solo `edge_compositions` non distingue l'effetto dell'aggregazione da quello della schedulazione
      distribuita.
- [ ] Curva di speedup della versione attuale su godel:
      `PELCR_REV=1 PELCR_COLD_SINK=count make bench TESTFILE=dd5.plcr NPS="1 2 4 8 16 32 64" OUTDIR=OUTPUT/bench-rev1`
      e lo stesso con `PELCR_REV=0` e `OUTDIR=OUTPUT/bench-rev0`
- [ ] Buffer di `MPI_Bsend` a dimensione fissa: `MPI_ERR_BUFFER` a 2 e 4 rank su dd5
- [ ] Blocchi aggregati da circa 4 KB, così i messaggi stanno sotto il limite eager standard (oggi su iulia
      servono i flag vader, vedi MEMORY)
- [ ] `FREE_HOT_BOOKTABLE_ENTRIES` = 1 validato a scala; allocatore a blocchi per nodi, archi e voci
- [ ] Passando da 1 a più rank ogni rank compone circa 5–7 volte più lentamente (messaggi remoti)

### Confronti con altre implementazioni

Stato: HVM4, HVM2/Bend e BOHM 1.1 confrontati il 2026-12-12 (`agents/hvm/README.md`).

- [x] HVM (Lamping senza oracolo) sbaglia o va in crash sulla famiglia dd; sul frammento "ammissibile" è
      corretto e molto più veloce di PELCR
- [x] BOHM 1.1: stesse famiglie; su dd-n I I molto più efficiente (safe operators)
- [ ] Confronto completo con BOHM: serve l'aritmetica distribuita (sopra)
- [ ] Idea: evitare il bookkeeping sui sottotermini tipabili in EAL (Baillot–Coppola–Dal Lago)

### NDPELCR: choice non deterministica secondo l'articolo ND-PELCR

Stato: avviato il 2026-10-30, branch `non-deterministico`; dettagli in `agents/ND-PELCR.md`.

- [x] Commit dei file non versionati (`9fed48c`) e branch `non-deterministico`
- [x] Algebra dinamica Λ*_nd = Λ*⊗Λ* in `symbolic.c` (coppie `u1|u0`, generatori di choice `c(h,1)`)
- [x] Parser: `[t + u]` (`parser.y`), costruttore `BuildChoice`, codici nuovi per le copie dei `#def`
- [x] Read-back: dump JSON nativo (`-readback`), pesi di Λ*_nd e variabili libere nell'adattatore Python
- [x] Verifiche: regressione deterministica, 48 termini fissi + 400 casuali (read-back = nf, Obs = EX),
      run interrotte di (δ)[I⊕δ], run parallele, confronto con il prototipo Wolfram (Mathics)
- [x] Read-back con più rank: attraverso un backend, o con `PELCR_COLD_SINK=<dir>` e
      `agents/readback/pelcr_cold_to_json.py` (2026-12-06)
- [ ] Decoder del read-back in C (ora in Python, codice dell'articolo)
- [ ] Simboli esterni `X(...)` con le choice

### Grafo di esecuzione di (δ)(δ)2 come sfondo del sito web

Stato: avviato il 2026-10-29; immagini pronte, manca la scelta.

- [x] Individuare l'esempio: `pelcrexamples/dd2.plcr`
- [x] Compilare PELCR (cloud, `Makefile.linux`) ed eseguire `dd2.plcr`: termina senza errori (2026-10-29)
- [x] Verificare la forma normale con il read-back della VM Python di ND-PELCR: numerale di Church 256 (2026-10-29)
- [x] Read-back dell'output della run C: adattatore in `agents/readback/` (gdb -> JSON -> decoder di ND-PELCR); dd2 dà 256 (2026-10-29)
- [x] Decidere cosa rappresentare: grafo di dd2 a metà esecuzione (245 di 482 composizioni) (2026-10-29)
- [x] Emettere il GML senza modificare i sorgenti: `#write "<prefisso>" ; #trace ;` (snapshot a ogni one-optimization)
- [x] GML in `GML/`: `dd2_mid_245of482` (.gml, .clean.gml, .graphml per yEd) e `dd3_early_380` (112 nodi, 130 archi)
- [x] SVG/PNG per lo sfondo: `agents/gml/gml_to_background.py` (layout neato, varianti chiaro/scuro/pelcr, pesi come etichette)
- [x] Immagini in `OUTPUT/website/` (SVG + PNG 2560x1440 trasparenti, `anteprima.png`) (2026-10-29)
- [ ] Scelta della variante e inserimento nel sito (Marco)

## Difetti noti

- Terzo termine di `longid` (`rec` con `if`) a più rank: si blocca.
- `kdd` con `-fires` va in segfault a -O0 (non a -O2); su un processo kdd non termina (garbage dell'argomento
  divergente cancellato).
- La riga `Result:` a più rank è inaffidabile; con funzioni esterne stampa l'ultima costante creata, anche a un
  rank: d3triple_f dà 28 con PELCR_REV=0 e 1027 con PELCR_REV=1 (la tripla è (28, 527, 1027)).
- Backend condiviso: il garbage di un termine con cancellazione continua dopo la fine del termine ed entra nei
  contatori dei termini successivi (famiglie, `hot nodes left`): ki 3 o 4 famiglie, dd2 dopo k2i 15.
- Un file con più termini su un processo: dopo il primo termine 0 composizioni (attraverso un backend sono giusti).
- `print.c`, `write_buffer`: avanza con `% MAXPENDING` invece che con `% capacity` (vedi MEMORY).

## Completato

- 2026-12-19: 5a1a54f, `addrev-order.patch` (5 file) verificata nel cloud;
  driver dei test in tre classi `scripts/test_classes.sh`; esempio `pelcrexamples/dd2succ.plcr`.
- 2026-12-12: confronti con HVM4, HVM2/Bend e BOHM 1.1 (`agents/hvm/`); disegno dei dati distribuiti.
- 2026-12-09/10: verifica di backend + frontend con read-back; tempi contro 8dec19d; speedup nel cloud.
- 2026-12-07: dd6 completo per la prima volta, su iulia: 128 rank, ADDREV, `PELCR_COLD_SINK=count`, 5529,5 s,
  23,9·10⁹ composizioni, 226 riduzioni di famiglia, memoria circa 2 TB.
- 2026-12-06: 1e7b1ef (`MPI_Improbe` + `MPI_Mrecv`: si riceve il messaggio sondato); 0882246 sink del grafo freddo.
- 2026-11-27: frontend e backend fase 1 (2978254, 712ac7c, 9fe4f7f, 8ed1dbb); `-O2` nei Makefile (1812961);
  funzioni predefinite con arità e tipo nei messaggi (20d88bc); hash della `BookTable` (fc6dcbf).
- 2026-11-26: ADDREV committato (083b586); dd5 con ADDREV completo sul Mac; `make bench` su godel fino a 128 rank.
- 2026-11-25: restrizione dell'ottimizzazione dell'uno (cac504d), EOTADD (329904f), tabella delle costanti che cresce (9ecfd6a).
- 2026-11-17: messaggi lunghi quanto il loro peso (9bfd08a).
- 2026-11-15: pesi come parole di lettere intere (8dec19d), nodi freddi come invariante del passo (5e3df53),
  passata finale lineare (9deb270), `-fires` con più rank (37ce0a8).
- 2026-11-14: `BDump` corretto (d4ab2e1); pulizia del codice (044034e, 1301e27, 6f31423, 8063794).
- 2026-10-30: NDPELCR (algebra Λ*_nd, parser `[t + u]`, read-back con choice) sul branch `non-deterministico`.
- 2026-10-29: creata la cartella `agents/` con `README.md`, `MEMORY.md`, `ROADMAP.md`.
- 2026-10-29: adattatore read-back per le run C in `agents/readback/`, verificato su 167 termini (17 fissi + 150 casuali).
