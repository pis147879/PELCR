# Memoria di progetto: PELCR

_Ultimo aggiornamento: 2027-01-01_

## Stato al 2026-12-14 (leggere per primo)

I resoconti completi sono nei documenti del progetto claude.ai "PELCR": `claude/ND-PELCR.md` (copia di
`agents/ND-PELCR.md`), `claude/PELCR-prestazioni.md` (prestazioni, memoria, pulizia, stato per data),
`claude/PELCR-frontend-backend.md`, `claude/PELCR-verifica-backend-2026-12-09.md`, `claude/PELCR-dd6-iulia.md`,
`claude/PELCR-vs-HVM.md` (= `agents/hvm/README.md`), `claude/PELCR-dati-distribuiti.md`. Stato e passi aperti in
`ROADMAP.md`.

### Branch (locale = origin, salvo dove detto)

- `safe-fresh` (2026-12-31, da `addrev-frontend` 0548608): safe con generatori fresh e trasporto pigro
  (sezione "Ramo `safe-fresh`" più sotto, `agents/safe-fresh.md`).
- `addrev-frontend` 9141443 (2026-12-20, poi il commit del visore): branch di lavoro (frontend/backend, ADDREV,
  1e7b1ef, sink del grafo freddo, addrev-order, place, orientamento dei nodi nuovi con `PELCR_MIRROR=3` di default). Il branch locale non aveva l'upstream: impostato con `git push -u origin addrev-frontend` (2026-12-19).
- `frontend-backend` 8ed1dbb (senza ADDREV); `non-deterministico` 1812961 (-O2, funzioni predefinite, hash della
  `BookTable`); `addrev` 083b586 (il merge 94737ed con `non-deterministico` c'è solo come `claude/addrev`);
  `booktable-hash` fc6dcbf; `pesi-aritmetici` 37ce0a8; `msgvar` 9bfd08a solo locale.
- I riferimenti `remotes/claude/*` vengono dai bundle del cloud (`Claude outputs/*.bundle`); non c'è un remote
  `claude` configurato. Dal cloud il push è rifiutato: si pusha dal Mac.
- 2026-12-14: `git status` mostra come cancellati molti CSV tracciati sotto `LOGS/` (non per mano degli agenti
  in questa sessione): da chiarire con Marco prima di qualunque commit. Il 2026-12-19 sono ancora 33 CSV, più
  `parser.output` modificato: nei commit aggiungere i file per nome.
- Worktree di questo repo: `../PELCR-addrev` (branch `addrev`, 083b586) e `../PELCR-hash` (`booktable-hash`,
  fc6dcbf), del 2026-11-26; i due commit sono già in `addrev-frontend`. Dalla VM risultano *prunable* solo perché
  i percorsi lì non esistono: mai `git worktree prune` dalla VM.

### Macchine

- Mac `sidechannel.local`: 512 GB, 16 core. godel: 2 × Xeon Gold 6338 (64 core fisici, 128 thread, 2 nodi NUMA),
  256 GB, Open MPI 4.1.6. iulia: 2 × EPYC 7713 (128 core fisici), circa 4 TB, Open MPI 4.1.4. Cloud: 2 core, 8 GB
  (dd5 e oltre non ci stanno).
- iulia, run lunghe a 128 rank: `MPIRUNFLAGS="--bind-to core --map-by core --mca btl_vader_eager_limit 65536
  --mca btl_vader_max_send_size 65536 --mca btl_vader_segment_size 268435456 --mca btl_vader_free_list_max 16384"`
  e `kernel.numa_balancing=0`; per gdb sui rank `sudo sysctl kernel.yama.ptrace_scope=0`.
- iulia, 2026-12-21 (`scripts/prova-catene.sh`): `MPIRUNFLAGS="--use-hwthread-cpus --map-by hwthread --bind-to hwthread
  --mca btl_vader_eager_limit 65536 --mca btl_vader_max_send_size 65536 --mca btl_vader_segment_size 536870912
  --mca btl_vader_free_list_max 65536"`; con le catene dd6 in 39,4 s a 64 rank (8,45 M composizioni al secondo),
  i 64 rank su 32 core di un socket (mappa per hwthread).
- godel e Mac oltre i core fisici perdono; a 2 e 4 rank il buffer fisso di `MPI_Bsend` dà `MPI_ERR_BUFFER` su dd5.

### Build ed esecuzione (aggiornamento)

- `-O2` in tutti i Makefile (1812961). Ogni run si lancia dal Makefile:
  `make bench TESTFILE=dd5.plcr NPS="1 2 4" OUTDIR=...`, `make serve NP=8 PORT=7070`,
  `make run|nf FILE=... BACKEND=host:porta`, `make test-nd BACKEND=...`.
- Variabili d'ambiente: `PELCR_REV=1` (ADDREV), `PELCR_REV_CAP` (default REVLETTERS = 8, `h/rev.h`),
  `PELCR_COLD_SINK=count|<dir>`, `PELCR_READBACK_JSON`, `PELCR_FINAL_GML`, `PELCR_DISABLE_STATS_LOGS`.
- MAXLETTERS = 64 (`h/weight.h`, `h/mydefs.h`), MSGLETTERS = 4 (`h/combustion.h`).
- Circa 0,4 s di ogni run sono l'avvio di MPI: sotto 0,5 s le differenze sono rumore.

### Meccanismi introdotti a novembre e dicembre

- 9bfd08a: messaggi lunghi quanto il loro peso. cac504d: niente ottimizzazione dell'uno da una sorgente calda
  verso un nodo freddo. 329904f EOTADD: l'EOT viaggia con l'ultimo arco verso un seminodo.
- 083b586 ADDREV (`rev.c`): un arco unario B (v → n) resta in n con peso 1 e (B, ADDREV) va a v, dove ogni arco A
  dell'altro lato, presente o futuro, diventa BA. Validato a un rank; il crash a più rank in `RevArrive` è corretto
  da `addrev-order.patch` (2026-12-19, sotto).
- Frontend/backend (`channel.c`): il rank 0 del backend fa da gateway TCP; il frontend tiene i nodi freddi; la
  fine di un termine è un invariante dei debiti dei lati, non una quiescenza globale.
- 1e7b1ef: `FunReceiveMessages` riceve il messaggio sondato (`MPI_Improbe` + `MPI_Mrecv`).
- 0882246 `coldsink.c`: gli archi verso nodi freddi contati e scartati, o scritti in file per il read-back.
- Frontend sink (2026-12-24, `channel.c`, `h/channel.h`): `PELCR_FRONTEND_SINK=count` nell'ambiente del frontend
  (nel backend è ignorata, la chiede ogni frontend). Canali che affondano: rank da size + CH_SLOTS + 1 a size +
  2 CH_SLOTS (`ChannelSinks`); blocchi `CH_SINK` 6 e `CH_DEBTS` 7, tag MPI `CHANNEL_DEBTS_TAG` 21; i debiti di un
  messaggio stanno solo in `message_debts` (usata dal frontend e dai rank). I contatori del backend sono 20
  (`SERVE_COUNTERS`, indici 8-19 per il sink). Il frontend con il sink fa anche `cold_sink=count` e somma i
  conteggi dei rank in `ColdSinkAdd`. Prova: `scripts/prova-fsink.sh` (variabili FILES, NPS, REVS, MODES,
  TERM_NPS, REPEAT, RB_FILES); un backend fermato non deve lasciare rank vivi (lo script lo controlla).
  Dal 2026-12-27 i contatori del backend sono 26: 20-23 ADDREV del termine (inviati, inoltrati, mancati, troppo
  lunghi, `RevTermCounters` in `rev.c`), 24-25 EOT soli e con un arco; il frontend li stampa in `ADDREV of the term`.
- 20d88bc: corretto il difetto di `funNarg`/`funType` non inizializzati (funzioni predefinite).

### Decisione: contatori separati delle composizioni (2026-12-19)

Il contatore globale `edge_compositions` non basta per interpretare l'effetto di ADDREV: una catena più o meno
aggregata può cambiare sia le concatenazioni dei pesi sia l'ordine della riduzione distribuita. La separazione è ora
implementata: `edge_compositions` resta il conteggio ordinario storico, `addrev_compositions` conta le
concatenazioni/applicazioni ADDREV e `one_optimizations` era già presente. I contatori sono azzerati per termine,
scritti nei log/stats, inclusi nel read-back e restituiti dal backend persistente; `scripts/test_classes.sh` li salva
nel CSV e nel riepilogo. Questa modifica non introduce safe-operator: misura soltanto il codice ADDREV esistente.

### Correzione: significato dei contatori local/backend (2026-12-27)

- `NodeCombustion` (`combustion.c`) incrementa `edge_compositions` prima di ogni chiamata a `product()`:
  conta i tentativi di composizione ordinaria, inclusi quelli falliti e quelli risolti con l'ottimizzazione
  dell'uno. `failed_compositions` e `one_optimizations` descrivono esiti di quei tentativi, non lavoro
  aggiuntivo da sommare al conteggio ordinario; `addrev_compositions` conta separatamente le applicazioni ADDREV.
- Nel local `make bench` somma le statistiche dei rank; nel backend `serve_counters` legge lo stesso
  `edge_compositions` in `c[0]` e `serve_term_end` somma i valori dei rank (`channel.c`). La precedente
  spiegazione secondo cui i due contatori misurerebbero operazioni diverse o un sottoinsieme filtrato dal
  sink non e' supportata dal codice: il significato del contatore e' lo stesso.
- Il sink scarta messaggi verso il grafo freddo e ne aggrega i debiti; non elimina composizioni da eseguire
  sul grafo freddo. Il numero di archi scartati non e' un numero di composizioni risparmiate. Un effetto
  indiretto sull'ordine di lavoro e' un'ipotesi da misurare, non una spiegazione gia' dimostrata.
- Stesso significato non garantisce identici confini di misura: verificare raccolta/reset per termine,
  lavoro residuo, completezza della terminazione e tempi prima di attribuire i divari ad ADDREV o MPI.

### 2026-12-19: frontend Lean, strada 1 (solo la sintassi)

- Marco ha scelto la strada 1 di `claude/PELCR-frontend-backend.md`. File nuovi `lean.fl`, `lean.y`, `h/lean.h`,
  `pelcrexamples/lean/` (README con il frammento); modifiche piccole a `les.fl`, `parser.y`, `Makefile`,
  `agents/readback/pelcr_c_readback.py` (`--lean`), `.gitignore`. Non committato.
- Aggancio: `#open "x.lean"` in `les.fl` chiama `LeanOpen` e dà il token `LEANFILE`; finché il file Lean è aperto,
  ogni chiamata di `yylex` dà `LEANFILE` (codice all'inizio delle regole). `line: LEANFILE` in `parser.y` chiama
  `LeanParse`, che legge fino al prossimo `#reduce`/`#eval` e restituisce `kindex` come una riga `t ;`; alla fine
  del file (o a `#exit`) restituisce `LEAN_EOF` e il parser di PELCR continua con il suo input, che deve avere
  `#quit` dopo l'`#open` (`make run` lo aggiunge per i `.lean`). `main.c` e `channel.c` non cambiano.
- Prefisso `lean`: `#define yyparse leanparse` (e `yylex`, `yyerror`, `yylval`, `yychar`, `yynerrs`, `yydebug`)
  nel prologo di `lean.y`, non `bison -p` (il primo `make` sul Mac, 2026-12-19, è fallito con un `lean.tab.c`
  fatto da un `bison lean.y` senza `-p` né `-d`, più nuovo di `lean.y`); `%option prefix="lean"` nel lexer.
  `LeanParse` (maiuscole) è la funzione chiamata da `parser.y`, `leanparse` il parser di Bison. Il Makefile
  rifà `lean.tab.c` anche quando manca `lean.tab.h`. Lean non ha terminatori: il lexer dà `L_END` prima di ogni parola chiave di comando e alla fine
  del file, così il parser si ferma a un `#reduce` senza leggere il comando dopo. Layout solo per `let`: una riga
  che comincia alla colonna del `let` (o a sinistra) dà `L_LETSEP`. I tipi li salta il lexer (dopo `:` fino a
  `:=`, `=>` o alla parentesi che chiude); i comandi fuori dal frammento (`import`, `axiom`, `theorem`, ...) fino
  alla prossima riga a colonna 0. `%expect 2`: una `fun` come ultimo argomento si estende a destra.
- Stessi costruttori nello stesso ordine di `parser.y`, quindi stesso grafo iniziale. Differenza voluta: un nome
  legato da `fun`/`let`/parametro vince su un `def` omonimo (in `.plcr` vince il `#def`). `choice` è predefinita se
  non legata né definita; `choice t` e `choice` sono eta-espanse con nomi `_leanN`.
- Verifiche nel cloud (Bison 3.8.2, flex 2.6.4): `make test-lean` 19/19 a un rank (forma normale e statistiche);
  attraverso il backend 17/17 a NP 1, 2, 4 con PELCR_REV 0 e 1; un file con tre `#reduce` dà i tre termini
  attraverso il backend (a un processo vale il difetto noto: 0 composizioni dopo il primo termine); 16 esempi
  `.plcr` con le stesse statistiche di prima; `make test-nd` 68/68. Errori con riga e motivo (numerali, `if`, ...).

### 2026-12-19: addrev-order.patch e test in tre classi

- La patch viene da Safe-PELCR (`code/speculative/addrev-order.patch`); committata in 5a1a54f,
  con in più lo stesso intervento in `ThreadInteraction` (`distribution.c`, variante WITHTHREAD, che compila con e
  senza). Causa: con B a peso 1 l'ottimizzazione dell'uno poteva spostare B su un altro rank, e i residui e l'EOT
  di B sorpassavano il messaggio ADDREV (segfault in `RevArrive`, o dd4 con 74 famiglie). Rimedio: campo
  `revkeep` in `struct edge`, messo da `RevFilterAdd` (ora restituisce int) e da `RevArrive` quando inoltra;
  `NodeCombustion` non sposta un arco con `revkeep`.
- Verifiche nel cloud (`OUTPUT/addrev-order-2026-12-19/risultati.txt`): a un rank stessi risultati e famiglie
  (composizioni ±12 sui termini puri; con costanti meno: dcm2005 95.298 → 91.267). Stress dd2succ, 30 run per NP a
  4 e 8 rank con PELCR_REV=1: 0882246 9 crash su 60, la patch 0. dd4 a 2, 4, 8 rank, 10 run: 72 famiglie
  sempre, nessuna differenza misurabile nelle composizioni.
- A un rank PELCR_REV=1 su dd4 fa 934.344 composizioni, a 2–8 rank circa 300.000–370.000 (anche in 0882246).
- `scripts/test_classes.sh`: classi A, B, C (`claude/PELCR-frontend-backend.md`), `compare` fra due cartelle.
  Fatti emersi: il backend (`make serve`) non termina mai, lo script lo ferma; `hot nodes left` e le famiglie
  riportate dal backend contano anche il garbage dei termini precedenti; `brute_force` e `pkzipBrute` vogliono
  `make crypto`; `scan.plcr` ha simboli esterni `X(...)` e il decoder non lo legge; 121triple_f ora gira in
  meno di un secondo (114 s nella batteria di giugno).
- Decoder del read-back nel cloud: `git archive 0f17c0f2 code/ND-VM-PELCR/python
  agents/audits/archive/2026-10-25-review-3.3/review-3.3` del repo `~/marco.live/TEX/2026/ND-PELCRVM2/ND-PELCRVM.github`
  (copia in `OUTPUT/cloud-transfer/ndpelcr-0f17c0f2.tar.gz`), poi `NDPELCR_PYTHON=.../code/ND-VM-PELCR/python`.
- iulia non si raggiunge dalle sessioni di Claude: Remote Control è spento per l'organizzazione e la VM del Mac
  non raggiunge gli host interni. I test su iulia li lancia Marco (ROADMAP, "Test in tre classi").

### 2026-12-19: perché non si vede speedup

- Bisezione nel cloud (dd4, 1 e 2 rank, 2fdae2f → 5a1a54f): a 2 rank dd4 è sempre stato più lento che a 1;
  l'hash della BookTable aveva migliorato i 2 rank, poi nessun cambiamento oltre il rumore.
- `make bench` ha tempi a passi di circa 1 s (il ciclo di attesa fa `sleep 1`): su dd4 non serve.
- perf a 2 rank, dd4 senza ADDREV: 13,4 s di CPU contro 2,5 s a 1 rank per lo stesso lavoro; per rank 3,2 s in
  Open MPI (vader, `opal_progress`), 2,5 s nel codice di PELCR (`table_iget` della BookTable, AddEdge e
  NodeCombustion con cache miss). Ciclo principale: 1 rank 990 azioni per iterazione; 2 rank 420–480 azioni per
  iterazione con lavoro, il 97 % delle iterazioni vuote ma brevi; ogni azione costa circa il doppio.
- p333rs (catena di succ) è sequenziale: a 2 rank 3,4 azioni per iterazione e i rank si aspettano.
- In Safe-PELCR (`ranks.sh`) dd3 I I ha un budget per rank: confrontare le composizioni al secondo, non i tempi.
  La misura di iulia del 16 dicembre (fusioni più lente a 2 e 4 rank) è prima della rifusione all'arrivo.
- Aggregazione (2026-12-19): azioni per messaggio MPI su dd4 31 a 2 rank, 8,3 a 4, 5,1 a 8, 3,1 a 16 (timeout di
  60 azioni locali per destinazione, buffer svuotati a ogni fine batch, controllo O(p) per azione). Prova in
  `scripts/patches/aggregazione.patch` + `scripts/aggregazione.sh` (build in una cartella temporanea, il repo
  non cambia); con attesa a fine batch e timeout per (p−1) i messaggi per composizione calano di 3–4 volte.
  Su iulia (dd5, ADDREV, 64/128 rank, 5–12 s per run): 1,2 messaggi MPI per composizione, 1,7 azioni per
  messaggio; le varianti calano i messaggi al massimo di 1,6 volte (i rank restano senza lavoro e svuotano i
  buffer); con ADDREV ritardare i messaggi cambia il lavoro (a 128 rank fino a 2 volte le composizioni).
  Su iulia il clone `~/PELCR` è sul branch `cianf` con modifiche locali non nostre: per `addrev-frontend` si
  usa il clone `~/PELCR-anthropic/PELCR-addrev`.
- Posizione dei nodi (2026-12-19): i due archi del nodo creato da una combustione vanno comunque ai rank delle
  sorgenti dei due archi composti; il rank del nodo decide dove vanno dopo i residui che puntano a lui. Località
  pura = un solo rank al lavoro; la variante `PELCR_PLACE=5` (rank di una sorgente con travaso verso rank molto
  più scarichi) dimezza le azioni remote nel cloud.
- iulia, dd5 senza ADDREV (2026-12-19 sera): default 204,9 / 187,2 / 84,7 s a 32 / 64 / 128 rank, `tickp`
  147,3 / 126,2 / 71,3 s, stesse composizioni e famiglie. Da 32 a 64 rank il tempo quasi non scende: con
  `--map-by core` stanno sullo stesso socket (ipotesi poi smentita: con `place` il tempo si dimezza a ogni
  raddoppio da 32 a 128 rank, quindi il limite era il traffico).
- iulia, dd5 senza ADDREV con `PELCR_PLACE=5` (2026-12-19 sera): 158,8 / 75,2 / 37,8 s a 32 / 64 / 128 rank,
  2,2–2,5 volte meno di oggi a 64 e 128 rank; azioni remote per composizione circa 1,0 invece di 1,8.
- dd6 a 128 rank con `place` (2026-12-19, 22:02): 3528,9 s, 25.533.674.790 composizioni, 7,24 M/s, 226 famiglie,
  picco di bench 2254 GB; il 7 dicembre 5529,5 s, 23,9·10⁹ composizioni, 4,33 M/s. Azioni remote per
  composizione 1,09, messaggi MPI per composizione 1,05.
- 256 rank su iulia: con `--bind-to core --map-by core` mpirun non parte (128 core fisici); servono
  `--use-hwthread-cpus --map-by hwthread --bind-to hwthread`. dd5 senza ADDREV con `place`: 33,0 s a 256 thread
  contro 37,8 s a 128 core (13 % meno), bilanciamento 1,38 contro 1,10.
- dd6 a 256 thread con `place` (2026-12-19, 23:27): 2142,9 s, 25.002.418.099 composizioni, 11,67 M/s, 226
  famiglie; 1,65 volte meglio di 128 core. A 256 rank le righe "SEND TO" del riassunto escono mescolate
  (msg/comp 13,4 impossibile): i conteggi dei messaggi a 256 rank non sono affidabili.
- dd6 a 256 thread con `place` e `btl_vader_free_list_max 32768` (2026-12-20, 00:08): 1601,7 s, 23.973.972.939
  composizioni, 14,97 M/s, 226 famiglie, msg/comp 0,78 (plausibile). Flag di iulia per 256 rank:
  `--use-hwthread-cpus --map-by hwthread --bind-to hwthread`, vader come per 128 con free_list_max 32768.
  Ma su dd5 senza ADDREV a 256 thread la lista non conta (16384 / 32768 / 65536: 31,4 / 33,3 / 31,7 s, segmento
  512 MB): il guadagno di dd6 fra 23:27 e 00:08 può essere variabilità di ADDREV; serve una seconda run.
- dd6 a 256 thread, lista 65536, segmento 512 MB (2026-12-20 05:28): 755,3 s ma con 11.995.149.791 composizioni,
  metà delle altre run, stesse 226 famiglie, 15,88 M/s. Con ADDREV il lavoro su molti rank ha due valori in
  rapporto 2 (anche dd5: circa 45 M o 89–97 M).
- 2026-12-20: `place` nei sorgenti (`LightProcess9` in `distribution.c`, scan dei timeout ogni 16 azioni in
  `combustion.c`); per tornare a prima: `PELCR_PLACE=0 PELCR_AGG_SCAN=1`. Nel working tree c'è anche il lavoro
  dell'altro agente (contatori ADDREV, frontend Lean con `lean.y`/`lean.fl`, `.gitignore` che ignora
  `/Makefile`): `combustion.c` contiene le due cose.
- Fusioni di Safe-PELCR e regole di ottimizzazione di BOHM (2026-12-19, build con stats.patch): dd2 I I
  BOHM 22 regole, PELCR 84–110 fusioni; 2 2 2 2 I I BOHM 47, PELCR 175–282; le fusioni non tolgono
  composizioni (938 contro 136 interazioni, 1.662 contro 260).
- Il cloud ha 2 core veri; `perf` si installa con `apt-get install linux-tools-generic`
  (`/usr/lib/linux-tools-*/perf`) e funziona.

### 2026-12-20: da che cosa dipende il lavoro con ADDREV
- Dall'orientamento dei nodi nuovi. In un fire l'arco verso la sorgente di XJ (l'ultimo arrivato) esce dal nodo
  nuovo a sinistra, quello verso la sorgente di XI a destra, e ADDREV contrae solo gli archi unari che escono a
  sinistra: quale residuo è contraibile dipende da quale arco è arrivato per ultimo. Il prodotto è simmetrico,
  quindi scambiare i lati non cambia la riduzione; senza ADDREV non cambia nemmeno il lavoro.
- A 1 rank l'ordine FIFO sceglie sempre l'orientamento cattivo; rovesciando ogni nodo nuovo caldo
  (`PELCR_MIRROR=1`, `scripts/patches/orientamento.patch`, non nei sorgenti): dd3 9213 → 5092, dd4 934.344 →
  284.056, dd5 252,7 M → 45,06 M (il pavimento visto su più rank). Il modo 3 (esce a sinistra l'arco verso la
  sorgente dell'arco a destra del nodo del fire, indipendente dall'ordine di arrivo) dà 4994, 291.554 e 45,24 M a
  1 rank e 44,96–44,97 M su dd5 a 2 rank; `MIRROR=1` a 2 rank peggiora (50,4–58,4 M).
- Il grafo finale ha un nucleo fisso (dd3: 161 lati con 3 archi, 5 con 2); cambia il numero di lati freddi con un
  solo arco (catene unarie non contratte): 822–2107. Non è la corsa con il bordo freddo: ritardare a 1 rank gli
  archi con sorgente fredda (`PELCR_COLD_LAST`, strumentazione) lascia 9213 composizioni e 2600 archi freddi.
- Conta la coerenza: orientare i primi 100–300 fire di dd3 in un modo e il resto nell'altro dà 16–19 k
  composizioni, quasi quanto senza ADDREV (20,9 k). Orientamento a caso a 1 rank (`MIRROR=2`, seme): due livelli.
- Correttezza con `MIRROR=1`: test-nd 68/68, forme normali uguali a REV=0, costanti ok, stress dd2succ 20/20.
- Dati, patch e strumentazione in `OUTPUT/addrev-livelli/`; `scripts/aggregazione.sh` ha le varianti `mirror<k>`,
  `oldmirror<k>`, `onepref<k>` e `canon` (applica la patch su una copia di HEAD).
- Sul Mac (3 serie): a 1 rank `mirror1` 24–27 s e 3,6 GB contro 145–161 s e 10,7 GB; a 8 rank `mirror3` sempre
  45 M; a 16 rank il raddoppio resta (89,3 / 44,9 / 89,6 M). Il livello alto ha il doppio esatto di archi
  freddi: è un evento binario diverso dall'orientamento.
- Seconda scelta che dipende dall'ordine: nell'ottimizzazione dell'uno con entrambi i residui uno si toglie XI
  (l'arco più vecchio). `PELCR_ONEPREF=1` (togliere XJ) a 1 rank porta dd4 da 934.344 a 281.488; `ONEPREF=2`
  toglie l'arco a destra del nodo del fire. `canon` = `MIRROR=3 ONEPREF=2`: entrambe le scelte indipendenti
  dall'ordine di arrivo; read-back verificato.
- Mac, 16 rank, 4 serie: mirror3 e canon 3 su 4 sul pavimento ciascuno; il raddoppio non dipende da queste
  scelte. Su dd2 e dd3 nel cloud non c'è raddoppio: nucleo del grafo finale fisso (dd2: 19 lati con due
  archi), variano solo i lati unari (dd2 17–27).
- iulia, dd6 a 256 thread con `mirror3` (2026-12-20 08:12, c5d454f): 832,1 s, 11,9995·10⁹ composizioni,
  226 famiglie: sul pavimento (place nella run migliore 755,3 s, 11,995·10⁹). Il modo 3 non abbassa il
  pavimento, cambia quanto spesso ci si arriva.
- Visore passo passo: dump per passo con `OUTPUT/addrev-livelli/visore/visore.patch` (`PELCR_STEPDUMP`,
  1 rank, lanciato con `make run`), formato in `LEGGIMI.md`. Visore fatto (2026-12-20): `dd2-visore.html`,
  generato da `build_viewer.py` nel modello `viewer.html`. Nei messaggi del dump `sto` è il valore di PELCR
  (IN = 1 caldo, OUT = 0 freddo); nei nodi il campo è 1 se freddo. dd2: prima differenza al passo 51, primo
  ADDREV al passo 148 in B e al 317 in A.
  Layout a strati (richiesta di Marco, 2026-12-20): archi dall'alto (assioma, sorgente) al basso (cut,
  bersaglio), nuova generazione verso l'alto, grafo freddo a sinistra con un colore suo.
  Poi su canvas (zoom che tiene fissa la dimensione dei nodi e degli spessori, come chiesto da Marco),
  dati per differenze, e dd3 modo 3 (`dd3-m3-visore.html`); la versione SVG resta in `viewer-svg.html`.
- 2026-12-20: il modo 3 è nei sorgenti come default (9141443): `PELCR_MIRROR=0` per l'orientamento di prima,
  1 e 2 restano esperimenti, `PELCR_ONEPREF` resta 0. Il visore è in `agents/visore/` (la patch del dump è
  rifatta su 9141443; la run A di dd2 va lanciata con `PELCR_MIRROR=0`).

- ADDREV da qualunque lato (`PELCR_REV_ANYSIDE=1`, `scripts/patches/addrev-lato.patch`, 2026-12-20): perché
  conta il lato. L'arco unario B (v -> n) è contraibile solo se esce da v a sinistra: il lato si fissa quando v
  nasce e passa a ogni arco spostato dall'ottimizzazione dell'uno (visore dd2: passi 92, 130, 148, 183). Al più
  un ADDREV per nodo, perché con due a v il prodotto avrebbe B_R* B_L al posto di B_L B_R* (con p e q: q* p = 0
  contro p q* diverso da 0). Con la scelta rimandata (n chiede, v risponde, n aspetta) il lavoro non dipende
  più dall'orientamento: a 1 rank dd4 277.096, dd5 44,92 M; forme normali verificate. Per la terminazione su
  più rank un messaggio rimesso in coda va scontato da InCounter (altrimenti la run non finisce).
- Raddoppio a 16 rank (2026-12-21): nel grafo finale nucleo identico e un anello in più su ogni catena unaria
  (archi da 25 lettere spezzati in 9 + 16). Viene dal limite di 8 lettere su B (`PELCR_REV_CAP`): con
  `MAXLETTERS=128` e cap16 il raddoppio non compare in 11 run (default 2 su 11) e il lavoro può scendere a
  36,2 M; con MAXLETTERS=64 cap16 si ferma a volte (weight too long). A 1 rank, cap 32 e 128 lettere: dd5
  36.208.752 composizioni, deterministico. I pesi lunghi sono !a w(6,4) (!3 w(6,4))^k (dd4): un solo unario
  ripetuto a livelli che crescono del suo scostamento; fonderli è la regola safe sugli unari.
- Le catene di unari entrano in appena l'1,4 % dei passi del prodotto (dd4): la lettera aggregata non vale per la
  velocità. Conta il limite su B: con `make MAXLETTERS=256` e `PELCR_REV_CAP=32` dd5 a 1 rank 36,2 M, dd4 su più
  rank 147–186 k (contro 277–344 k col limite 8); forme normali verificate.
- dd6 su iulia a 256 thread (2026-12-21), `make MAXLETTERS=512`: cap32 626,7 s (10,0·10⁹) e 828,7 s (12,0·10⁹);
  **cap64 230,4 s, 4,417·10⁹ composizioni, 1640 GB, 226 famiglie** (prima: 755,3 s, 12,0·10⁹, 3290 GB); cap128
  fermato dopo 3,9 s. Su dd5 a 16 rank (Mac, MAXLETTERS=256) cap32 15,9–19,9 M in 3,4 s contro 45 M in 5,6 s.
  cap64 in cinque run: 227–245 s, 4,1–5,0·10⁹, stabile. cap128 con MAXLETTERS=1024: 190,5 s, 2,08·10⁹, 1345 GB,
  ma 10,9 M composizioni/s contro 19: i pesi lunghi costano.
- Catene di unari come una lettera sola (nei sorgenti dal 2026-12-21, `PELCR_RUNS=0` le spegne; prima
  `scripts/patches/catene-unari.patch`): pesi di al più 4
  lettere, limite su B che non scatta più, prodotto verificato identico (limite misurato sulla parola intera);
  dd5 a 1 rank 36,03 M in 31 s, a 2 rank 9,52 M in 12 s nel cloud; forme normali verificate.
  iulia dd6 con le catene: 256 thread 88,2 s, 240,6 M composizioni, 47,7 GB; 64 rank 123,1 s, 144,9 M, 14,7 GB
  (226 famiglie). Prima: 190,5 s e 2,08·10⁹ (cap128), 755 s e 12·10⁹ (limite 8).
  Giro di test su iulia (2026-12-21 13:58): dd6 C-local 39,4 s a 64 rank (333 M), 40,8 s a 128 (253 M); a 1 rank
  dd6 con le catene non finisce in 4 ore (10,2·10⁹ composizioni): un rank solo fa molto più lavoro.
- Pesi scritti per intero: una catena si scrive come tutte le sue copie, e la stringa può superare MAXLENWEIGHT
  (dd5: 286 lettere, 2289 caratteri). Per i file del grafo (JSON del read-back, cold sink, GML, print.c) usare
  `WeightToStringBuf` / `WeightBuffer` (weight.c), non un `char ws[MAXLENWEIGHT]`: quello tronca senza errore.
  Nei log di debug il troncamento non fa danni.

### Principi di Marco (vincoli di disegno)

- Ogni proprietà, anche globale, è un invariante del passo elementare; niente passate globali (il garbage va
  seguito dinamicamente).
- Nel codice C restano struttura e logica originali; sorgenti il più possibile modulari.
- Per ora niente safe operators in PELCR: solo il lavoro sull'accumulo degli unari.
- Fra due rank i messaggi mantengono l'ordine di invio (serve anche agli EOT).

### Confronti con BOHM, HVM4 e HVM2/Bend: risultati e riproduzione (2026-12-12, completato il 2026-12-27)

Dove stanno le cose:
- `scripts/run_bohm.sh` (2026-12-27): rifà BOHM da zero, clone, checkout di 52d826a, build, run dei termini con le
  statistiche, un CSV per run (`OUTPUT/bohm/<host>-<data>/results.csv` e un log per termine); stampa ogni comando.
  `scripts/run_bohm.sh` lancia dd2..dd6 I I e 2 2 2 2 I I; `TERMS="dd3II; raw:(three three I I)"` per altri termini
  (sintassi di BOHM: applicazioni sempre tra parentesi, associative a sinistra; caricate delta, I, two..six).
  Variabili: `BOHM_DIR` (default `$HOME/opt/BOHM1.1`), `BOHM_REF`, `LIMIT`, `OUT`, `CC`.
- Il checkout di BOHM usato il 2026-12-12 era nel workspace cloud di Claude, `/tmp/bohm/src`: clone di
  https://github.com/asperti/BOHM1.1 al commit 52d826a, sorgenti invariati. Non è né sul Mac né su iulia.
- `agents/hvm/`: `README.md` con le tabelle; `t/` termini dd per HVM4 (`lib.hvm` incluso con `#include`) e `run.sh`
  (`run.sh T MAXRSS_MB file args`: tempo e RSS limitati); `bend/` termini per HVM2/Bend; `adm/` frammento
  ammissibile (`gen.py`, `plcr/`, `cmp.sh`, `cmp2.sh`, risultati in `cmp.txt` e `cmp2.txt`); `cap.sh` (limite di
  tempo e RSS di un albero di processi). Gli script contengono percorsi del cloud (`/home/claude/hvm/...`,
  `/home/claude/w/PELCR`, `/tmp/claude-0/...`) da adattare. Dal 2026-12-27 la cartella non è nel working tree del
  Mac: sta tra i file non tracciati dello stash `stash@{0}` ("preserve local work before aligning with iulia
  hold-test"); `git checkout 'stash@{0}^3' -- agents/hvm` la rimette.
- Resoconto anche nel progetto claude.ai, `claude/PELCR-vs-HVM.md`.

**BOHM 1.1** (Asperti, Chroboczek, Giovannetti, Laneve, Gruppioni, Naletto).
- Sorgente https://github.com/asperti/BOHM1.1, commit 52d826a (2017, l'ultimo). Quel commit allarga gli indici
  oltre `short` ("for huge computations short int is not enough for indexes"): dd6 I I ha max index 233.284.
- Build: `make CC=gcc CFLAGS="-O2 -w -fcommon" bohm`, con flex e bison (link `-ll -ly`); `-fcommon` serve da gcc 10
  in poi. Cloud: Ubuntu 24.04, gcc 13.3.
- Esecuzione in batch su stdin: `#info "yyyy";;` (accende le quattro statistiche), le definizioni, il termine,
  `#quit;;`. Esempio:
  `printf '#info "yyyy";;\ndef delta = \\x.(x x);;\ndef I = \\x.x;;\ndef two = \\f.\\x.(f (f x));;\n((delta (delta two)) I I);;\n#quit;;\n' | bohm`.
  Righe da leggere: `Total number of interactions`, `Total number of APP-LAMBDA redexes` (le famiglie),
  `FAN-Interactions`, `Optimization-Rules`, `Unsafe-Rules`, `Max index`, `Max. number of nodes seen`,
  `Reduction done in U:user S:system seconds`.
- BOHM riduce fino alla forma normale di testa debole: dd-n da solo costa 19 interazioni e stampa `#<function>`.
  Per forzare il lavoro si usa dd-n I I (con `I 7`, gli interi di BOHM, il costo è lo stesso e stampa 7). Le famiglie
  di dd-n I I sono quelle di PELCR sulla forma normale di dd-n (14, 34, 72, 134, 226) più n+2.
- Risultati, cloud 2026-12-12, rifatti identici il 2026-12-27 con `scripts/run_bohm.sh` (interazioni / famiglie /
  interazioni fan / regole di ottimizzazione / max index / nodi max / tempo di BOHM user+system / RSS):

| termine | BOHM | PELCR 2026-12-12 (0882246, -O2, 1 processo) | PELCR 2026-12-27 (1 processo) |
|---|---|---|---|
| dd2 I I | 136 / 18 / 73 / 22 / 4 / 103 / 0 s | `PELCR_REV=1` 933 composizioni, 18 famiglie | 873 default, 900 con hold |
| dd3 I I | 1.523 / 39 / 737 / 373 / 55 / 405 / 0 s | oltre 5 GB con REV 1 e 0 (dd3 da solo 13 k) | oltre 6 GB con e senza hold |
| dd4 I I | 26.310 / 78 / 12.455 / 6.888 / 770 / 6.993 / 0 s | oltre 5 GB | oltre 6 GB con e senza hold |
| dd5 I I | 525.301 / 141 / 250.281 / 137.439 / 12.503 / 150.079 / 0,04 s | — | — |
| dd6 I I | 11.664.428 / 234 / 5.599.157 / 3.032.518 / 233.284 / 3.499.275 / 0,9-1,2 s, 246 MB | — | — |
| 2 2 2 2 I I | 260 / 27 / 138 / 47 / 8 / 120 / 0 s | — | — |

- dd3 neg T true false (booleani di Church forzati con quelli primitivi): BOHM oltre 5,5 GB; con lo stack del reducer
  portato a 10 M voci (modifica locale ai sorgenti, non conservata) segfault. dd2 dà TRUE con 954 interazioni e 38
  famiglie. PELCR: dd2 neg T 2.296 composizioni, 36 famiglie; dd3 neg T non finisce in 100 s (180 MB).
- 2026-12-19, BOHM con un `stats.patch` (non conservato) contro le fusioni di Safe-PELCR: vedi sopra (dd2 I I 22 regole).
- PELCR sugli stessi termini, 2026-12-27: `pelcrexamples/dd2II.plcr`, `dd3II.plcr`, `dd4II.plcr`
  (`(((delta)(delta)two)I)I`), lanciati con
  `printf '#setdir "pelcrexamples" ; #open "dd3II.plcr"\n' | PELCR_REV=1 PELCR_HOLD=1 PELCR_COLD_SINK=count mpirun -np 1 build/combustion.linux -- -loop 10000000`
  sotto `ulimit -v 6000000` e `timeout 90`: dd3 I I e dd4 I I finiscono in `ALLOCATION FAILURE` in pochi secondi, con
  e senza hold. Hold riduce dd-n di 20-40 volte ma non tocca dd-n I I: il divario con BOHM resta nelle regole di
  ottimizzazione (safe operators), che tolgono nodi.

**HVM4** (HigherOrderCO, pre-launch).
- Sorgente https://github.com/HigherOrderCO/HVM4, commit 6defdfc (ancora HEAD il 2026-12-27); runtime sequenziale.
  Build dal README: `clang -O2 -o src/hvm src/hvm.c`. Esecuzione: `src/hvm file.hvm -s -C1` (`-s` statistiche, la riga
  `Itrs` sono le interazioni; `-C<n>` collapse con al più n righe; senza `-C` la forma normale, detta SNF sotto).
- Termini: `agents/hvm/t/` (`@delta = λ&x. x(x)`, numerali `λ&f. λx. ...`); il frammento ammissibile con
  `python3 agents/hvm/adm/gen.py <nome> n1,n2,... II|nottrue`, che dà a ogni occorrenza di numerale una definizione e
  quindi un'etichetta di dup propria; `adm/cmp.sh` confronta PELCR (REV 1 e 0, migliore di 2 run) con HVM4 (migliore
  di 3) e scrive `adm/cmp.txt`.
- Limiti del confronto: cloud con 8 GB, RSS 5 GB per run (3 GB per HVM4, 2,5 GB per i test dd), timeout 60 s.
- Famiglia dd: `two(two)` con la stessa definizione collapse dà `λa.λb.a` (sbagliato), SNF oltre 2,5 GB; δ 2 collapse
  segfault; dd2 collapse segfault, SNF assert fallito; dd2 not true spazzatura con variabili libere poi segfault;
  dd3-dd5 not true oltre 2,5 GB in pochi secondi. PELCR: tutti corretti (dd2 256 con 14 famiglie).
- Frammento ammissibile (PELCR REV1 / REV0, tempo di parete e composizioni; HVM4 tempo e interazioni):
  ((((2)2)2)I)I 0,43 s/406, 0,44 s/519, 0,003 s/50; (((3)3)I)I 0,43 s/440, 0,44 s/512, 0,003 s/49; ((((3)2)2)I)I
  0,44 s/900, 0,44 s/3.785, 0,003 s/85; (((((2)2)2)2)I)I 0,54 s/52.857, 0,77 s/840.297, 0,003 s/139; (((4)4)I)I
  0,46 s/1.108, 0,46 s/2.372, 0,003 s/89; (((5)5)I)I 0,43 s/3.512, 0,43 s/21.457, 0,003 s/141; (((((2)2)2)3)I)I
  20,6 s/26,6 M (1,17 GB), oltre 5 GB, 0,003 s/210; (((((2)2)3)2)I)I, (((((2)2)3)3)I)I, ((((3)3)3)I)I, ((((4)4)4)I)I:
  PELCR oltre 5 GB, HVM4 442, 781, 313, 3.280 interazioni; ((((((2)2)2)2)2)I)I PELCR oltre 5 GB (53 s), HVM4
  0,006 s/262.380; (((((((2)2)2)2)2)2)I)I anche HVM4 oltre 3 GB. Il tempo di PELCR comprende circa 0,42 s di avvio MPI;
  composizioni e interazioni non sono la stessa unità.

**HVM2/Bend.**
- `cargo install hvm bend-lang` il 2026-12-12: HVM2 2.0.22 e Bend 0.2.38 (per rifarlo con le stesse versioni
  `cargo install hvm@2.0.22 bend-lang@0.2.38`). Termini in `agents/hvm/bend/`, scritti inline perché Bend rifiuta le
  definizioni globali non affini ("attempt to clone a non-affine global reference"). Il comando `bend run...` usato
  non è registrato: se si rifà, annotarlo.
- Risultati: `two(two)` dà `<Invalid>` nel read-back; δ 2 errore; dd2 esaurisce la memoria; dd3-dd5 not true errore.
- Perché HVM sbaglia (documentato): HVM1 guide/HOW.md (cloni di una λ che duplica applicati l'uno all'altro: non
  definito); Bend docs/dups-and-sups.md ("a variable should not duplicate another variable that itself duplicates
  some variables"); Bend docs/writing-fusing-functions.md ("Currently hvm is not able to handle operations between
  church numbers"); HVM3 accetta solo λ lineari o affini. HVM è Lamping senza oracolo: l'etichetta del dup decide
  staticamente annichilazione o commutazione, e il pattern δ fa incontrare due copie dello stesso duplicatore.
  PELCR porta l'oracolo nei pesi (i lift !k) ed è corretto, ma sui termini stratificati paga il bookkeeping.

- Riferimenti: A. Asperti, J. Chroboczek, "Safe Operators: Brackets Closed Forever", Applicable Algebra in
  Engineering, Communication and Computing 8(6):437–468, 1997, doi:10.1007/s002000050083; A. Asperti,
  S. Guerrini, "The Optimal Implementation of Functional Programming Languages", CUP 1998, cap. 9 "Safe Nodes".
  Articolo (PDF) e testo del libro dati in chat il 2026-12-14, non nel repo. Le regole safe: articolo,
  Teorema 27 a pag. 466 (solo in figura); libro, §9.3 Fig. 9.16 e tag al §9.4 (Teorema 9.4.2).

### Safe operators speculativi (bozza di Marco)

- `Ped000628.tex`, "Sharing Graphs, Safe Rules and Directed Virtual Reduction" (dal nome del file, giugno 2000;
  copia in `agents/paper/bozza-Ped000628.tex`, con `agents/paper/note-di-lettura.md`): i safe operators di Asperti–Chroboczek portati su DVR. Regole SR1–SR4
  su cammini di due archi (nomi fusi i.j), tag di safeness, e nelle conclusioni l'idea speculativa. Bozza incompleta (teorema interrotto, regole da ricontrollare).
- Lettura, corrispondenze con ADDREV/EOTADD e punti da verificare: `claude/PELCR-safe-operators-bozza.md`.
- Confronto con le fonti: SR1 e SR2 sono le regole (1) e (2) dell'articolo; SR3 coincide con la regola (3) solo se
  la condizione è h' = h−1 (nella bozza c'è h' = h); SR4 (croissant sotto) non ha corrispondente e ha un buco nella
  dimostrazione.
- Speculativo (definizione di Marco, 2026-12-14): si aggrega una catena di operatori w tenendo memoria delle
  fusioni; a ogni prodotto si controlla se la testa degli esponenziali aggregati ha lift sufficiente per la
  commutazione completa, e se non ce l'ha l'aggregazione si scioglie. Lo scioglimento è locale al passo (nessun
  ritorno indietro nel calcolo) e la correttezza non dipende dalla safeness. Formalizzazione con due soglie B, T
  nella nota del progetto.
- Per ora resta la decisione: niente safe operators nel codice, solo l'accumulo degli unari.
- 2026-12-14: Marco ha fornito le fonti (copie locali ignorate in `agents/paper/supporto/`) e chiesto di partire dalla sezione 3. In `sezione-3.md` prova per lettere esponenziali fuori livello, senza assumere la correttezza globale delle SR.
- 2026-12-15: il progetto del paper prosegue in `~/marco.live/TEX/2026/Safe-PELCR/`. La bozza in `agents/paper/` è un collegamento. Le note qui sono copie storiche.
- 2026-12-14: Marco chiede i safe per PELCR. Priorità a `agents/paper/teorema-26-pelcr.md` (separazione dei nomi in product1). Nota DVR generale accantonata. Cancellazione e certificato locale aperti.
- 2026-12-14: `agents/paper/sr12-locale-pelcr.md`. Cancellazione bilaterale dimostrata in product1. Il bilancio delle lunghezze esclude residui identici per la cancellazione unilaterale riuscita. Aperta la conservazione di Obs con residui diversi.
- 2026-12-14: Marco vuole una nuova versione del paper dalla bozza, scritta da un agente; le indicazioni sono nella
  ROADMAP ("Paper sui safe operators in DVR"). Articolo e libro di Asperti non vanno nel repo.
- 2026-12-14, ADDREV senza limite (cloud): composizioni quasi uguali al limite 8 (dd4 927.612 contro 934.332,
  dd2 I I 757 contro 933, dd3 I I uguale e sempre oltre 5 GB). L'aggregazione speculativa, che è senza perdita, non
  cambierebbe l'ordine dei passi. Su dd3 I I le 39 famiglie finiscono prima di 100.000 composizioni, poi il grafo
  cresce di circa 0,6 nodi per composizione. Dettagli in `OUTPUT/addrev-nocap-2026-12-14/risultati.txt`.
- 2026-12-14, test delle regole della bozza (copia nel cloud, `OUTPUT/safe-rules-2026-12-14/`): senza ADDREV ogni
  peso residuo ha al più una lettera w, quindi le regole sulle parole non scattano mai; con ADDREV, senza tag i
  risultati sono sbagliati (dd2 su succ/0 dà 2 invece di 256), con il tag (conservativo, o "duplicato da un
  contro-arco che comincia con p/q") sono giusti ma le cancellazioni sono 0. Il tag fedele in DVR resta da trovare.
- 2026-12-14, SR solo nei punti d'incontro di ADDREV (`WeightConcat(B, A)`), idea di Marco: senza tag dd2 su
  succ/0 dà 2. Marcando invece di cancellare, la lettera di sotto di ogni sequenza cancellabile viene sempre
  annichilata più avanti dal suo duale (mai uno zero): il nome dell'unario non conta, ma la sua presenza sì;
  non è safe nel senso di Asperti. Patch con `PELCR_SAFE=1|2|3|4` in `OUTPUT/safe-rules-2026-12-14/`.
- Build con `MAXLETTERS` grande (es. 2046): va lanciata con `ulimit -s unlimited`, perché `product1`
  (`symbolic.c`) è ricorsivo con buffer da MAXLETTERS lettere per chiamata; il limite di ADDREV resta
  MAXLETTERS/2.
- Per i test nel cloud: `git archive HEAD` sul Mac in `OUTPUT/cloud-transfer/`, poi apt `flex bison
  libopenmpi-dev openmpi-bin`, `Makefile.head -> Makefile.linux`; il binario va lanciato dalla radice del repo
  (scrive in `LOGS/`, altrimenti segfault in `BuildApplication`).

### Ramo `speculative-safe` (2026-12-28)

- Creato da Marco il 2026-12-28 da `addrev-frontend` a 6a52496 (versione con `PELCR_HOLD`, il riferimento
  attuale), su `origin`. Scopo: portare in PELCR i safe operator speculativi provati in Safe-PELCR
  (`~/marco.live/TEX/2026/Safe-PELCR/`, `code/speculative/`, `agents/combustioni.md`, `agents/fusioni.md`).
- Il meccanismo voluto da Marco: una corsa di generatori w fusa speculativamente in un generatore nuovo, con il
  riassunto dell'effetto di tutta la catena, che nel prodotto costa un passo dell'algebra (più uno per vedere
  se il primo generatore innesca la commutazione). In Safe-PELCR è `fusion.patch` (lettera `L_F` di tipo 7,
  voce immutabile con span, D e T; commutazione in blocco e annichilazione di due copie in O(1), scioglimento
  negli altri casi), sopra `spec.patch`. Le patch sono per PELCR 0882246; i loro `index` non sono nel repo:
  si applicano su 0882246 e si portano con cherry-pick.
- Risultati di Safe-PELCR (15-16 dicembre, cloud): `spec.patch` (blocco di w attraversato in un passo dentro il
  singolo prodotto, nessuna lettera nuova) toglie il 26-51 % dei passi del prodotto ma non dà guadagni di tempo
  misurabili. La fusione sì: dd3 I I a 1 rank (fermato a 1 M composizioni) da 1,16 a 0,91 s con limite 8 e da
  3,81 a 0,98 s con limite 128, memoria da 1.338 a 113 MB; con la rifusione all'arrivo (quarta versione) il
  rapporto dei tempi resta 0,52-0,67 da 1 a 8 rank; 2 2 2 2 I I con limite alto scende verso 1.650
  composizioni (BOHM 260). Le composizioni non cambiano: cambia il costo di ciascuna.
- Nella versione attuale c'è già un caso particolare: `L_RUN` (catene di una stessa w ripetuta, 29f0f67, attiva
  per default, `PELCR_RUNS=0` la spegne) attraversa un `!n` in un passo e viaggia fra rank senza tabella.
  `fusion.patch` usa lo stesso tipo 7 e il campo del tipo ha 3 bit tutti usati: va deciso se la lettera fusa
  sostituisce `L_RUN` o se convivono (un bit nel payload).
- Primo passo, `spec.patch` portata (`PELCR_SPEC=1`, spenta per default; `symbolic.c`): un solo conflitto in
  `product1`, con le regole di `L_RUN`. Un blocco si ferma a una catena `L_RUN`, che ha la sua regola; le
  chiamate ricorsive delle regole di `L_RUN` portano il flag. Nuova riga `product steps` in `PrintResult`
  (passi del prodotto; con `PELCR_SPEC=1` anche blocchi, w attraversate, blocchi fermati da un `!`).
  `scripts/prova-spec.sh`: 10 termini x 5 configurazioni (REV 0, REV 1, hold, e le ultime due con
  `PELCR_RUNS=0`), stessa esecuzione con `PELCR_SPEC` 0 e 1 (composizioni, fires, uni, famiglie, nodi finali,
  Result, pesi del grafo finale) in tutte le 50 coppie. Passi del prodotto, `PELCR_SPEC` 0 → 1: dd2 I I
  4.057 → 2.497 (−38 %), con hold 4.288 → 2.600; 2 2 2 2 I I 683.211 → 294.983 (−57 %); dd4 499.513 → 450.965
  (−10 %), con hold 100.099 → 95.399 (−5 %); dd2s −5 %; senza ADDREV nessun blocco. `scripts/test_classes.sh`
  con `PELCR_SPEC=1 PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL; forme
  normali e costanti come la batteria con solo hold (fibonacci 52 famiglie invece di 51 a NP 2 anche con REV 0,
  dove i blocchi non scattano: è lo scheduling, come nella batteria dei piazzamenti).
- Obiettivo dato da Marco (2026-12-28): migliorare il tempo assoluto sul sequenziale con il meccanismo dei safe,
  che diminuisce il lavoro (ottimizzare la riduzione ottimale), e migliorare la parallelizzazione fino a
  riottenere la scalabilità dello speedup fino a NP=256, se il benchmark è abbastanza oneroso. Riferimento per
  ora: dd7 (con hold su iulia: 629-652 M composizioni, 227 s a 1 rank, 164 s a 16, 306 s a 256).
- iulia, 2026-12-28 (`OUTPUT/prova-spec-20261228-120909`): `scripts/prova-spec.sh` 50 coppie uguali, con
  composizioni e passi identici al cloud riga per riga.
- Dove sta il lavoro su dd-n con hold (cloud, 1 rank, 2026-12-28): dd5 ha il peso più lungo di 4 lettere,
  perché le catene di una stessa w sono già `L_RUN` (scritte per intero fino a 15.623 lettere); con
  `PELCR_RUNS=0` dd5 fa 44.948.520 composizioni invece di 1.068.759, 65 s invece di 0,4 (il limite di ADDREV
  conta le lettere compresse). Su dd-n la fusione utile c'è già; la tabella delle fusioni serve alle corse di w
  diverse (dd3 I I, 2 2 2 2 I I). Rispetto a BOHM su dd-n I I: dd5 1,07 M composizioni contro 525.301
  interazioni, dd6 24,5 M contro 11,7 M (circa 2 volte), ma dd6 7,7 s contro 0,9-1,2 s: il costo per passo
  è circa 5 volte quello di BOHM (0,3 µs per composizione).
- Profilo di dd5 con hold (callgrind, istruzioni, inclusivo): `product` 23 % (conversioni `to_tokens`,
  `from_tokens`, `CompressWord` circa 11 %), `PushMessage` 10 %, `AddEdge` 10 % (quasi tutto `calloc`),
  malloc/free in tutto circa 15 %, `WriteStats` 8 %, code dei messaggi (push, pop, memcpy) circa 8 %. Nessun
  punto caldo unico. `PELCR_DISABLE_STATS_LOGS=1` toglie le scritture ogni 150 azioni (6 file, 3 fflush per
  rank): dd6 a 1 rank da 8,2 a 7,7 s (−6 %). `prova-hold.sh` non lo imposta, quindi i tempi di dd7 su iulia
  includono queste scritture, da tutti i rank.
- dd7 con hold su iulia, con e senza scritture delle statistiche (2026-12-28, mediane di 3 run, local; riportate
  da Marco): NP 1 229,4 / 216,2 s (`PELCR_DISABLE_STATS_LOGS=1`, −5,8 %), NP 16 171,6 / 166,2 s (−3,1 %), NP 64
  188,3 / 187,0 s, NP 256 316,7 / 323,4 s; inattività 0 %, 61 %, 66-68 %, 79-80 %; coda 290, 15, 10, 11; messaggi
  remoti per composizione 1,0 e circa 0,69-0,71. Le statistiche non spiegano la perdita di speedup.
- Lettura (Claude): il tempo non inattivo per rank è circa costante da 16 rank in su (66,8 s a 16, 63,6 a 64,
  62,7 a 256), quindi la somma cresce con NP (1.068, 4.071, 16.052 s contro 229 a 1 rank). Non è solo scarsità
  di lavoro: a 256 rank ogni rank fa circa 2,5 M composizioni in 63 s di attività, 25 µs per composizione
  contro 0,35 a 1 rank. Sospetto: il protocollo di terminazione del local. Ogni rank diverso da 0, a ogni
  passaggio fra lavoro e inattività, manda al rank 0 un avviso di 2+2·NP interi (2 KB a 256 rank) con
  `MPI_Send`; nel cloud, dd5 con hold a NP 8 manda 98.218 avvisi in meno di un secondo (circa 14.000 al secondo
  per rank). La sezione 1 di `claude/PELCR-controllo-esecuzione.md` (progetto) aveva già il local circa 4 volte
  più lento per composizione del fsink a 256 rank su dd6.
- `PELCR_DIE_HOLDOFF` e contatori (`combustion.c`, 2026-12-28): `PrintResult` stampa per rank gli avvisi di
  terminazione mandati (inattivo, attivo) e ricevuti, il tempo per mandarli e per riceverli, i periodi di
  inattività. `PELCR_DIE_HOLDOFF=us` (spento per default): un rank dice di essere inattivo solo dopo quei
  microsecondi di inattività continua; ritarda soltanto il riconoscimento della fine. `prova-hold.sh` aggiunge
  le colonne `busy_s` (tempo meno inattività, media sui rank), `notices_per_rank` e `rank0_poll_s`. Nel cloud,
  dd5 con hold: a NP 4 da 33.432 a 79 avvisi con 1 ms e a 6 con 10 ms, a NP 8 da 98.218 a 580 e 14; sempre 134
  famiglie e 0 nodi caldi rimasti. `scripts/test_classes.sh` con `PELCR_DIE_HOLDOFF=1000 PELCR_HOLD=1` (A, B, C
  a NP 2 e 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL.
- Sbilanciamento di dd7 con hold su iulia (colonna `balance`, rank più carico sulla media): 1,06 a NP 16, 1,71 a 64,
  4,67 a 256 (riportato da Marco). Da guardare con il resto: a 256 rank il rank più carico fa circa 12 M
  composizioni.
- Per rank, dd7 con hold a NP 256 (`OUTPUT/prova-hold/iulia-20261228-132411/hold-local-r2`): `computation time`
  316,69 s per tutti (finisce all'avviso finale del rank 0); tempo non inattivo da 34 a 81 s (mediana 67),
  scorrelato dalle composizioni del rank (correlazione 0,008): il rank 139 fa 14,7 M composizioni ed è occupato
  81 s, il rank 102 ne fa 1,86 M ed è occupato 62 s; il rank 0 ne fa 2,35 M (70 s). Circa 60 s per rank non sono
  lavoro sulle composizioni.
- Tempo per rank senza la fine (proposta di Marco, 2026-12-28, `combustion.c`): `PrintResult` stampa `work end`,
  l'ultimo istante in cui il rank si è svuotato dopo aver lavorato (nessuna azione, niente da spedire, archi
  trattenuti spediti), dall'inizio del calcolo, con il tempo speso fino ad allora nel protocollo di terminazione e
  a ricevere e spedire; e `loop iterations` (con e senza azioni, secondi in `FunReceiveMessages` e in
  `MPI_Bsend`). `prova-hold.sh`: colonne `work_end_s` (massimo sui rank: il tempo vero del calcolo), `recv_s`,
  `send_s`, `work_iters` (medie sui rank). Nel cloud la coda dopo la fine del lavoro è sotto 1,5 ms (dd4 e dd5
  a NP 4 e 8).
- `PELCR_DIE_POLL=k` (default 1, sperimentale): mentre lavora un rank cerca gli avvisi di terminazione
  (`MPI_Iprobe`) solo ogni k iterazioni, sempre quando è vuoto. Ipotesi da provare: ogni chiamata MPI fa avanzare
  tutti i canali, quindi costa di più con più rank, mentre le iterazioni per rank calano con NP: il prodotto è
  circa costante, come i 63 s per rank. Nel cloud dd5 con hold a NP 4 e 8 con `PELCR_DIE_POLL=64` e
  `PELCR_DIE_HOLDOFF=1000`: 134 famiglie, 0 nodi caldi. `scripts/test_classes.sh` con `PELCR_DIE_POLL=64
  PELCR_DIE_HOLDOFF=1000 PELCR_HOLD=1` (A, B, C a NP 2 e 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL.
- Il modo d'uso standard è il backend, che non termina mai (Marco, 2026-12-28): il tempo da prendere è quello
  dell'ultimo passo di calcolo utile. Il protocollo `DIE` (avvisi, `PELCR_DIE_*`) è solo del modo local; nel
  backend la fine del termine la riconosce il frontend con i debiti. `channel.c`: il gateway segna l'arrivo
  delle prime azioni del termine, ogni rank la fine della sua ultima iterazione che ha elaborato azioni e il
  tempo di quelle iterazioni; a fine termine il frontend stampa `useful time` (l'ultimo passo utile meno l'inizio,
  con il tempo occupato per rank medio e massimo), il backend `term useful time`. Orologio: l'ora del giorno,
  la stessa per i rank di una macchina. `prova-hold.sh` mette `useful time` nella colonna `work_end_s` e il
  tempo occupato medio in `busy_s` delle righe fsink, con una tabella in fondo al riepilogo. Nel cloud, dd5 con
  hold a NP 4: useful 1,240 s, termine nel frontend 1,25 s, occupato per rank 0,51 s in media.
  `scripts/test_classes.sh` con `PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 1, stress a NP 4): 0 FAIL.
- dd7 con hold nel backend su iulia (fsink, 2 run per NP, 354 famiglie; riportato da Marco 2026-12-29, con la
  patch 0004): tempo utile 284,5 s a NP 1, 408,6 a 16, 329,4 a 64, 316,8 a 256 (termine nel frontend uguale entro
  0,3 s); occupato per rank 239,5, 74,9, 25,2, 7,0 s. Non è il protocollo di terminazione del local, che il
  backend non usa. A 1 rank il backend è più lento del local (284,5 contro 229 s) e passa 45 s fuori dalle
  iterazioni utili (canale col frontend, iterazioni senza azioni).
- Lettura (Claude, 2026-12-29): a 256 rank si usano 1.792 dei circa 81.000 secondi-rank disponibili: i rank
  aspettano. Con hold le azioni pronte sono poche centinaia (290 in media a 1 rank su dd7), quindi il calcolo ha
  una profondità dell'ordine di qualche milione di passi (640 M / 290); se i passi della catena critica passano
  da un rank all'altro, ognuno costa la latenza di un salto invece di 0,35 µs: 317 s su circa 2,5 M passi sono
  circa 130 µs per salto. Fonti di latenza nel ciclo del backend: la pausa `usleep(20)` quando un rank non ha
  niente (in pratica qualche decina di µs in più); gli archi trattenuti spediti da `HoldFlush` restavano nei
  buffer per tutta quella pausa (difetto); i lotti fino a `CHECKTICKS` = 1000 azioni fra due ricezioni. Il local
  non fa pause: a 16 rank 171 s contro 408 del backend.
- Patch 0005 (`channel.c`, `combustion.c`, 2026-12-29): nel backend gli archi spediti da `HoldFlush` partono
  subito (correzione, sempre attiva); `PELCR_SERVE_SLEEP=us` (default 20, 0 = mai pausa); `PELCR_BATCH=n` (default
  1000: azioni fra due ricezioni, anche nel local). Nel cloud, dd5 con hold in fsink (indicativo: 2 core): a NP 4
  tempo utile 1,23 s, 0,58 con `PELCR_SERVE_SLEEP=0`, 1,12 con `PELCR_BATCH=64`; a NP 1 0,61, 0,54 e 0,49 s;
  sempre 134 famiglie e nessun errore del protocollo. `scripts/test_classes.sh` con `PELCR_SERVE_SLEEP=0
  PELCR_BATCH=64 PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL.
- iulia (Marco, 2026-12-29): 2 socket × 64 core fisici, 2 thread per core, 256 CPU logiche. A NP 256 (più il
  frontend) due rank dividono un core: il local e il backend danno lo stesso tempo (317 s). Senza pausa
  (`PELCR_SERVE_SLEEP=0`) al più NP 127 più il frontend, con i rank legati ai core (`--bind-to core --map-by
  core`; a NP 64 stanno tutti su un socket). La scala si misura fino a 128 core fisici; 256 è un punto con SMT.
- dd7 con hold nel backend su iulia con la patch 0005 (Marco, 2026-12-29, 1 run per configurazione, tempo utile):
  NP 16: 398,7 s con la pausa di 20 µs, 206,2 senza pausa (`PELCR_SERVE_SLEEP=0`), 394,5 con `PELCR_BATCH=64`,
  200,7 con entrambe; NP 64: 325,1, 183,8, 306,9, 192,0. La causa principale era la pausa, non il lotto da 1000
  azioni; la correzione di `HoldFlush` da sola vale poco (408,6 → 398,7 e 329,4 → 325,1). Con 183,8 s a NP 64 lo
  speedup è circa 1,2 sul local sequenziale (216-229 s) e 1,55 sul backend a 1 rank (284,5): resta circa 70 µs di
  latenza per passo della catena critica, se la stima della profondità regge.
- Pausa adattiva (2026-12-29, patch 0006): `PELCR_SERVE_SPIN=us` (default 0): dopo il suo ultimo passo utile un rank
  non si ferma per quel tempo, poi fa la pausa di `PELCR_SERVE_SLEEP`. Su Linux `usleep(1)`, `usleep(5)` e
  `usleep(20)` durano quasi uguale (il margine dei timer è 50 µs per default), quindi provare pause di 1, 5 e 20 µs
  dice poco: si confrontano finestre senza pausa. Nel cloud (dd5, NP 4, 2 core, indicativo): 1,09 s con la pausa,
  0,71 senza, 1,09 con una finestra di 100 µs, 0,64 con 1.000 µs; 134 famiglie. `scripts/test_classes.sh` con
  `PELCR_SERVE_SPIN=1000 PELCR_HOLD=1` (A e B a NP 2 e 4, REV 1, stress a NP 4): 43 test, 0 FAIL.
- Profondità del calcolo (cloud, 1 rank, 2026-12-29; copia strumentata non nel repo: ogni arco e messaggio porta il
  livello, 1 + il massimo dei livelli dei due archi composti; profondità = livello massimo, parallelismo medio =
  azioni / profondità):

  | termine | configurazione | azioni | profondità | parallelismo medio |
  |---|---|---:|---:|---:|
  | dd4 | REV 0 | 7.786.717 | 2.434 | 3.199 |
  | dd4 | REV 1 | 508.765 | 1.138 | 447 |
  | dd4 | REV 1, hold | 69.138 | 1.085 | 64 |
  | dd5 | REV 1 | 87.391.203 | 16.231 | 5.384 |
  | dd5 | REV 1, hold | 1.325.508 | 15.720 | 84 |
  | dd6 | REV 1, hold | 27.115.116 | 280.069 | 97 |

  Hold toglie il lavoro fuori dalla catena critica ma non la accorcia; ADDREV la dimezza (dd4). Per dd7 con hold,
  estrapolando (profondità ×14,5 e ×17,8 da dd4 a dd6), circa 6 M livelli e circa 700 M azioni: parallelismo
  medio circa 120, che è il tetto dello speedup. Con 183,8 s a NP 64 (senza pausa) ogni livello costa circa 31 µs,
  contro 0,33 µs per azione a 1 rank: il tempo minimo con latenza nulla sarebbe circa 2 s. Stima dell'attesa per
  livello: la coda per rank (circa 10 azioni) per il costo di un'azione in parallelo (circa 2,3 µs a NP 64, dal
  tempo occupato del backend) fa circa 23 µs, quasi tutto il costo del livello.
- Salti di rank sulla catena critica (cloud, dd5 con hold, stessa copia strumentata: ogni arco porta anche quanti
  livelli della sua catena hanno cambiato rank, per tipo di messaggio): la catena più lunga ha 15.720 livelli a
  ogni NP; cambiano rank il 32 % dei livelli a NP 2, il 48 % a NP 4, il 51 % a NP 8; di questi circa il 78 % sono
  EOTADD (il residuo che chiude un seminodo), il resto ADD, nessun ADDREV né EOT da solo. Mettere il nodo nuovo sul
  rank della sorgente il cui residuo sarà solo (o dell'altra) non cambia la quota (48-52 %); tenerlo sempre qui
  porta tutto il lavoro su un rank. Un nodo manda residui alle sorgenti dei suoi due lati: se stanno su rank
  diversi, uno dei due salti è inevitabile.
- Costo in istruzioni del parallelo (callgrind, dd5 con hold, local): 3,38 G istruzioni a 1 rank, 4,86 G in
  tutto a 4 rank (+44 %), per le stesse azioni: ricezione (`FunReceiveMessages` e Open MPI), `PollDieMessages`
  (un `MPI_Iprobe` per iterazione, 300 M), impacchettamento, `StoreBookedAddress` e la tabella delle prenotazioni.
  Il rallentamento per azione misurato in parallelo (molto più del 44 %) non è nelle istruzioni: è attesa e
  latenza.
- `PELCR_LATENCY=1` (patch 0007, 2026-12-29, spento per default): ogni messaggio porta l'ora in cui è stato fatto
  (`PushMessage`), è entrato in un buffer (`push_now`) ed è partito (`MPI_Bsend`, in tutti e tre i punti); chi lo
  riceve segna l'arrivo e, quando lo elabora, somma quattro tratti: trattenuto da hold, nel buffer, in viaggio (MPI
  e il ricevente che non guarda), in coda. Separatamente per EOTADD (la catena critica) e per gli altri messaggi
  da altri rank; per quelli al processo stesso l'attesa intera (sul rank 0 include il flusso iniziale del
  termine). Stampa per rank nel local, somma dei rank nel backend (il frontend stampa `backend latency`, e
  `prova-hold.sh` le riporta in fondo al riepilogo). `struct messaggio` ha 12 byte in più sul filo (tre orari)
  anche quando è spento. Nel cloud (dd5 con hold, NP 4 su 2 core, indicativo) un EOTADD da un altro rank: 0,1 µs
  trattenuto, 11 nel buffer, 88 in viaggio, 47 in coda con la pausa; 10, 57 e 39 senza pausa.
  `scripts/test_classes.sh` con `PELCR_HOLD=1` dopo la modifica (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4
  e 8): 45 test, 0 FAIL.
- dd7 con hold nel backend su iulia con la patch 0006 (2026-12-29, 1 run, tempo utile in s; `MPIRUNFLAGS="--bind-to
  core --map-by core"` tranne a 256, quindi senza i flag di vader di `Makefile.iulia`):

  | NP | pausa 20 µs | spin | w200 | w2000 |
  |---|---:|---:|---:|---:|
  | 1 | 283,4 | 284,8 | 281,7 | 284,4 |
  | 16 | 356,2 | 142,6 | 205,6 | 156,6 |
  | 64 | 286,5 | 122,4 | 185,7 | 110,9 |
  | 127 | 291,9 | 97,3 | 221,6 | 103,7 |
  | 256 (due rank per core) | 301,8 | 238,8 | 289,1 | 231,7 |

  A NP 127 senza pausa 97,3 s: 2,9 volte il backend a 1 rank, 2,2 volte il local sequenziale (216 s). Una finestra
  di 200 µs non basta, 2.000 µs vale quanto nessuna pausa. Sempre 354 famiglie e nessun errore del protocollo.
- `PELCR_LATENCY=1` su iulia (2026-12-29, NP 64 e 16, stessi flag): un EOTADD da un altro rank a NP 64 è trattenuto
  0,1 µs, 9,1 nel buffer, 52,2 in viaggio, 9,9 in coda con la pausa (299 s); 0,1, 4,9, 11,5 e 4,4 senza pausa
  (119 s). Gli altri messaggi da altri rank 13,6/10,8/54,7/12,4 e 8,4/6,6/14,3/5,6; quelli al rank stesso aspettano
  41,4 e 27,1 µs. A NP 16 senza pausa: EOTADD 1,8/8,2/30,9/6,9, al rank stesso 45,5. Senza pausa un livello della
  catena critica costa circa 20 µs (119 s su circa 6 M livelli): pesano il viaggio e l'attesa dei messaggi al rank
  stesso, che restano in `buf[rank]` fino al `FunReceiveMessages` successivo.
- Attenzione a `MPIRUNFLAGS`: sostituisce quello di `Makefile.iulia` (`--use-hwthread-cpus --map-by hwthread
  --bind-to hwthread` più quattro flag di vader, fra cui `btl_vader_eager_limit 65536`). Con `--map-by hwthread`
  due rank stanno su un core fisico già a NP 64; senza i flag di vader i pacchetti oltre 4 KB vanno in rendezvous.
  Per NP fino a 127: `MPIRUNFLAGS="--bind-to core --map-by core --mca btl_vader_eager_limit 65536 --mca
  btl_vader_max_send_size 65536 --mca btl_vader_segment_size 536870912 --mca btl_vader_free_list_max 65536"`.
- `PELCR_LOCAL_NOW=1` (patch 0008, `distribution.c`, spento per default): un messaggio al rank stesso entra subito
  nella coda delle azioni (`buf_flush`), nello stesso ordine, invece di aspettare il `FunReceiveMessages`
  successivo. Nel cloud, dd5 con hold a NP 1: stesse composizioni (1.068.759); a NP 4 l'attesa dei messaggi al
  rank stesso da 119 a 26,5 µs e il tempo da 1,03 a 0,74 s; 134 famiglie, nessun nodo caldo rimasto. Può
  allungare i lotti e ritardare la ricezione: da provare anche con `PELCR_BATCH=64`. `scripts/test_classes.sh` con
  `PELCR_LOCAL_NOW=1 PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL.
- dd7 con hold nel backend su iulia con la patch 0008 (2026-12-30, 1 run, legati ai core e con i flag di vader),
  tempo utile: NP 64 spin 120,2 s, `PELCR_LOCAL_NOW=1` 120,0, con anche `PELCR_BATCH=64` 120,1; NP 127 120,5, 109,5,
  102,6. Il record resta 97,3 s (spin a NP 127, batteria 0006, senza i flag di vader): stesso software, 24 % di
  differenza fra due run singoli; il tempo occupato per rank a NP 127 è 8,9 s con i flag e 6,6 senza. Latenze a
  NP 64 (µs, EOTADD da altri rank: buffer / viaggio / coda; poi i messaggi al rank stesso): spin 4,9/11,2/4,3, 26,0;
  lnow 8,1/14,5/4,7, 15,4; lnowb64 7,2/12,9/4,8, 16,7. `PELCR_LOCAL_NOW` dimezza l'attesa locale ma allunga i lotti:
  buffer e viaggio dei messaggi remoti crescono e a NP 64 il guadagno si annulla.
- Lettura (Claude, 2026-12-30): buffer, viaggio e coda di un salto dipendono tutti dalla durata di un lotto di
  FunInteraction. Un messaggio parte a fine lotto (circa mezzo lotto di chi manda), chi lo riceve lo vede solo
  fra un lotto e l'altro (circa mezzo lotto più MPI), poi ci sono le azioni davanti in coda. Un lotto è di circa
  10 azioni da circa 1,4 µs l'una in parallelo (15 s occupati per rank a NP 64 su circa 11 M azioni, contro
  0,33 µs a 1 rank). Il limite di 64 azioni non tocca lotti di 10; servono invio immediato (`PELCR_AGG_TICK=1
  PELCR_AGG_SCAN=1`) e ricezione più frequente (`PELCR_BATCH` piccolo).
- Aggregazione (Marco, 2026-12-30): se si decide di non aggregare, l'impianto va tolto e i messaggi spediti subito.
  `PELCR_AGG_WINDOW=n` (patch 0009, default 45 = `AGGREGATIONWINDOW`): un buffer verso un rank parte con n
  messaggi; 1 spedisce ogni messaggio da solo con lo stesso `MPI_Bsend`, per decidere con una misura. Nel cloud,
  dd5 con hold: messaggi per pacchetto 4,4 a NP 4 e 2,8 a NP 8 con l'aggregazione (1,7 su iulia a 64 e 128 rank il
  2026-12-19); con 1 il tratto "buffer" di un EOTADD scende da 8-10 a 0,1 µs; 134 famiglie, 0 nodi caldi, nessun
  errore di buffer MPI. Se vince su iulia fra 16 e 127 rank, si toglie l'impianto (timeout per destinazione,
  `maxTick` adattivo, scansioni, svuotamento a fine lotto) e `push_now` spedisce direttamente.
  `scripts/test_classes.sh` con `PELCR_AGG_WINDOW=1 PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4 e
  8): 45 test, 0 FAIL.
- dd7 con hold nel backend su iulia, NP 127, legati ai core (2026-12-30, tempo utile): spin senza flag di vader 99,1,
  98,5, 101,2 s (mediana 99,1); con i flag 103,6, 105,2, 104,0 (104,0: +5 %). Il 120,5 della batteria 0008 era un run
  anomalo, quindi il guadagno di `lnowb64` visto lì non c'era. Senza vader, 2 run: `PELCR_BATCH=16` 105,3 e 100,5;
  invio immediato con `PELCR_AGG_TICK=1 PELCR_AGG_SCAN=1` 105,4 e 103,7; `lnowb64` 105,5 e 104,7; immediato con
  `PELCR_BATCH=16` 116,4 e 107,3. Tutte queste avevano anche `PELCR_LOCAL_NOW=1`, quindi l'effetto di invio immediato
  e lotti corti senza `PELCR_LOCAL_NOW` non è misurato. Le composizioni variano fra 650 e 740 M da un run all'altro a
  127 rank. Per ora la configurazione migliore è `PELCR_SERVE_SLEEP=0` da solo, senza i flag di vader: 2,9 volte il
  backend a 1 rank (283 s) e 2,2 volte il local sequenziale (216 s).
- NP 127 senza `PELCR_LOCAL_NOW`, 3 run ciascuna (2026-12-30, `iulia-20261230-011419`; tempo utile, composizioni):
  spin 97,7/99,8/93,3 s con 653/654/643 M; `PELCR_AGG_WINDOW=1` 106,1/107,7/96,7 s con 744/734/693 M;
  `PELCR_BATCH=16` 100,8/91,5/93,6 s con 706/654/652 M. Il tempo segue le composizioni, che cambiano con l'ordine
  degli arrivi (ADDREV dipende dall'ordine). Per milione di composizioni: spin 0,145-0,153 s, invio immediato
  0,140-0,147, lotti di 16 0,140-0,143. L'invio immediato accorcia il salto ma fa circa il 13 % di lavoro in più,
  quindi perde: l'aggregazione resta. I lotti di 16 sono il 4 % meglio di spin in mediana (93,6 contro 97,7), ma
  dentro la dispersione. I confronti vanno letti anche come tempo per composizione.
- Con tutte le varianti un salto della catena critica resta intorno a 20 µs: le opzioni spostano il tempo fra
  buffer, viaggio e coda senza ridurre il totale. Il costo di un'azione in parallelo è circa 1,45 µs a NP 127 (8 s
  occupati per rank su circa 5,5 M azioni) contro 0,33 µs a 1 rank: è la leva che resta, insieme alla profondità.
- Costo di un'azione in parallelo (scelta di Marco, 2026-12-30): `scripts/prova-profilo.sh` (patch 0011) avvia un
  backend, gli fa calcolare il termine e dopo `DELAY` secondi attacca `perf` ad alcuni rank per `DURATION` secondi:
  `perf stat` (cicli, istruzioni, cache, LLC e dTLB, in spazio utente) e `perf record` con il grafo delle chiamate,
  poi `perf report` in testo; lo stesso con NP=1. Per default con la pausa del ciclo, così perf vede il lavoro e non
  il ciclo vuoto. Il riepilogo dà istruzioni per ciclo e mancanze ogni 1000 istruzioni per rank, e le funzioni più
  pesanti. Serve `perf_event_paranoid` a 2 o meno.
- Profilo su iulia (2026-12-30, `OUTPUT/prova-profilo-20261230-032057`, dd7 con hold e pausa, perf 5.15): a NP 127
  istruzioni per ciclo 1,71-1,77 e 28-30 mancanze di cache ogni 1000 istruzioni (rank 1, 63, 126); a NP 1 2,66 e
  1,9. Le funzioni più pesanti a NP 127: `HoldFlush` 18,5-19,3 %, `sink_flush` 8,5-9,0 %, Open MPI (vader progress
  6,7 %, `recv_req_start` 5-6 %, `sendi` 2,5 %), `RevFilterAdd` 4,5 %, `FunInteraction` 4 %, `table_iget` 2,7-3,5 %.
  A NP 1: `RevFilterAdd` 9,6 %, `PushMessage` 5,3 %, `NodeCombustion` 5 %, `PopMessage` 4,5 %, `product_core` 4,4 %.
  `HoldFlush` e `sink_flush` scorrevano tutta la loro tabella (che cresce col massimo e non cala: almeno 4.096 slot
  di messaggio e 131.072 voci di debito) a ogni svuotamento, e a 127 rank i rank restano senza lavoro spesso:
  quasi un terzo dei cicli e buona parte delle mancanze di cache.
- Patch 0012 (`distribution.c`, `channel.c`): le due tabelle tengono la lista degli slot occupati dall'ultimo
  svuotamento, e lo svuotamento visita solo quelli (per hold uno slot può comparire due volte, perché `hold_take`
  sposta indietro le voci: la seconda visita lo trova vuoto). Stesso comportamento, stesso ordine dei messaggi per
  seminodo; cambia solo l'ordine fra seminodi diversi allo svuotamento di hold. Nel cloud dd5 con hold: a NP 1
  stesse composizioni (1.068.759), a NP 4 134 famiglie, 0 nodi caldi, fsink senza errori. `scripts/test_classes.sh`
  con `PELCR_HOLD=1` (A, B, C a NP 1, 2, 4, REV 0 e 1, stress a NP 4 e 8): 45 test, 0 FAIL.
- Dopo la patch 0012 su iulia (2026-12-30, `OUTPUT/prova-profilo-20261230-052512`, `iulia-20261230-053432`):
  `HoldFlush` e `sink_flush` spariscono dal profilo; a NP 127 mancanze di cache da 28-30 a 7,8-8,9 ogni 1000
  istruzioni (1,9 a NP 1), istruzioni per ciclo 1,52-1,65 (2,66 a NP 1); in cima Open MPI (vader progress circa
  10 %, `recv_req_start` 6 %, `sendi` 3,4 %), `FunInteraction` e `RevFilterAdd` circa 6 % ciascuna, `memmove` 5 %,
  `table_iget` 3-4 %, allocazioni circa 4 %, vdso 2-2,7 % (gli orologi delle misure). Con la pausa il tempo utile a
  NP 127 scende da 272 a 250 s e il tempo occupato per rank da 10,9 a 9,9 s. Senza pausa, 3 run: spin 95,8/95,9/98,4 s
  con 721/804/690 M composizioni (0,119-0,143 s per milione, prima 0,145-0,153); `PELCR_BATCH=16` 94,3/98,8/91,4 s con
  710/696/683 M (0,133-0,142, prima 0,140-0,143). Per composizione circa il 10 % meglio, ma questo giro ha fatto più
  composizioni: in parallelo il lavoro supera il sequenziale (629 M) del 3-28 %. A NP 127 un rank lavora circa 6 s
  su 96: il tempo è la latenza della catena critica, non il lavoro.
- Giro di un ciclo del backend (patch 0013, `channel.c`): il frontend stampa `backend loop`, le iterazioni per rank
  (con e senza azioni) e il tempo utile diviso per le iterazioni. Nel cloud (dd5, NP 4 su 2 core) 2,7 µs per giro
  senza pausa, 38 µs con la pausa.
- Test generale (Marco, 2026-12-30): provare tutti gli esempi e, se i miglioramenti sono stabili, fissare la
  configurazione in `addrev-frontend` (il ramo principale). `scripts/prova-generale.sh` (patch 0013) lancia
  `prova-hold.sh` in fsink per ogni termine e NP e raccoglie una tabella: mediana, intervallo, tempo per milione di
  composizioni, verdetto contro la prima configurazione ('better' solo se la mediana è più bassa e i run non si
  sovrappongono). Per default dd5, dd6, dd7 (dd3 I I e i dd-n I I più grandi non finiscono) a NP 1, 16, 64, 127, configurazioni base (hold),
  spin, spinb16, 3 run.
- Decisione di Marco (2026-12-28): la lettera fusa convive con `L_RUN`, distinta da un bit nel payload; le
  catene di una w ripetuta restano `L_RUN`, le altre corse vanno nella tabella delle fusioni.
- BOHM senza safe (cloud, 2026-12-30, `NOSAFE=1 scripts/run_bohm.sh`). In `lo_redex` (`reducer.c`) BOHM fonde due
  operatori di controllo consecutivi (TRIANGLE o FAN; il secondo safe, l'indice del primo dentro il suo intervallo)
  in uno solo con la somma dei livelli, e toglie un operatore safe di livello 0; `NOSAFE=1` spegne le due regole in
  una copia (`$BOHM_DIR-nosafe`). Interazioni con e senza safe: dd2 I I 136 e 1.346 (×9,9; nodi max 139 e 1.124);
  2 2 2 I I 93 e 157; 2 2 2 2 I I 260 e 315.324 (×1.213; nodi max 156 e 262.243); dd3 I I 1.523 e dd4 I I 26.310,
  senza safe la spina supera in meno di un secondo lo stack di 10 M voci del reducer (segfault; con 200 M voci oltre
  6 GB in 7 s). Interazioni fan e proprie uguali con e senza: tutta la differenza sta negli operatori di controllo.
- PELCR sugli stessi termini (cloud, 1 rank, `scripts/prova-spec.sh`, composizioni): dd2 I I 3.790 senza ADDREV,
  873 con (×4,3), 900 con hold; 2 2 2 2 I I 840.297, 50.696 (×16,6), 64.380 con hold, con 13,5 passi del prodotto
  per composizione (683.211 su 50.696). Senza safe BOHM e PELCR stanno nello stesso ordine (315 k interazioni, 840 k
  composizioni); i safe danno a BOHM ×1.213, ADDREV dà a PELCR ×16,6. ADDREV ricompone la catena ma il peso resta una
  parola da attraversare; in BOHM la fusione safe dà un operatore nuovo, atomico. Con la fusione di Safe-PELCR (cap
  alto) 2 2 2 2 I I scendeva a circa 1.660. Conferma l'osservazione di Marco (2026-12-30): ADDREV senza safe non ha
  l'effetto dei safe in BOHM; oltre a invertire l'atomizzazione bisogna riatomizzare su generatori fresh, con il
  controllo safe fatto sul peso ricomposto.
- Decisione di Marco (2026-12-30): prima si chiude `speculative-safe`, che ha dato lo speedup (dd7 nel backend da
  284 s a 1 rank a circa 96 s a NP 127), poi si apre su un ramo nuovo da `addrev-frontend` il filone dei safe con
  generatori fresh. Quel filone riduce il lavoro, quindi la scala andrà rifatta dopo.

### Limite della catena critica, termini di ELL, BOHM sui λ-termini exp (2026-12-30)

- Limite del tempo a p rank: il massimo fra lavoro / p e catena critica × latenza di un livello. dd7 con hold:
  circa 6 M livelli × 16 µs (latenza di un livello a NP 64 senza pausa) ≈ 96 s, proprio il tempo misurato a 127
  rank (mediana 95,9 s); 284 s / 127 ≈ 2,2 s di lavoro per rank. Un livello porta circa 120 azioni da 0,4 µs
  (50 µs di lavoro) contro 16 µs di latenza: con questa latenza lo speedup non supera circa 3. Gli speedup di un
  tempo (TOCL, `cianf`) avevano pesi atomici e molto più lavoro per livello (dd4 atomico: parallelismo 3.199).
  Marco (2026-12-30): se la riduzione ottimale non ha abbastanza parallelismo tutto il progetto PELCR salta.
- EXP3: nel PPDP 2000 `Ite((Mult)2, 1, Ite((Mult)2, 1, Ite((Mult)2, 1, 4)))`, forma normale 2^(2^(2^4)); nel TOCL
  (riportato da Marco) l'Ite esterno ha due argomenti, `Ite((Mult 2), Ite((Mult 2), 1, Ite((Mult 2), 1, 4)))`. Il TOCL
  dice che il grafo viene dalla rete di prova MLL e rimanda a Pedicini, *Remarks on Elementary Linear Logic*,
  ENTCS 3 (1996) (PDF dato da Marco): int = ∀α.!(α⊸α)⊸!(α⊸α), Mult fatta di soli assiomi (composizione), Mult₂ =
  Mult tagliata con 2, Ite : int_A ⊗ !Γ ⊗ Δ ⊸ !A, λx.2^x = Ite(Mult₂, 1), torre di altezza k tagliando λx.2^x con
  se stessa k volte; nel GoI di ELL le contrazioni al livello k sono r_k, s_k.
- I grafi: `PROGRAMS/COMBUSTION/INPUTS` e `PROGRAMS/newcombustion.Bsend.GML` sul Mac (le figure del PPDP si chiamano
  `expexp3.incoming.*.ps`); secondo Marco l'EXP3 del TOCL è `expexp3bis`. Importati in `pelcrexamples/inputs/`
  (README, `scripts/prova-inputs.sh`). `pelcrexamples/EAL.gml` non è exp3: 37 composizioni, 1 famiglia, un arco
  finale di peso q, oggi come nella versione del 2006 (`ALL-PELCR/pelcr_SP`, ricompilata nel cloud con -O0 e
  `_FORTIFY_SOURCE=0`; il grafo si carica con `#gmlload "file" ;`). Quella versione va in segfault su molti grafi.
- Misure (cloud, 1 rank; tabella nel README di `pelcrexamples/inputs`): expexp3bis 1.400.644 composizioni con pesi
  atomici, 1.400.430 con ADDREV e hold, 72 famiglie, catena critica 65.590 livelli (quasi 2^16), parallelismo
  medio 29; expnew 247.586 e 191.202, catena 3.165, parallelismo da 91 a 63; dd4 (il grafo del 2001) 2.268.662,
  155.686 e 36.344 composizioni, 1.581.220 nodi finali con pesi atomici (il TOCL: circa un milione e mezzo).
  Sulle reti di ELL ADDREV non cambia quasi nulla: niente catene unarie, il lavoro è tutto geometrico.
- λ-termini exp con la traduzione standard (`one two four`, `mlt = \n.\m.\x.(n)(m)x`, Ite(f,a,n) = ((n)f)a):
  BOHM con e senza safe (forzati con I I) exp1 123 e 178 interazioni, exp2 672 e 263.450, exp3 memoria esaurita a
  3 GB anche con i safe; PELCR (composizioni, atomico / ADDREV / hold) exp1 486 / 426 / 400, exp2 6.526 / 1.839 /
  1.458, exp3 non finisce in 150 s. Con la traduzione standard i safe contano anche sui termini tipabili in ELL;
  il "nessun effetto" vale per la rete di ELL.
- Marco (2026-12-30): un termine di ELL oggi entra solo dal parser dei grafi; nella ROADMAP un parser per i
  λ-termini tipabili in EAL (come nei lavori di Baillot) e in futuro in light linear logic (DLAL di Baillot).
- Test generale su iulia (2026-12-30 08:48, `OUTPUT/prova-generale-20261230-084816`, HEAD a9e92c5, fsink, 3 run,
  tempo utile in s, mediana). Attenzione: `MPIRUNFLAGS` era nell'ambiente con i valori di `Makefile.iulia`
  (`--map-by hwthread --bind-to hwthread` e i flag di vader) e ha sostituito il default dello script (`--bind-to
  core --map-by core`): a NP 64 e 127 due rank per core fisico. Per questo dd7 a 127 con spin fa 179,6 s contro i
  95,9 legati ai core. Il confronto fra configurazioni resta valido (stessa mappatura per tutte):

  | | NP 1 | NP 16 | NP 64 | NP 127 |
  |---|---|---|---|---|
  | dd5 base / spin / spinb16 | 0,89 / 0,88 / 0,95 | 0,77 / 0,53 / 0,48 | 0,68 / 0,48 / 0,44 | 0,77 / 0,46 / 0,44 |
  | dd6 base / spin / spinb16 | 12,01 / 11,68 / 12,63 | 13,83 / 7,78 / 7,83 | 12,43 / 6,09 / 6,10 | 11,68 / 6,84 / 6,55 |
  | dd7 base / spin / spinb16 | 290,1 / 289,8 / 311,2 | 349,3 / 184,0 / 175,6 | 291,0 / 152,4 / 140,5 | 276,2 / 179,6 / 164,9 |

  Senza pausa (spin) è meglio della pausa a ogni NP > 1 (dal −30 al −51 %, i run non si sovrappongono) e uguale a
  NP 1: miglioramento stabile. I lotti di 16 rispetto a spin: meglio senza sovrapposizione su dd7 a 64, dd5 a 16 e
  64, dd6 a 127, dentro la dispersione altrove; a NP 1 peggio (dd7 +7,3 %, dd6 +5,1 %). Composizioni di dd7 a 127:
  839 M con la pausa, 757 senza, 684 con lotti di 16 (sequenziale 629). Proposta per i default di
  `addrev-frontend`: `PELCR_HOLD=1` e `PELCR_SERVE_SLEEP=0`; `PELCR_BATCH=16` solo con più rank e dopo una conferma
  legata ai core. Il 2026-12-30 alle 11:32 su iulia parte dd8 a NP 127 legato ai core (spin, limite 4 ore,
  `OUTPUT/prova-hold/iulia-20261230-113253`).
- dd8 a NP 127 su iulia (2026-12-30 11:32, `~/PELCR-hold-test/OUTPUT/prova-hold/iulia-20261230-113253`, HEAD
  a9e92c5: le patch 0016-0021 non toccano i sorgenti C; fsink, `PELCR_HOLD=1 PELCR_SERVE_SLEEP=0`, `--bind-to core
  --map-by core`): 2.639,6 s di tempo utile, 524 famiglie, 19.091.448.704 composizioni, 654,4 GB di picco, nessun
  nodo caldo rimasto, protocollo OK. Le famiglie seguono la serie cubica di dd-n (14, 34, 72, 134, 226, 354, 524: le
  differenze terze sono 6). La stima era circa 18 G composizioni a 1 rank e 0,5-0,6 TB: a 127 rank il lavoro è il 6 %
  in più, come su dd7. 0,138 s per milione di composizioni, come dd7 a 127 legato ai core (0,119-0,143): un termine
  30 volte più pesante non scala meglio. Con circa 140 M livelli della catena critica (stima) il tempo corrisponde a
  circa 19 µs per livello (dd7: 16 µs), cioè al limite catena critica × latenza; lo speedup atteso è intorno a 3
  (1 rank stimato in 2-2,5 ore), da misurare.
- dd8 a NP 127 con lotti di 16 (iulia, 2026-12-30 18:27, HEAD f6dbe8a, `iulia-20261230-182723`): 2.599,0 s contro
  2.639,6 senza (−1,5 %, un run ciascuno), 18,32 G composizioni (−4 %), 632,3 GB. Tempo occupato per rank 148,7 s su
  2.599: il 5,7 %, il resto è attesa; togliere il 4 % del lavoro non sposta il tempo, che segue la catena critica.
- Chiusura di `speculative-safe` (2026-12-31): `test_classes` su godel con il commit dei default, senza variabili e
  con `crypto.so` ricompilato: 45 test, 0 FAIL (`OUTPUT/test-classes/godel-defaults`). Marco ha fatto avanzare
  `addrev-frontend` fino a 7edb46e. Il ramo nuovo partirà da lì.
- dd8 a NP 1 su iulia (2026-12-30 20:33, `iulia-20261230-203326`, HEAD f6dbe8a, fsink, `PELCR_HOLD=1` con ADDREV dallo
  script e la pausa di 20 µs): 6.850,4 s di tempo utile (1 h 54 min), 524 famiglie, 17.674.691.837 composizioni,
  432,3 GB di picco, protocollo OK; tempo occupato 5.910 s. Le stime erano 18 G composizioni, 2-2,5 ore e 0,5-0,6 TB.
  0,388 s per milione di composizioni (dd7 a 1 rank: 0,461). Speedup a 127 rank legato ai core: 6.850,4 / 2.639,6 =
  2,60 senza pausa, 6.850,4 / 2.599,0 = 2,64 con lotti di 16 (efficienza circa 2 %); dd7 a 127 faceva circa 3. Lavoro
  in più in parallelo: +8,0 % senza pausa, +3,7 % con lotti di 16; memoria +51 % (654 contro 432 GB). Un termine 28
  volte più pesante di dd7 scala un po' meno, non di più: la catena critica cresce quasi quanto il lavoro e il
  costo di un livello sale da circa 16 a circa 19 µs.
- Default (2026-12-30, patch 0024). Correzione: ADDREV non era attivo per default (avevo scritto il contrario): lo
  accendevano gli script (`prova-hold.sh` passa `PELCR_REV=1`, `run_pelcr_examples_backend.sh` anche), e hold senza
  ADDREV non toglie nulla (dd4: 3.856.550 composizioni con e senza hold). Ora ADDREV (`PELCR_REV`), hold
  (`PELCR_HOLD`) e `PELCR_SERVE_SPIN=2000` (niente pausa per 2 ms dopo l'ultimo passo utile, poi 20 µs) sono attivi
  per default; `PELCR_REV=0`, `PELCR_HOLD=0`, `PELCR_SERVE_SPIN=0` li spengono. dd4 nel cloud: 52.987 composizioni per
  default, 232.622 con `PELCR_HOLD=0`, 3.856.550 con `PELCR_REV=0`. `PELCR_BATCH=16` resta un'opzione (a 1 rank −5/−7 %,
  con più rank nel rumore). Verifica: `test_classes` su godel con `PELCR_HOLD=1 PELCR_SERVE_SPIN=2000` (20:46, HEAD
  3d89475, A B C a NP 1-16, REV 0 e 1): 42 PASS su 45; FAIL `brute_force` e `Crypto/pkzipBrute` perché
  `pelcrexamples/Crypto/crypto.so` era la libreria del Mac (`invalid ELF header`; `make crypto` la credeva aggiornata),
  e lo stress di `dd2succ` per 2 run su 120 in cui la riga `Result:  256` del rank 0 cominciava con un pezzo di riga di
  un altro rank (stesse composizioni degli altri run; corretto in `test_classes.sh`, patch 0023). Nel cloud con i
  default nuovi (B, C-front, C-local, stress a NP 1-2): 5 test, 0 FAIL.
- Condividere gli sharing operator, misura (cloud, 2026-12-30). Copia strumentata (base 08e989a, diff in
  `OUTPUT/speculative-safe/depth-lineage-instrumentation.diff`, non nel repo): a ogni composizione un trasporto è
  riconosciuto dal prodotto (un residuo è l'altro ingresso invariato, l'altro è il primo ingresso traslato); ogni
  residuo è una copia con un numero e il numero della copia da cui viene (o nessuno se la parola è nuova);
  un'annichilazione è una composizione di due parole di sole w che dà uno e uno. `PELCR_MAXCOMP` ferma il calcolo,
  `PELCR_WINSTART` apre la finestra, `PELCR_LINLOG=file` scrive un record per residuo e per annichilazione; analisi
  con `OUTPUT/speculative-safe/twins/*.py`. dd3 I I con ADDREV fino a 1 M composizioni, finestra da 150.000:

  | | finestra | trasporti | arrivi (nodo, parola, arco) | (nodo, parola) distinti | annichilazioni (stessa origine) | mosse dalla nascita della parola |
  |---|---|---:|---:|---:|---:|---:|
  | senza ADDREV | fino a 400 k | 249.016 | 106.758 | 76.224 | 1.106 (1.001) | 238,5 |
  | ADDREV | fino a 400 k | 248.753 | 84.482 | 83.530 | 1.230 (1.174) | 141,6 |
  | ADDREV e hold | fino a 400 k | 248.779 | 84.487 | 84.481 | 1.084 (1.056) | 148,5 |
  | senza ADDREV | fino a 1 M | 846.663 | 364.052 | 254.417 | 2.274 (2.169) | 341,1 |
  | ADDREV | fino a 1 M | 845.816 | 289.611 | 286.458 | 2.638 (2.582) | 154,6 |
  | ADDREV e hold | fino a 1 M | 845.942 | 289.653 | 289.636 | 2.477 (2.449) | 155,1 |

  - I trasporti sono il 99,6 % delle composizioni della finestra. Con ADDREV la stessa parola passa per lo stesso
    nodo su archi diversi 1,01 volte (1,40 senza): condividere nel nodo non toglie quasi nulla.
  - Le gemelle (correzione del primo resoconto, che leggeva l'ultima colonna come distanza fra le due copie: è il
    numero di mosse dalla nascita della parola). Le due copie che si annullano nascono nello stesso nodo come figlie
    dello stesso antenato (2.576 coppie su 2.576), una o due mosse prima dell'incontro, e si incontrano in un nodo
    che esisteva già alla separazione (94 %), con la stessa traslazione (tutte). Fra le due nascite passano in mediana
    190.772 composizioni: la seconda copia nasce quando arriva tardi un altro arco nel nodo dell'antenato; dopo, si
    annulla in circa 213 composizioni. Le gemelle non fanno copie mentre aspettano. Anticipare le annichilazioni
    toglierebbe circa 3 composizioni per annichilazione: circa l'1 % del lavoro.
  - Da dove vengono le copie: il 93,7 % dei 1.991.938 residui discende da 10 parole nate nelle prime 1.717
    composizioni (fase β), il 99,8 % da 30. Due forme: alberi larghi e bassi (la parola 2176, non di sole w: 772.113
    copie, profondità fino a 81; la 2178: 220.581) e catene lunghe di parole di sole w (112, 117, 122: circa 140.000
    copie ciascuna, profondità fino a 4.666). Una copia ha 1 figlio nel 50 % dei casi, nessuno nel 33 %, 3 o più nel
    16,5 % (al massimo 5): metà dei figli nasce da queste moltiplicazioni, in 327.631 nodi diversi con circa 3 figli
    ciascuno, senza nodi che concentrano. I nodi dove le copie si moltiplicano sono nati dai trasporti stessi: ogni
    trasporto crea un nodo, che diventa il punto dove gli arrivi successivi si ramificano.
  - Letture (`twins/reads.py`; ogni composizione ha ora un record con le due copie e l'esito: zero, trasporto con la
    copia portata, annichilazione, un residuo uno, altro). dd3 I I con ADDREV fino a 1 M composizioni: 992.621
    trasporti (99,3 %), 710 zeri, 2.679 annichilazioni, 3.964 composizioni con un residuo uno, 26 altre: lo 0,74 % legge
    davvero le parole. Le 1.866.008 copie dei 10 alberi più grandi: 1.211.636 entrano in una composizione, 8.817 vengono
    lette almeno una volta (0,47 %). Due ruoli: le copie delle parole 2176 e 2178 (con p e q) sono portate (760.828 e
    217.354 volte portate, 9.437 e 2.698 attraversate) e il 66 % non entra mai in una composizione (in mediana 490.892
    composizioni dalla nascita: in attesa); le copie delle 8 parole di sole w sono attraversate (dal 99,9 %), entrano
    tutte in composizione e sono lette dallo 0,09 allo 0,36 %. dd2 I I (finisce): lette il 53 % delle copie dei 5 alberi
    più grandi. Il lavoro di dd3 I I dopo la fase β è quindi portare 2 parole attraverso le copie di 8 parole di sole w,
    senza leggere quasi mai né le une né le altre.
  - Lettura: in BOHM due operatori che si incrociano si scambiano di posto sul filo, senza creare un punto di
    interazione nuovo; in DVR ogni incrocio crea un nodo (Proposizione 1 di `combustioni.md`: i due residui non sono
    vuoti). La variante che può contare è quella in cui un incrocio non crea un nodo: un trasporto pigro, la parola
    alta passa accumulando la traslazione D e viene composta solo quando qualcuno la legge. Né far incontrare prima
    le gemelle né condividere la rappresentazione cambiano molto.

### Ramo `safe-fresh` (dal 2026-12-31)

- Creato da Marco il 2026-12-31 da `addrev-frontend` a 0548608 (dopo 0025-0027), su `origin/safe-fresh`. Piano
  approvato il 2027-01-01 (ROADMAP, "Safe con generatori fresh"): safe con generatori fresh, poi trasporto pigro.
  Il 2026-12-31 Marco aveva detto che prima dei safe conviene abbassare il costo della comunicazione, perché i safe
  riducono comunque il parallelismo potenziale; il piano del 2027-01-01 mette il canale fra rank fra le
  ottimizzazioni strutturali del backend, dopo le due linee.
- Definizione formale in `agents/safe-fresh.md`: riassunto di una corsa (D, span, B, T; Safe-PELCR), corsa safe se
  T = B, regole esatte R1 (sopra, un passo), R2 (sotto, la regola classica sul bang), R3 (copie della stessa voce,
  un passo), R4 (scioglimento della prima lettera), Teorema 1 (esattezza), Corollario 1 (stessa esecuzione con il
  limite di ADDREV contato sulle lettere espanse), R4′ (chiuso per sempre) e annichilazioni miste.
- Implementazione (`PELCR_SAFE=1`, spento per default; 2027-01-01): porting di `fusion.patch` v4 di Safe-PELCR.
  - Lettera fusa di tipo 0 (i tipi 1-7 sono occupati, `L_RUN` è il 7; il tipo 0 non era usato): voce + 1 nel
    payload, livello della prima lettera nel campo dell'indice. Il bit nel payload deciso il 2026-12-28 non serve:
    `L_RUN` e i suoi test non cambiano. Una catena interrompe una corsa (la sua testa non si fonde).
  - `fused.c`, `h/fused.h`: tabella (hash a indirizzamento aperto, voci immutabili uguali a meno di traslazione),
    `FuseWord` (corse massimali di almeno due w semplici), espansione, rifusione, statistiche.
  - `symbolic.c`: `product_core` prende i flag `PF_SPEC` (blocchi di `PELCR_SPEC`) e `PF_PLAIN` (parole senza
    lettere esterne né choice: solo lì R1 e R3); `fused_step`, `fused_block`, `fz_peel`; token della lettera fusa in
    `to_tokens` e `from_tokens`; `erase_word` la espande; `WeightConcat` espande, fa `canon_word`, rifonde (un buffer
    di qualunque lunghezza, `canon_word_room`); `PELCR_SAFE_CHECK=1` in `product`: ogni prodotto con lettere fuse
    rifatto sulle parole espanse (salta quelli oltre MAXLETTERS lettere); annichilazione mista = scioglimento di una
    corsa safe contro una lettera con il nome della sua prima lettera, contata se il prodotto riesce.
  - `message.c`: un peso fuso parte espanso (`MessagePackBound` per `channel.c`) e si rifonde all'arrivo (non nel
    frontend). `rev.c`: la lunghezza per il limite è quella del peso espanso, con le catene che un prodotto farebbe;
    con `PELCR_SAFE=1` il limite può superare MAXLETTERS/2. `weight.c`: stampe e read-back espandono.
    `combustion.c`: tre righe di statistiche (`fused runs`, `fused letters in products`, `fused weights between
    processes`).
  - `make test-safe` (`tests/safe_differential.c`, che include `symbolic.c`): parole a token casuali con catene e
    corse fuse a confini casuali, contro il prodotto delle stesse parole senza fusione, con tre impostazioni dei flag.
    `scripts/prova-safe.sh`: tre varianti (rev0, rev, safe con il controllo) e i due controlli (stessa forma normale,
    stessa esecuzione di rev e safe); `COMMON`, `VARIANTS`, `COMPARE`, `FIRES_<termine>`.
- Risultati nel cloud (2027-01-01, 1 rank, hold, limite 8 salvo dove detto):
  - `make test-safe`: 300.000 coppie fino a 20 token, 100.000 fino a 60 e 100.000 fino a 40, semi diversi: 0
    differenze. Due mutazioni (incremento di R1 sbagliato di 1, `!span` mancante in R3 per span 1) trovate entro le
    prime 40 coppie.
  - `prova-safe.sh`, stessa forma normale nelle tre varianti e stessa esecuzione di rev e safe su tutti i termini:

    | termine | rev0 composizioni | rev composizioni | passi rev | passi safe | corse, voci (safe) | miste |
    |---|---:|---:|---:|---:|---|---:|
    | dd2 I I | 3.790 | 900 | 4.288 | 2.142 | 80, 31 (9) | 2 |
    | 2 2 2 I I | 518 | 430 | 977 | 839 | 38, 13 (6) | 0 |
    | 2 2 2 2 I I | 840.297 | 64.380 | 724.394 | 206.122 | 437, 32 (8) | 4 |
    | dd3 I I, 200.000 fires | 200.321 | 200.378 | 784.690 | 599.181 | 413, 70 (9) | 12 |

    dd2 I I: 396 prodotti controllati, tutti uguali. dd3 I I: memoria di picco da 54 a 42 MB, tempo uguale (0,22 s).
  - Limite 32 (`COMMON=PELCR_REV_CAP=32`): dd2 I I 836 composizioni, dd3 I I stessa esecuzione dell'originale con
    memoria da 82 a 42 MB e passi da 853.979 a 598.957; 2 2 2 2 I I senza fusione si ferma (peso oltre 64 lettere in
    `WeightConcat`), con la fusione 13.748 composizioni e la stessa forma normale.
  - Limiti più alti (solo con la fusione; forme normali uguali a rev0): 2 2 2 2 I I 6.092 (128), 2.372 (512), 2.092
    (1023), 1.756 (4096; Safe-PELCR 1.757), BOHM 260; dd2 I I 804 da 128 in su; 2 2 2 I I 430 sempre. Le
    annichilazioni miste restano (2 2 2 2 I I 4-6): R4′ cambierebbe queste esecuzioni.
  - Come in Safe-PELCR, a parità di limite le composizioni non cambiano: calano i passi del prodotto e la memoria.
    Le composizioni calano solo alzando il limite, che la fusione rende possibile.
  - dd4 (finisce): stessa esecuzione (52.987 composizioni, 72 famiglie, 11.537 nodi finali), passi da 100.099 a
    95.719, 7.042 prodotti controllati, 12 annichilazioni miste. A 2 e 4 rank (locale) 72 famiglie: 1.016 e 819 pesi
    fusi partiti espansi e rifusi all'arrivo a 2 rank.
  - Annichilazioni miste (copia con un log, non nel repo): tutte di un tipo. Una corsa safe di due lettere, un fan e
    un suo ramo un livello o due sopra (dd2 I I: w(4,2) !1 w(2,0) e w(4,2) !1 w(3,1); 2 2 2 2 I I: w(2,2) !1 w(0,0),
    w(2,2) !1 w(1,1); dd3 I I: w(5,3) !2 w(k,·)), contro una corsa che comincia con le stesse lettere e continua
    (w(4,2) !1 w(2,0) !1 w(4,2)): la copia che ADDREV ha allungato, rifusa da `WeightConcat` in una voce nuova. Il
    prodotto classico annichila il prefisso e riesce. Per R4′ servono i nomi conservati nelle concatenazioni (ROADMAP).
  - Primo giro di `test_classes.sh` con `PELCR_SAFE=1 PELCR_SAFE_CHECK=1`: 3 FAIL su dd4 con ADDREV ("weight too long
    in product"). Non veniva dalla fusione ma dal controllo: il confronto dei risultati scriveva per intero anche le
    catene `L_RUN` (dd4 arriva a 1.020 lettere espanse). Corretto: il confronto scorre le lettere espanse una alla
    volta, senza buffer.
  - Secondo giro (stesse variabili, NP 1 2 4, stress a 4 e 8, `MPIRUNFLAGS=--oversubscribe`, `/tmp/tc-safe2`): 45 test,
    0 FAIL. Senza `PELCR_SAFE`, `scripts/prova-spec.sh`: 50 coppie uguali e gli stessi passi del 2026-12-28 (dd2 I I
    4.057 → 2.497, 2 2 2 2 I I 683.211 → 294.983, dd4 499.513 → 450.965): nessun cambiamento per chi non lo accende.
    `PELCR_SPEC=1` da solo su 2 2 2 2 I I con hold fa 331.444 passi, `PELCR_SAFE=1` 206.122.
- Sul Mac (Marco, 2027-01-01 19:10, `OUTPUT/prova-safe-20270101-191033`, dopo 966ed7c e 0b35cff): `make test-safe`
  300.000 coppie 0 differenze, `prova-safe.sh` 4 termini 0 controlli falliti, numeri identici al cloud.
- R3′, corse safe atomiche e R4′ (cloud, 2027-01-01 sera; Marco: prima della semantica di BOHM servono R3′ e le corse
  safe atomiche):
  - R3′ in `fused_step`: una lettera fusa contro una lettera fusa la cui corsa comincia con la stessa corsa (le stesse
    lettere agli stessi livelli relativi, `FusedIsPrefix`) allo stesso livello: il prefisso si annichila in un passo,
    `!span` davanti ai due risultati, dal lato lungo resta l'incremento fino alla prima lettera non comune e il
    suffisso (`FusedSuffixFrom`). `make test-safe` con anche parole in cui l'ultima corsa è allungata: 300.000 coppie,
    90.796 prefissi annichilati, 0 differenze; un incremento sbagliato di 1 trovato alla coppia 6.
  - Con R3′ le annichilazioni miste sono 0 su dd2 I I, 2 2 2 I I, 2 2 2 2 I I e dd3 I I (200.000 fires): al loro
    posto 2, 0, 4 e 12 prefissi annichilati.
  - `PELCR_SAFE=2`: `WeightConcat` passa a `FuseWordKeep` le corse safe dei due pesi; dove una ricompare intera resta
    la stessa lettera fusa e le lettere intorno formano corse proprie (se il peso supera MAXLETTERS lettere, corse
    massimali per quel peso). I messaggi fra rank portano prima di ogni corsa espansa un marcatore con la sua lunghezza
    (tipo 0, payload 0; solo se c'è posto in MAXLETTERS lettere), e chi riceve rifonde le stesse corse (il frontend
    toglie solo i marcatori). Risultato: 0 prefissi e 0 annichilazioni miste, più copie annichilate con R3 (dd2 I I da
    42 a 166, 2 2 2 2 I I da 10.403 a 18.597, dd3 I I da 523 a 1.152), metà delle voci (31 → 18, 32 → 16, 70 → 31), ma
    più passi del prodotto: dd2 I I 2.134 → 2.897, 2 2 2 2 I I 206.106 → 250.295, dd3 I I 599.133 → 636.192 al limite 8;
    al limite 128 2 2 2 2 I I 22.345 → 188.481; al limite 1023 5.146 → 5.338 (51 pesi tornati alle corse massimali).
  - `PELCR_SAFE_CLOSED=1` (R4′ sulle parole senza lettere esterne: una corsa safe in testa contro una lettera che non
    è una sua copia, al suo livello, dà 0 senza scioglimento; contatore "zeros of closed runs"): su dd2 I I,
    2 2 2 I I, 2 2 2 2 I I e dd3 I I, ai limiti 8, 128 e 1023, con `PELCR_SAFE=1` e `=2`, la stessa esecuzione della
    versione esatta (composizioni, fires, uni, famiglie, grafo finale). I passi calano di poco (meno scioglimenti).
    La Proposizione 2 di `agents/safe-fresh.md` verificata su questi termini.
  - Composizioni con i limiti alti, in tutte le varianti: 2 2 2 2 I I 6.092 (128), 2.092 (1023); dd3 I I a 200.000 fires
    200.336 (128), 200.182 (1023).
  - Prima batteria `test_classes.sh` con `PELCR_SAFE=1 PELCR_SAFE_CLOSED=1` (e in parallelo `PELCR_SAFE=2
    PELCR_SAFE_CHECK=1`): FAIL su `dd2succ` (Result 1 invece di 256, in A/const e nello stress) e su rand51 del test-nd
    (`((\v34.\v35.(v34)(v34)v35)\v36.\v37.\v38.(v37)((v36)v37)v38)(\v39.(v39)v39)\v40.\v41.\v42.(v41)((v40)v41)v42`,
    "no path answers the question") con R4′; la versione esatta sugli stessi termini contava 12 e 4 annichilazioni
    miste. Altri FAIL di test-nd ("no graph dump", binario "Permission denied") venivano dalle due batterie in parallelo:
    `test-nd: gcombustion` ricompila sempre.
  - Classificate con il log: la corsa safe fusa contro le stesse lettere non fuse dall'altra parte (parole identiche,
    `!1w(4,2)!1w(4,2)!1w(3,1) ^* !1w(4,2)!1w(4,2)!1w(3,1)`), o contro un loro prefisso non fuso (`w(2,2)w(4,1)!1w(4,1) ^*
    w(2,2)`). R3″ in `fused_step` (`fused_plain_prefix`): confronta le lettere della corsa con i token dell'altra parola e
    annichila la parte comune in un passo quando è tutta la corsa o tutto il resto dell'altra parola. `make test-safe`:
    300.000 coppie, 155.778 prefissi (R3′ e R3″), 0 differenze; una mutazione trovata alla coppia 31. Con R3″: dd2succ e
    rand51 0 miste; R4′ dà 256 e la forma normale giusta, con le stesse composizioni (3.922 e 334) della versione esatta.
  - prova-safe dopo R3″ (limite 8): rev, s1, s2, s1c, s2c stessa esecuzione sui quattro termini, 0 miste; passi s1:
    dd2 I I 2.128, 2 2 2 I I 837, 2 2 2 2 I I 206.100, dd3 I I 599.112; con R4′ 2.078, 801, 205.958, 598.908.
  - Batterie con R3″ (una dopo l'altra, NP 1 2 4, stress a 4 e 8, `MPIRUNFLAGS=--oversubscribe`): `PELCR_SAFE=1
    PELCR_SAFE_CLOSED=1` 45 test, 0 FAIL (`/tmp/tc-s1c`); `PELCR_SAFE=2 PELCR_SAFE_CHECK=1` 45 test, 0 FAIL (`/tmp/tc-s2`).
    dd4 a 4 rank (locale) con `PELCR_SAFE=2` e con R4′: 72 famiglie; i marcatori fanno rifondere all'arrivo le corse
    del mittente (per esempio 473 pesi fusi partiti e 626 rifusi sul rank 3).
  - Lettura: la semantica di BOHM (corse safe chiuse per sempre) dà gli stessi risultati della versione esatta su tutti
    gli esempi della batteria, a patto che il nome di una corsa sia il suo contenuto in qualunque rappresentazione
    (R3, R3′, R3″). Dove il contatore delle annichilazioni miste non è 0, R4′ sbaglia (dd2succ e rand51 prima di R3″).
  - Cancellazione delle corse safe di lift 1 (Marco: "procedi con il passo con più guadagno di lavoro", 2027-01-01
    21:24). `PELCR_SAFE_ERASE=1`: le lettere fuse safe con D = 0 (SR1, SR2) tolte quando si forma un peso (`WeightConcat`,
    residui dei prodotti in `classical_tokens`, rifusione); `=2` anche le corse massimali di w semplici con D = 0 nei
    residui. Implica R4′. Risultati (cloud, 1 rank): dd2 I I e 2 2 2 2 I I si fermano per `PELCR_SAFE_CHECK` (un
    prodotto dà 0 dove il classico riesce, per esempio `w(2,2)!1w(2,2)!1w(1,1) ^* w(2,2)!3`: dal lato destro è sparita
    una corsa e resta solo l'incremento); 2 2 2 I I 13 corse cancellate, 498 composizioni invece di 430 e grafo finale
    senza read-back ("cycle in the dump"); dd3 I I nessuna corsa di lift 1. Nella semantica chiusa (R4′) il contatore
    nuovo "zeros of closed runs (… of lift 1)" conta le volte in cui una corsa di lift 1 è interrogata al suo livello
    da una lettera che non è una sua copia: dd2 I I 14 (11), 2 2 2 I I 10 (8), 2 2 2 2 I I 36 (24), dd2succ 16 (9),
    rand51 0, dd4 168 (0). Con R4′ quei prodotti danno 0 come nel classico; con il filo passerebbero. Le corse SR1 e
    SR2 di questi termini sono safe nel senso locale (T = B) ma non nel senso di Asperti e Chroboczek: tipicamente le
    interroga l'altro ramo dello stesso fan. Proposizione 3 in `agents/safe-fresh.md`; il codice resta come
    esperimento, documentato come non corretto.
  - Versione dei safe fissata (Marco, 2027-01-01 21:32: "fissiamo una versione che comunque funzioni dei safe", poi il
    trasporto pigro): `PELCR_SAFE=1` con R1, R3, R3′, R3″, R4 (esatta). Batteria `test_classes.sh` con `PELCR_SAFE=1
    PELCR_SAFE_CHECK=1` sul codice con R3″ (`/tmp/tc-s1`, NP 1 2 4, stress a 4 e 8): 45 test, 0 FAIL. Gli esperimenti (`PELCR_SAFE=2`,
    `PELCR_SAFE_CLOSED=1`, `PELCR_SAFE_ERASE`) restano spenti per default.
  - Trasporto pigro: Marco (21:34) "trasporto pigro sarebbe senza MPI": l'ambito è un rank. Prima definizione in
    `agents/trasporto-pigro.md`.
  - Limiti: con `PELCR_REV_CAP=1023` dd3 I I fermato a 200.000 fires scrive circa 5 GB di grafo finale (JSON e GML,
    pesi lunghi in forma di stringa) e ha riempito il disco del cloud; `prova-safe.sh` ora li cancella dopo averne
    preso la chiave (`KEEPGRAPHS=1` li tiene). `WeightComponents` aveva un buffer fisso di 4 MAXLETTERS lettere: con
    pesi espansi più lunghi (dd3 I I al limite 128) stack smashing alla scrittura del grafo finale, trovato con
    AddressSanitizer e corretto.
  - Prova generale di `PELCR_SAFE=1` su iulia (Marco, 2027-01-01 22:00-23:40, HEAD dc94a41; sul Mac
    `OUTPUT/prova-generale-20270101-220004`; `FILES="dd5.plcr dd6.plcr dd7.plcr" NPS="1 16 64 127" REPS=3
    CONFIGS="default| safe|PELCR_SAFE=1"`, frontend sink `count`, `MPIRUNFLAGS` hwthread e vader come in `info.txt`).
    I 72 run sono `ok` con le famiglie giuste (134, 226, 354). Tempo utile in secondi (mediana di 3 run, fra
    parentesi la variazione di safe rispetto a default) e composizioni in milioni (mediana):

| termine | NP | default s | safe s | M comp. default | M comp. safe |
|---|---:|---:|---:|---:|---:|
| dd5 | 1 | 0,93 | 0,92 (−0,9 %) | 1,07 | 1,07 |
| dd5 | 16 | 0,54 | 0,52 (−3,5 %, "better") | 1,09 | 1,10 |
| dd5 | 64 | 0,55 | 0,56 (+1,6 %) | 1,12 | 1,10 |
| dd5 | 127 | 0,64 | 0,63 (−1,4 %) | 1,10 | 1,10 |
| dd6 | 1 | 12,16 | 12,14 (−0,1 %) | 24,48 | 24,48 |
| dd6 | 16 | 8,06 | 8,04 (−0,3 %) | 24,9 | 25,1 |
| dd6 | 64 | 7,04 | 7,13 (+1,3 %) | 25,7 | 25,7 |
| dd6 | 127 | 7,58 | 7,72 (+1,8 %) | 25,7 | 28,3 |
| dd7 | 1 | 296,3 | 293,1 (−1,1 %) | 628,9 | 628,9 |
| dd7 | 16 | 202,6 | 206,9 (+2,1 %) | 652,5 | 649,7 |
| dd7 | 64 | 161,8 | 168,3 (+4,0 %) | 749,2 | 705,7 |
| dd7 | 127 | 184,6 | 187,5 (+1,5 %) | 729,6 | 722,7 |

  - Lettura. Tutte le differenze sono dentro la dispersione, tranne dd5 a 16 rank (−3,5 %, run di mezzo secondo:
    una su dodici è compatibile col caso). A 1 rank le composizioni sono identiche (dd5 1.068.759, dd6 24.478.141,
    dd7 628.897.481), come vuole il Corollario 1. A più rank variano da run a run in entrambe le configurazioni (dd7 a
    64 rank: default da 702 a 821 M, safe da 660 a 713 M): la mediana più bassa di safe non basta per dire di più.
    Perché è neutro (cloud, dd5 a 1 rank fermato a 300.837 composizioni): 262 corse fuse, 136 voci (11 safe), 352
    lettere risparmiate, 4.348 lettere attraversate in un passo, 90 copie e 116 prefissi annichilati, 0 miste; passi
    del prodotto 607.739 contro 617.109 senza (−1,5 %); peso più lungo 4 lettere in entrambi. Su dd-n le catene di w
    sono già compresse da `L_RUN` e non c'è quasi niente da fondere. Il guadagno dei safe resta sui pesi lunghi
    (2 2 2 2 I I, limiti di ADDREV alti), dove a più rank serve prima il dizionario delle voci per coppia di rank.
  - dd7 a più rank (stessi run): il tempo occupato per rank (media) è 251 s a 1 rank, 62 s a 16, 21 s a 64, 13 s a
    127 (mediane di default; safe uguale), contro 162 s di tempo utile a 64 rank e 185 s a 127 (massimo per rank
    27-35 s a 64). I rank sono fermi circa l'85 % del tempo utile: il limite è la catena critica, come nella sezione
    "Limite della catena critica" del 2026-12-30. La somma dei tempi occupati cresce da 251 s a circa 1.000 s (16
    rank), 1.380 s (64) e 1.650 s (127).
  - Batteria su godel (Marco, 2027-01-02, `PELCR_SAFE=1 CLASSES="A B C" NPS="1 2 4 8 16" scripts/test_classes.sh`,
    `OUTPUT/test-classes/godel-safe` su godel): 45 test, 1 FAIL, A/stress dd2succ con i risultati "256 (2)". Un solo
    run su 120 (REV 0, NP 8, r6): stato `ok`, 18 famiglie, 6.605 composizioni come gli altri (6.604..6.605 a REV 0,
    3.922 a REV 1); nel suo log la riga 13594 è `Result: (2) ...ending`, con uno spazio solo, e le righe seguenti sono
    del rank 2. Il rank 0 stampava `Result:  `, il valore e il ritorno a capo con tre chiamate, senza svuotare stdout
    dopo le statistiche: il buffer si è riempito fra i due spazi, mpirun ha inoltrato i due pezzi separati e un pezzo
    del rank 2 è finito in mezzo. È il difetto del 2026-12-30 (allora il pezzo stava prima di `Result:`) e quello
    degli stress da 16 a 128 rank del 2026-12-21. Nel cloud lo stesso stress con `PELCR_SAFE=1` dà 120 su 120.
  - Correzione (patch 0034, consenso di Marco 2027-01-02 15:20): in `main.c` si svuota stdout, la riga `Result:` si
    scrive in un buffer (`open_memstream`, con la stampa di prima se non riesce) e parte con una sola `fwrite` seguita
    da `fflush`. Resta possibile, in principio, lo stesso taglio su altre righe stampate dai rank. Verifica nel
    cloud: `PELCR_SAFE=1 CLASSES=A NPS="1 2 4" STRESS_NPS="4 8" scripts/test_classes.sh` 41 test, 0 FAIL, stress
    120 su 120; i risultati delle costanti sono quelli di `godel-defaults`.
  - Piano di Marco (2027-01-02 15:23): (1) `addrev-frontend` con `PELCR_SAFE=1` spento per default come riferimento,
    `test-safe` e `test_classes` come regressione; (2) misurare il trasporto pigro su dd3 I I a un rank senza
    cambiare la semantica: arrivi effettivi dal lato $u$, lavoro nei sottoalberi mai rilasciati, ADDREV evitabili,
    memoria dei nodi parcheggiati; (3) se il lavoro eliminabile è significativo `PELCR_LAZY=1`, solo locale,
    verificato su forma normale e `Result` e non sulle famiglie; (4) poi la comunicazione (copie, allocazioni,
    dizionario condiviso, forse memoria condivisa), e solo dopo il trasporto pigro a più rank.
  - Misure del trasporto pigro (cloud, 2027-01-02, punto 2 del piano). Strumentazione `PELCR_LAZYLOG` in una copia
    (`OUTPUT/trasporto-pigro/lazy-instrumentation.diff`, un rank: numero a ogni nodo e a ogni messaggio, registro
    binario di nodi, messaggi, arrivi, composizioni, EOT, ADDREV, nodi liberati); stessa esecuzione (dd3 I I a
    200.000 fires: 200.378 composizioni, 653 ADDREV, 2.647 uni con e senza). L calcolato sul registro
    (`lazy_measure.py`, minimo punto fisso; `README.md` e `risultati.txt` nella stessa cartella). Esecuzioni
    complete: dd2 I I, dd3, dd2succ, dd4 rilasciano tutti i residui parcheggiati, con entrambe le metà; lavoro
    tolto 0; ADDREV perse per i lati aperti con la metà alta 45/87, 100/269, 6/26, 734/2.793 (bassa 21, 24, 2, 168).
    dd3 I I: 94,5-99,2 % delle composizioni sono trasporti caldi; in E il 99,3 % dei nodi nati da un trasporto riceve
    un arrivo dal lato di $u$ (mediana 427 composizioni dopo); in L con la metà alta 3.564 / 10.645 / 18.721 /
    22.439 composizioni alle finestre 50.385 / 200.378 / 600.314 / 1.000.252 (tolto 92,9 / 94,7 / 96,9 / 97,8 %),
    rilasciati 10.940 e fermi dopo 600.000; con la metà bassa tolto circa il 66 %. Radici: 104 residui nati prima
    di 10.000 composizioni (71 nelle prime 2.500) senza arrivo dal lato di $u$ in 600.000 composizioni; catene di
    bloccanti profonde, nessun ciclo (finestra 50.000; `lazy_blockers.py` a 200.000 esaurisce la memoria). ADDREV
    evitate 80 su 547, perse per i lati aperti 284 delle 467 che esistono in L. Nodi parcheggiati mai rilasciati
    9.281 (4 MB) contro 655.199 nodi vivi in E. Cautela: dd4 fermata a 20.000 (38 % della corsa) toglie il 24,7 %,
    la completa 0: una finestra gonfia il lavoro tolto. **Corretto dall'implementazione**: il calcolo sul prefisso
    di E sottostima il lavoro di L (L fa presto lavoro che E fa dopo); L vero su dd3 I I non si ferma.
  - `PELCR_LAZY` (cloud, 2027-01-02; Marco: "per procedere servono prima la patch con l'implementazione", poi il
    test completo di dd3 I I su godel). Provato e lasciato fuori dai sorgenti: Marco (16:40) "con questo trasporto
    pigro non dovevamo andare molto più veloce ?", (16:42) "quindi è abbastanza inutile", (16:43) codice come diff
    (`OUTPUT/trasporto-pigro/lazy-implementation.diff`, si applica sopra la 0035), niente prova su godel. Perché non
    accelera: la composizione del trasporto, il nodo e il residuo basso si fanno lo stesso, si rinvia solo il
    messaggio alto; il rilascio (un arrivo dal lato di $u$) arriva quasi sempre, di solito da un altro trasporto;
    la simulazione sul prefisso di E sottostimava il lavoro di L. La strada che resta è togliere i trasporti stessi
    (traslazione pendente sull'arco, o condivisione alla BOHM). Il codice provato: `=1` residuo alto, `=2` basso; un rank senza
    frontend (altrove resta spento con un messaggio). Parcheggio nel nodo nuovo di un trasporto caldo senza lettere
    esterne; rilascio al primo arrivo dal lato del residuo mandato (arco o ADDREV); scarto all'EOT di quel lato (il
    suo EOT parte da solo, il lato di $m$ riceve il suo EOT); EOT verso un seminodo con parcheggiati in attesa
    (EOTADD spezzati). Con `PELCR_LAZY` i nodi caldi rimasti non vanno nel grafo freddo: nelle corse con `FIRES` la
    passata fredda leggeva nodi liberati (AddressSanitizer, dd2 I I a 500 fires: un nodo tenuto aperto da un EOT in
    attesa conserva un arco scaricato la cui sorgente è stata liberata). Verifiche: senza variabile stessa
    esecuzione (dd2 I I 900, dd4 52.987, dd3 I I a 200.000 fires 200.378 / 653 / 2.647); forme normali uguali con 0, 1,
    2 su d2, d4, 2I, dd2, ki, k2i, dd2 I I; su extsucc, dcm2005, BruteTest, matrix, succ, d4addone le righe `VALORE
    CALCOLATO` e `Show` sono le stesse come insieme, ma `Result:` (ultima costante creata) cambia: `PELCR_LAZY=1
    CLASSES="A-const A-stress B" NPS=1 STRESS_NPS=1` 35 test, 3 FAIL (extsucc, dcm2005, BruteTest; matrix dà 10 in
    entrambe le serie). Composizioni senza / 1 / 2: dd2 I I 900 / 988 / 845, dd3 3.539 / 4.067 / 4.283, dd2succ 3.922 /
    5.336 / 4.064, dd4 52.987 / 67.663 / 68.860; nessuno scartato. dd3 I I con `=1`: a 1, 2, 3, 4 M composizioni
    parcheggiati 0,998 / 2,0 / 3,0 / 4,0 M, rilasciati 454.116 / 1.359.568 / 2.265.022 / 2.678.465, ancora
    parcheggiati 543.614 / 637.847 / 732.364 / 1.318.898, nessuno scartato; memoria 463 MB / 865 MB / 1,1 GB / circa
    1,6 GB contro 208 / 397 / 584 MB senza; senza limite 6,2 GB in 31 s. Con `=2` a 1 M rilasciati 972.593 su 972.769,
    tempo 15,5 s contro 8,7.

  - Canale fra rank (Marco, 2027-01-02): dopo il trasporto pigro chiede un canale "senza MPI per andare veloci";
    poi obietta che lasciare MPI restringe alle macchine con memoria condivisa e si perde in portabilità, e chiede
    se non ci siano implementazioni di MPI che la sfruttano già. Risposta: sì (Open MPI vader/sm con copia
    singola, UCX, MPICH CH4, Intel MPI), e la scomposizione `PELCR_LATENCY` del 2026-12-29 (buffer 4,9 / viaggio 11,5
    / coda 4,4 µs per un EOTADD a NP 64) dice che il salto è fatto dai lotti di `FunInteraction`, non dalla latenza
    di vader. Marco: "ok facciamo queste misure". `make bench-mpi` (`tests/mpi_pingpong.c`, patch 0037): nel cloud
    (Open MPI 4.1.6, 2 core) `MPI_Send` 64 B 0,16 µs, `MPI_Bsend` + `MPI_Improbe`/`MPI_Mrecv` 0,37 µs, 1 KB 0,22 e
    0,43 µs, 16 KB 1,7-1,8 µs; gettone fra 2 rank 0,34 µs per salto (64 B). Da rifare su iulia, stesso socket e fra
    socket, con vader e con UCX.
  - `make bench-mpi NP=256` di Marco (2027-01-02 17:30, `OUTPUT/bench-mpi-20270102-173053.txt`, rc 0; Open MPI 4.1.4
    "root@godel", 2 socket × 64 core × 2 thread, flag di `Makefile.iulia`). Mediane in µs, `MPI_Send` / `MPI_Bsend` /
    `MPI_Isend` (gli ultimi due ricevuti con `MPI_Improbe` + `MPI_Mrecv`): 64 B stesso core 0,37 / 1,82 / 1,53, stesso
    socket 0,29 / 0,94 / 0,83, altro socket 1,29 / 1,74 / 1,74; 1 KB stesso socket 0,43 / 1,01 / 0,97, altro 2,00 /
    2,32 / 2,35; 16 KB altro socket 12,2 / 13,3 / 12,8; 64 KB altro socket 56 / 52 / 56. Gettone su 256 rank (64 B)
    1,62 µs per salto con `MPI_Bsend`, 1,41 con `MPI_Isend`. Letture: (1) MPI fa 1-2 µs dei circa 20 di un salto
    della catena critica: il resto è il ciclo di PELCR (lotti, code, sondaggio, pesi); (2) ricevere con
    `MPI_Improbe` + `MPI_Mrecv` costa 0,5-0,6 µs più di `MPI_Recv` nello stesso socket (il messaggio passa per la coda
    degli inattesi: due copie); sullo stesso core il sondaggio dell'altro thread ruba il core (1,5-1,8 µs); (3) i
    pacchetti grandi fra socket costano molto (16 KB 12-13 µs, 64 KB 52-56 µs): i pacchetti di PELCR arrivano a
    40 KB.

  - Patch 0039 (Marco, 2027-01-02 17:36 "si", 18:07: prima misurare il ciclo da fermo, poi le ricezioni preparate,
    solo dopo l'ordine degli EOTADD). `PELCR_LOOPSTAT=1` e `PELCR_RECV_POST=k`, spenti per default (ROADMAP,
    "Prestazioni e parallelismo"). `FunReceiveMessages` divisa: `ReceivePacket` elabora un pacchetto (la logica di
    prima), la ricezione è o `MPI_Improbe` + `MPI_Mrecv` (default) o k richieste persistenti controllate ad anello;
    `RecvPostClose` le annulla prima di `MPI_Finalize`. Le righe `loop` escono nel riepilogo del termine (frontend)
    e per rank in una corsa semplice. Nel cloud: senza variabili dd2 I I 900, dd4 52.987 a 1 rank, dd4 a 4 rank 72
    famiglie; con `PELCR_RECV_POST=16` dd4 a 4 rank 72 famiglie, fine pulita anche attraverso un backend;
    `test_classes.sh` senza variabili (A, B, C a NP 1 2 4, stress a 4 e 8) 45 test, 0 FAIL. Esempio (cloud, backend
    a 4 rank su 2 core, dd4): giri con azioni 33 µs, senza 14,6 µs; pacchetti 4,35 record, il primo aspetta 12,5 µs
    in media; lotti di 11,3 azioni. Dopo il commit: `PELCR_RECV_POST=16 PELCR_LOOPSTAT=1` con le stesse classi 45 test,
    0 FAIL.
  - iulia con la 0039 (Marco, 2027-01-02 18:24, `OUTPUT/prova-generale-20270102-182426`, HEAD 22b94b8, dd7 a NP 127,
    `--bind-to core --map-by core`, 3 corse): tempo utile mediano default 103,1 s (96,8-105,0, 700,7 M composizioni),
    `loop` (`PELCR_LOOPSTAT=1,PELCR_LATENCY=1`) 123,9 s (+20 %: in parte la misura stessa), `post` (in più
    `PELCR_RECV_POST=16`) 115,9 s (−6,5 % su `loop`); 354 famiglie sempre. Legati ai core il default fa 103 s contro i
    184,6 della prova generale del 2027-01-01 con la mappatura per thread hardware. Righe `loop` (corsa `loop` r1,
    per rank): 108 M giri senza azioni da 0,906 µs (97 s, l'85 % del tempo) e 0,98 M giri con azioni da 7,75 µs; tempo:
    ricezione 38,7 s (`MPI_Improbe`, 0,36 µs a giro), azioni 8,8 s, invii a fine lotto 14,6 s di cui `MPI_Bsend` 0,63
    (il resto è lo scorrere dei 127 buffer a ogni giro, 0,135 µs), hold 3,8 s, resto 38,6 s (0,36 µs a giro: il
    sondaggio delle statistiche, gli orologi, il sink), pause 15,3 s. Con `post` la ricezione scende a 18 s (0,127 µs
    a giro) e il giro vuoto a 0,65 µs. Un'azione in parallelo costa circa 1,9 µs (8,8 s su 4,64 M azioni per rank)
    contro 0,33 a 1 rank; lotti di 4,75 azioni; 2,4 record per pacchetto (106 M pacchetti partono a fine lotto, 21 M
    per timeout), il primo record aspetta 4,8 µs. Latenza di un EOTADD da un altro rank (µs): trattenuto 0,1, buffer
    5,2, viaggio 9,0, coda 4,7 (con `post`: 5,2 / 7,4 / 5,0); i messaggi al rank stesso (285 M, quanti i remoti)
    aspettano 20,7 µs. Lettura: MPI è circa 1,5 dei circa 18 µs di un salto; il resto sono l'attesa della fine del
    lotto di chi manda (5), il ricevente occupato nel suo lotto (circa 7) e la coda (4,5), e tutto scala con il costo
    di un'azione in parallelo (1,9 µs) per il lotto. Il giro vuoto spreca circa 0,6 µs (scorrere i buffer, il
    sondaggio delle statistiche a ogni giro, due `gettimeofday`), senza cambiare l'ordine.
  - Patch 0041 (Marco, 2027-01-02 "ok": passo 1, il giro vuoto senza sprechi, senza cambiare l'ordine).
    `PELCR_LEAN=1`, spento per default: (1) a fine `FunInteraction` solo i buffer non vuoti, da una mappa di bit
    `outdirty` (h/var.h: un bit per rank, acceso in `push_now` quando `outcontrol` passa da 0 a 1, spento ai tre
    invii: pieno, timeout, fine lotto), letta a parole in ordine crescente di rank: gli stessi invii nello stesso
    ordine del ciclo su tutti i rank. L'invio a fine lotto è ora `EndOfBatchSend(h)`, lo stesso corpo di prima, per
    i due cicli. (2) In un backend i rank non gateway cercano la richiesta dei contatori del termine
    (`CHANNEL_STATS_TAG`) ogni 64 giri invece che a ogni giro (la risposta arriva al più circa 1,3 ms dopo, se il
    rank è in pausa). (3) `serve_clock` solo nei giri che possono fare qualcosa (dopo la ricezione, se ci sono
    azioni, messaggi locali o archi trattenuti); la fine della finestra di `PELCR_SERVE_SPIN` cercata ogni 16 giri
    vuoti (al più circa 10 µs dopo su 2000), poi la pausa a ogni giro vuoto fino al prossimo passo utile. Il tempo
    occupato di un rank (busy) non conta più la ricezione che trova le azioni; il tempo utile non cambia
    definizione. Il controllo dei timeout dentro il lotto resta com'è (`tickcontrol` cresce anche per i buffer
    vuoti e si azzera solo all'invio). La corsa semplice (`ComputeResult`) usa solo (1). Nel cloud: senza variabili
    dd2 I I 900, dd4 52.987 a 1 rank, dd4 a 4 rank 72 famiglie; con `PELCR_LEAN=1` dd4 a 4 rank 72 famiglie, anche
    con `PELCR_RECV_POST=16 PELCR_LOOPSTAT=1` e attraverso un backend; `test_classes.sh` (A, B, C a NP 1 2 4, stress
    a 4 e 8) senza variabili 45 test, 0 FAIL, con `PELCR_LEAN=1 PELCR_RECV_POST=16` 45 test, 0 FAIL. Da misurare su
    iulia (ROADMAP).

## Repository

- Branch principale: `master` (`origin/HEAD -> origin/master`).
- Branch di lavoro al 2026-10-29: `codex/no-ffi-min-memory`, allineato con origin (HEAD `3546c3a`).
- 2026-10-30: commit `9fed48c` su `codex/no-ffi-min-memory` (agents/ e Claude outputs/, prima non versionati),
  poi branch `non-deterministico` per NDPELCR (choice non deterministica): vedi `agents/ND-PELCR.md`.
- Worktree segnati *prunable* in `/private/tmp`: `cianf-benchmarking`, `cleaned-up-version`, una baseline in detached HEAD.
- I report `PERFORMANCE_DD4_REPORT.md`, `PERFORMANCE_DD4_IULIA_REPORT.md`, `PERFORMANCE_DD5_IULIA_REPORT.md`
  esistono solo sui branch `codex/free-booktable-memory`, `codex/restore-hot-cold-graph`, `comment-fra-hot-stats`.

## Build ed esecuzione

- `Makefile` include `Makefile.head` (symlink a `Makefile.mac`); varianti: `Makefile.linux`, `Makefile.iulia`, `Makefile.docker`.
- Compilazione con `mpicc` (MPI); parser con `flex` (`les.fl`) e `bison` (`parser.y`).
- Eseguibile: `build/combustion.mac` (variabile `EXECS`).
- Mac (2026-11-13): `Makefile.mac` usa l'Open MPI di `/opt/homebrew` (Apple Silicon, build arm64) se c'è
  `/opt/homebrew/bin/mpicc`, altrimenti `/usr/local` con `-arch x86_64` (Homebrew Intel, Rosetta; su macOS Tahoe non
  piu' supportato, PMIx rotto). `Makefile.linux` sceglie `/usr/lib64/openmpi` o `/usr` e `flex`. Un errore di
  compilazione ora ferma la build (prima `|| true` faceva linkare oggetti vecchi): `make` basta.
- Esecuzione senza Python: `make run FILE=nd/two-ab.plcr` o `make run EXPR='(\f.\x.(f)(f)x)[a + b]'` (`FIRES=N`, `NP=N`):
  grafo finale in `OUTPUT/run/<nome>.{json,gml,log}`, statistiche e tempo trascorso; `make nf ...` aggiunge il read-back
  (Python). `make check-parallel NP=16 TESTFILE=dd4.plcr`: tempi 1 rank / NP rank, speedup ed efficienza.
- `BDump` (combustion.c) scorreva tutta la coda dei messaggi a ogni messaggio anche senza traccia: costo per messaggio
  proporzionale alla coda, quindi speedup paralleli superlineari fittizi (dd4: 174 s su 1 rank, 73x con 32 rank).
  Corretto il 2026-11-13: dd4 su 1 rank 5,4 s nel cloud, stesse statistiche.
- Esecuzione tipo (dal Makefile):
  `printf '#setdir "pelcrexamples" ; #open "dd3.plcr"\n' | mpirun -np N build/combustion.mac -- -loop 10000000`
- Opzioni in `main.c`: `-v`, `-t`, `-I <file>`, `-loop N`, `-fires N`, `-prnstep N`, `-o <outfile>`, `--no-dump-output` / `-qdump`.
- `make GMP=1` per valori utente a precisione arbitraria; `MAXPENDING=…` opzionale.

## Linguaggio .plcr

- Esempi in `pelcrexamples/`.
- Direttive riconosciute dal lexer: `#def`, `#open`/`#load`, `#setdir`, `#gml`, `#write`, `#trace`, `#verbose`, `#status`, `#symbol`, `#setloops`, `#setfires`, `#quit`, ...
- `dd2.plcr` è `(delta)(delta)two` con `delta = \x.(x)x` e `two` numerale di Church 2; la forma normale è il numerale di Church 256.

## Output dei grafi

- Formato GML, scritto da `print.c` in file `<outfile><rank>.<loops>.<sq>.gml` (grafo hot e cold, archi con etichette di peso come `++-w(0,0)q`).
- `pelcrexamples/dd4.gml` è un esempio statico prodotto da `lambda2gml`.
- Ignorati da git: `GML/`, `LOGS/`, `REPORTS/`, `OUTPUT/`, `build/`, `*.gml`, `*.log`, `*.dat`.

## Vincoli e decisioni

- 2026-10-29: per ora non modificare i sorgenti.
- 2026-10-30: su richiesta di Marco, sul branch `non-deterministico` sono stati modificati algebra dinamica
  (`symbolic.c`), parser (`parser.y`, `buildgraph.c`) e read-back (`read_back.c`, `agents/readback/`)
  secondo l'articolo ND-PELCR; altrove la regola resta: niente modifiche ai sorgenti senza consenso.
- 2026-10-29: creata la cartella `agents/`; prima non esistevano file per agenti.

## Build verificata (2026-10-29)

- La VM Linux collegata alla cartella non ha `mpicc`, `flex`, `bison` e non può installarli (apt bloccato, niente sudo).
- Build riuscita nel workspace cloud (Ubuntu 24.04, x86_64) su una copia dei sorgenti, senza modificarli:
  `apt-get install flex libopenmpi-dev openmpi-bin`, `Makefile.head -> Makefile.linux`,
  `make gcombustion shared MPIR_HOME=/usr LEX=flex` -> `build/combustion.linux` (11 warning innocui).
- Run: `printf '#setdir "pelcrexamples" ; #open "dd2.plcr"\n' | mpirun -np 1 build/combustion.linux -- -loop 10000000`
  (da root servono `OMPI_ALLOW_RUN_AS_ROOT=1 OMPI_ALLOW_RUN_AS_ROOT_CONFIRM=1`).
- dd2 su 1 rank: ~0,4 s, 88 nodi finali (tutti cold), 482 edge compositions, 241 fires, 14 family reductions.
  Senza `#gml`/`#write`/`-o` non scrive GML.

## NDPELCR (branch `non-deterministico`, 2026-10-30)

- Sintassi `[t + u]`; pesi in Λ*_nd scritti `u1|u0` (o `u1` per (erase(u1), u1)); generatori di choice
  `c(2i,1)`/`c(2i+1,1)` solo nella componente 0; dettagli e verifiche in `agents/ND-PELCR.md`.
- `-readback <file>`: `read_back.c` scrive il grafo finale in JSON (anche variabili libere); niente più gdb.
- Pesi: parole di lettere intere (`h/weight.h`, branch `pesi-aritmetici`), al più `MAXLETTERS` lettere
  (16 fino a ADDREV, ora 64; override `make MAXLETTERS=...`); a fine run `max weight length` = lettere del peso più lungo.
- Nodi caldi e freddi (regole di Marco, 2026-11-15): un arco che punta a un nodo freddo è freddo e la sua
  sorgente è fredda (`AddEdge`; sorgente su un altro rank: messaggio `COLD_TAG`, `SendColdNotice`); una
  composizione con un arco di sorgente fredda crea un nodo freddo; un arco con sorgente fredda si ottimizza
  (one-optimization) come gli altri; nel grafo iniziale la sorgente dell'arco della porta è fredda prima che
  i suoi archi partano (`MarkColdNodes`). Freddo = non verrà mai consumato: a fine run completa tutti i nodi
  sono già freddi e nessuno ha entrambi gli EOT; un nodo freddo non viene mai rimosso (`SinkRemove`).
- Test: `python3 agents/readback/test_c_readback.py --random 200 --seed 7` (serve `NDPELCR_PYTHON`);
  confronto con il prototipo Wolfram: `agents/readback/compare_wolfram.py` (wolframscript o Mathics 3).

## Variabilita' del lavoro distribuito su dd6 (2026-12-27)

- Tre coppie local/fsink su iulia, `PELCR_REV=1`, `NP=256`, hanno riportato questi risultati (tutte `ok`,
  226 famiglie). I tempi sono quelli dei rispettivi launcher, non ancora normalizzati agli stessi confini.

| Run | Modalita' | Composizioni ordinarie | Archi freddi | Tempo riportato (s) |
| --- | --- | ---: | ---: | ---: |
| 1 | local | 556788069 | 190577442 | 100.62 |
| 2 | local | 326315918 | 101583377 | 87.67 |
| 3 | local | 403237421 | 131017750 | 90.99 |
| 1 | fsink | 75382646 | 19960020 | 15.527 |
| 2 | fsink | 256793694 | 85412121 | 16.353 |
| 3 | fsink | 274684072 | 89906620 | 17.404 |

- Evidenza: su iulia, repository `/raid/homespace/marpedicini/PELCR-anthropic/PELCR`, directory
  `LOGS/dd6-local-fsink-controlled-20261226-112500/rep-{1,2,3}-{local,fsink}/`, file `results.csv` e log
  indicati nelle righe dd6. Revisione dichiarata `59b16cf`; verificare anche corrispondenza del binario,
  sorgenti e opzioni effettive (`PELCR_RUNS`, cap, orientamento, placement, MPI, `-loop`). Il wrapper ha
  eseguito anche test accessori: isolare dd6 con `TERM_NPS= RB_FILES=` in `scripts/prova-fsink.sh`.
- I circa 24,6M archi scartati appartengono a un precedente run fsink, non sono una costante del sink.
  Non confrontarli come se fossero archi mancanti nello stesso run local: qui anche gli archi freddi fsink
  variano da circa 20M a 90M. Questi numeri non dimostrano una diversa definizione di `edge_compositions`.
- La dispersione dei contatori e' osservata. Le verifiche del 2026-12-27 (sotto) escludono sottoconteggio,
  lavoro di altri termini e terminazione prematura nei run fsink, e trovano un meccanismo verificato che
  rende ADDREV dipendente dall'ordine di arrivo (l'EOT che arriva da solo). Che sia questo a produrre la
  dispersione di iulia a 256 rank resta da misurare con i nuovi contatori. Le 226 famiglie sono un controllo
  necessario, non una prova completa di correttezza: servono anche invarianti di protocollo e read-back.
- Obiettivo: ridurre lavoro, dispersione e caso peggiore con esperimenti su una sola variabile alla volta.
  Determinismo non implica minimo lavoro; non introdurre un tie-break che violi l'ordine causale fra
  ADDREV, archi ed EOT, e non promettere il minimo globale. Confrontare prima le opzioni esistenti e
  validare una politica sperimentale disattivata per default prima di modificare quella di produzione.

### Controllo dell'esecuzione su dd6: verifiche, diagnosi, `PELCR_HOLD` (2026-12-27)

Log dei run di iulia copiati sul Mac in `OUTPUT/iulia-logs/dd6-local-fsink-controlled-20261226-112500/`.
Resoconto completo nel progetto claude.ai: `claude/PELCR-controllo-esecuzione.md`.

Verifiche (fatti):
- Binario e sorgenti: HEAD 59b16cf, nessun sorgente modificato, binario (01:04) più recente dei sorgenti
  (00:33). I run vengono da `prova-fsink.sh` con `TERM_NPS="2 4"` e `RB_FILES` impostati: dopo dd6 sono girati
  anche i test accessori. Limite 120 s per run.
- fsink, tre run: backend nuovo per ognuno, 0 nodi caldi rimasti, debiti in pareggio, e **8.399.051
  composizioni fallite e lo stesso saldo di debiti spostati dall'uno (−1.399.682) in tutti e tre**, mentre il lavoro varia di 3,6
  volte. Il termine è completo; i contatori sono azzerati per termine in `serve_counters`. Scomposizione
  (run 1/2/3): ADDREV 8,29 / 26,9 / 42,3 M, fires 48,2 / 210,9 / 225,0 M, one-opt 18,8 / 37,5 / 41,3 M.
- local (somme dei rank): composizioni 556,8 / 326,3 / 403,2 M, ADDREV 55,3 / 37,9 / 43,4 M, EOT soli / con
  un arco 177,7 / 577,8, 86,1 / 329,3, 118,0 / 408,2 M. Gli archi freddi sono distribuiti in modo uniforme
  fra i rank (dd5 a 16 rank nel cloud): l'ipotesi di una concentrazione sul rank 0 è scartata.
- Confini dei tempi diversi: `make bench` misura il wall di mpirun (avvio, read-back, statistiche di 256
  rank), `elapsed time` del local sono secondi interi di `time()`, fsink è il tempo del termine nel frontend.
  Anche dentro il programma il local resta lento: massimo per rank 96 / 84 / 87 s, circa quattro volte più
  lento per composizione (run 2: 3,9 M/s contro 15,7 M/s del fsink). Traffico del run 2: 318,5 M record e
  42,5 GB fra rank, circa un messaggio per composizione. Causa non isolata; ipotesi: il protocollo di
  terminazione del local (avvisi di 2+2·NP interi al rank 0, controllo O(NP²) in `AllChannelsDrainedAtRankZero`).
  Ora il local stampa `computation time` (MPI_Wtime) con gli stessi confini del termine nel frontend.
- **Difetto:** `ServeLoop` non chiamava `AggregationSetup`/`PlacementSetup`: il backend ignorava `PELCR_PLACE`,
  `PELCR_PLACE_RATIO` e `PELCR_AGG_*`. I default coincidevano (`maxTick` è TICK anche da `OpenFileInitStruct`):
  i run con i valori di default non cambiano; i run che impostavano queste variabili su un backend non le
  provavano. Corretto con `CombustionSetup()`.

Diagnosi (a 1 rank il lavoro è deterministico):
- ADDREV contrae un unario B solo se arriva come EOTADD_TAG ed è l'unico arco del suo lato (`RevFilterAdd`).
  `Discharge` unisce l'EOT a un arco solo nella combustione che scarica XI, e solo se quella manda un residuo
  allo stesso seminodo; altrimenti l'EOT viaggia da solo (anche da `DischargeSide`). Contatore nuovo
  `rev_missed` (`RevNoteEot` in `rev.c`): unari che sarebbero stati contraibili ma il cui EOT è arrivato dopo.
- ADDREV inviati / mancati: dd3 348 / 294; dd4 11.797 / 42.464 (EOT soli 84.991, con un arco 219.095); dd5
  1,50 M / **8,22 M** (EOT 16,4 M / 36,8 M). La maggior parte degli unari perde ADDREV per l'EOT che arriva da
  solo, e con più rank quanti dipende dall'ordine in cui la sorgente riceve i suoi archi.

Esperimenti a una variabile (cloud, dd4 NP=4 local, 6 run; mediana [min..max], cv; famiglie sempre 72):
default 193.318 [158.942..205.493] 8,4%; `PELCR_ONEPREF=2` 171.030, 9,8%; `PELCR_PLACE=0` 183.992, 10,7%;
`PELCR_PLACE_RATIO=10` 175.627, 12,3%; `PELCR_REV_CAP=4` 184.918, 13,8%; `PELCR_MIRROR=0` 209.751, 12,1%;
`PELCR_AGG_FLUSH=0` 175.600, 8,5%; fsink default 190.687, 16,6%; fsink `PELCR_PLACE=0` 210.372, 9,2%.
Le opzioni esistenti spostano la mediana al più del 12% circa e non riducono la dispersione.
**`PELCR_HOLD=1`: 53.214 [53.104..53.261], cv 0,1%; fsink 52.956, 0,9%.**

`PELCR_HOLD=1` (`distribution.c`, spenta per default):
- `PushMessage` trattiene l'ultimo ADD_TAG verso ogni seminodo caldo del backend (nodo bersaglio e lato). Il
  successivo ADD verso lo stesso seminodo lo spedisce e prende il suo posto; un EOT_TAG verso quel seminodo
  viaggia con l'arco trattenuto (EOTADD_TAG); ogni altro messaggio verso quel seminodo lo fa partire prima di
  sé. L'ordine dei messaggi verso ogni seminodo resta quello di prima; ADDREV, archi ed EOT non si scambiano;
  i messaggi verso il frontend o verso nodi freddi non sono mai trattenuti. Un processo senza altro da fare
  spedisce tutto (`HoldFlush` in `ComputeResult` e `ServeLoop`); il local conta gli archi trattenuti come lavoro
  pendente (`OutgoingPendingCount`).
- Senza ADDREV (`PELCR_REV=0`) non cambia nulla: dd4 a 1 rank 3.856.550 composizioni con e senza.
- Composizioni a 1 rank, default → hold: dd3 4.982 → 3.539; dd4 232.622 → 52.987; dd5 36.031.372 →
  **1.068.759** (archi freddi 14,25 M → 262.260, 1,0 s); dd6 **24.478.141** in 9,1 s su un core, 226 famiglie
  (prima, con le catene, a 1 rank non finiva in 4 ore). dd5 a 2-8 rank 1,071-1,088 M, dd6 a 2-4 rank
  24,59-24,91 M, local e fsink.
- Stress dd2succ ×10 con `PELCR_REV=1`: default 4.543 [3.941..4.905] composizioni a NP 4 e 4.784 [4.586..5.061]
  a NP 8; hold 3.921 [3.921..3.922] e 3.922.
- Lo stesso giorno `canon_word` (`symbolic.c`) fonde due parti canoniche elemento per elemento senza scrivere le
  catene per intero (`canon_merge`): prima il bubble sort di `canon_word_flat` prendeva oltre il 90% del tempo
  con i pesi lunghi. Risultati identici (dd3-dd6); dd6 a 1 rank con hold da circa 50 s a 9,1 s.
- Correttezza nel cloud con `PELCR_HOLD=1` (binario finale): `scripts/test_classes.sh` con le classi A, B e C a NP 1, 2, 4 e `PELCR_REV` 0 e 1, più lo stress
  dd2succ ×10 a NP 4 e 8: 45 test, 0 FAIL, sia con hold sia senza. Verdetti, famiglie, forme normali (hash) e
  costanti sono identici fra le due batterie. Unica differenza: i nodi caldi rimasti dopo ki e k2i (spazzatura
  di K, forma normale identica) arrivano a 5 invece di 3; variano da run a run anche senza hold e con `PELCR_REV=0`.
- Limiti: hold non è deterministico (dispersione 0,1-0,9%, non zero; il flush quando un processo è inattivo
  dipende dai tempi) e non è il minimo globale; la tabella degli archi trattenuti occupa memoria (al più un
  arco per seminodo verso cui un processo ha spedito). Non ancora misurato su iulia a 256 rank.

Test da fare con `PELCR_HOLD` (comandi in ROADMAP, T1-T9): valori attesi e criteri.
- T1 a 1 rank, `PELCR_REV=1`, deterministico (cloud): default dd5 36.031.372 composizioni; hold dd5 1.068.759
  (262.260 archi freddi), dd6 24.478.141 (6.317.562 archi freddi, 226 famiglie, circa 9 s); con `PELCR_REV=0` dd4
  3.856.550 composizioni e 1.584.302 archi freddi con e senza hold. Valori diversi su iulia vogliono dire build o
  opzioni diverse (MAXLETTERS, `PELCR_RUNS`, cap): da capire prima di andare avanti.
- T2 gate: dd6 fsink NP=256 con hold ok, 226 famiglie, 0 nodi caldi, nessun errore di protocollo, entro 88 s.
- T3 dd6 NP=256: famiglie 226 in ogni run; nel fsink composizioni fallite uguali fra i run della stessa
  configurazione (con il default erano 8.399.051 in tutti e tre); da registrare mediana, minimo, massimo e
  dispersione, memoria di picco (la tabella di hold) e `rev_missed`, che con hold deve restare vicino a 0
  (nel cloud 0). Riferimento default del 26-12: local 326-557 M, fsink 75-275 M.
- T4 opzioni a una variabile: nel cloud spostano la mediana al più del 12% circa senza ridurre la dispersione;
  su iulia vanno rifatte perché prima il backend non le leggeva.
- T6: con hold il lavoro di local e fsink è quasi uguale, quindi il confronto dei `computation time` isola il costo
  del local (protocollo di terminazione, traffico) dal lavoro.
- T7-T8 correttezza: come nel cloud (45 test, 0 FAIL, risultati identici con e senza hold); l'unica differenza
  ammessa sono i nodi caldi rimasti dopo ki e k2i (spazzatura di K), che variano anche senza hold.

### Scala con `PELCR_HOLD` e piazzamento dei nodi nuovi (2026-12-27, pomeriggio)

- **T1 passato su iulia** (`~/PELCR-hold-test`, le quattro patch più `pelcrexamples/dd7.plcr`): a 1 rank valori
  identici al cloud. dd5 default 36.031.372 composizioni; dd5 hold 1.068.759 (10 run, 0,768 s di mediana); dd6 hold
  24.478.141 (10 run, 9,58 s [9,42..9,87]). Le variabili `PELCR_SAFE*` presenti nell'ambiente di quei run non sono
  lette dal codice: i run sono hold puro.
- **dd7 con hold su iulia, local, 354 famiglie** (tempo di calcolo; 5 run da NP 8 a 128, 1 run a NP 1 e 256):

| NP | composizioni | tempo mediano [min..max] | speedup | ADDREV mancati | memoria |
|---:|---:|---|---:|---:|---:|
| 1 | 628,9 M | 227,2 s | 1,00 | 0 | 19,4 GB |
| 8 | 632,1 M | 188,7 s [181..194] | 1,20 | 1,0 M | 24,2 GB |
| 16 | 637,1 M | 163,9 s [159..167] | 1,39 | 5,3 M | 24,6 GB |
| 32 | 643,1 M | 179,6 s [166..190] | 1,26 | 7,3 M | 25,9 GB |
| 64 | 651,8 M | 204,7 s [182..215] | 1,11 | 11,1 M | 27,8 GB |
| 128 | 634,5 M | 240,9 s [233..261] | 0,94 | 0,5 M | 32,7 GB |
| 256 | 632,8 M | 306,2 s | 0,74 | 0,01 M | 47,8 GB |

  Il lavoro è quasi costante con NP (dispersione 0,1-3,3%); a 1 rank 2,77 M composizioni/s, a 16 rank 0,24 M/s per
  rank. I mancati crescono fino a NP=64: con hold un ADDREV si perde quando un rank resta senza lavoro e spedisce
  gli archi trattenuti (segno indiretto di inattività); perché ricalino a 128 e 256 non è chiaro.
- **Correzione: nel cloud lo speedup non si misura.** Due run di dd6 a 1 rank lanciati insieme impiegano 18,9 s
  ciascuno, uno da solo 9,2 s: i due core valgono uno. Quindi "ogni rank 3-4 volte più lento", detto nel cloud, era
  un effetto della macchina. Resta vero che lo speedup del default era soprattutto calo del lavoro (dd5 da 36,0 a
  11,4 M composizioni da 1 a 2 rank).
- **Ampiezza (fatto nel cloud, conseguenza da verificare su iulia).** A 1 rank la coda di azioni pronte con hold è
  piccola: dd5 158 in media (massimo 416), dd6 276 (821), contro dd5 default 6.455 (11.060); gli archi trattenuti
  sono 0-22 alla volta. Hold toglie lavoro (circa 20 volte) e ampiezza (circa 40 volte): a molti rank ognuno ha
  poche azioni. Dal 27 ogni rank stampa `idle time` e `queue of actions` (media e massimo della coda vista dalle
  azioni elaborate), e `prova-hold.sh` ne dà le mediane con i messaggi remoti per composizione e lo sbilanciamento.
- **Un nodo nuovo va vicino a una delle sorgenti degli archi composti** (come già `LightProcess9`), non sul rank dove
  nasce: gli archi verso di lui vengono dalle combustioni alle sue sorgenti. Tenerlo dove nasce: 0,50-0,87 messaggi
  remoti per composizione; vicino a una sorgente: 0,25-0,52 (dd6, NP 2-8, cloud).
- **Piazzamenti sperimentali** (`distribution.c`, spenti; nel cloud contano i conteggi, non i tempi):
  - `PELCR_PLACE=2`, sistolico: ogni rank col proprio orologio alterna K nodi vicino a una sorgente e S nodi tutti al
    rank meno carico. Messaggi remoti / rank più carico sulla media, dd6 hold NP 2, 4, 8: `LightProcess9` 0,43/1,00,
    0,64/1,02, 0,69/1,09; 1000:1000 0,28/1,11, 0,43/1,22, 0,49/1,79; 1000:100 0,11/1,87, 0,08/3,81, 0,10/7,43. Con
    poche fasi di invio il lavoro resta dov'era: un nodo spostato è alimentato dalle combustioni alle sue sorgenti.
  - `PELCR_PLACE=3`, a fasi (disegno di Marco: round robin quando la media mobile della coda cresce, tenere quando è
    stabile, prova in round robin quando cala, fase finale se la prova non la fa risalire): ogni rank entra nella
    fase finale dopo il 2-15% dei suoi nodi. Con hold la coda è piccola e salta dentro una finestra, quindi non segue
    l'aumento dei nodi; `graph_nodes` durante il run cresce soltanto (i nodi si liberano a fine termine). Serve un
    altro segnale.
- Nel fsink le composizioni fallite sono le stesse con politiche diverse (dd5 NP=2: 313.082 in default, hold e hold
  con `PELCR_PLACE=0`, 6 run): un invariante del termine, utile come controllo di completezza.

## Read-back

- Fino al 2026-10-29 in PELCR (C) il read-back non era implementato: `read_back.c` stampava solo l'indirizzo
  della porta principale (ora scrive il dump con `-readback`, vedi sopra).
- Implementazione esistente (articolo ND-PELCR): `~/marco.live/TEX/2026/ND-PELCRVM2/ND-PELCRVM.github/code/ND-VM-PELCR/python/pelcr_readback.py`
  (VM Python con choice; decoder a token su Obs = EX; usa `agents/review-3.3` via `_paths.py`).
  Uso: `python3 -B pelcr_readback.py --timeout=150 --steps=10000000 '<termine>'`.
- Sintassi dei termini come in PELCR: `(f)(f)x = (f)((f)x)`, quindi `(delta)(delta)two = δ(δ 2)`.
- Verifica 2026-10-29 con la VM Python: `(δ)two` -> λf.λx.f⁴x (482 passi);
  `(δ)(δ)two` -> λf.λx.f²⁵⁶x (92490 passi, 20 cammini osservati, ~81 s).
  Questo verifica il termine; per l'output della run C vedi sotto.

## Adattatore read-back per PELCR (C) (2026-10-29)

- In `agents/readback/` (vedi README lì): gdb legge il grafo finale a `read_back` (`pelcr_gdb_dump.py`),
  `pelcr_c_readback.py` lo traduce nel dump del modello Python di ND-PELCR e chiama il decoder;
  `pelcr_run.py` fa tutto per un termine o un `.plcr`; `test_c_readback.py` confronta con nf(t).
- La stampa finale `Print(G, incoming, 1000000)` è commentata in `combustion.c`; il GML di `Print`
  non riporta il lato della sorgente degli archi (`e->side`), quindi non basta per il read-back.
- Convenzioni C -> ND: `p` e `q` scambiati; `!k` solleva tutto ciò che segue; componente 0 = parola senza p, q;
  la sorgente di un arco è (creator, chiave): creator = size per le chiavi del costruttore, risolte da `BookTable[size]`.
- `SinkRemove` libera i nodi ma lascia le voci nella book table (`FREE_HOT_BOOKTABLE_ENTRIES` = 0):
  con indirizzi riusati i nomi si confondono, perciò la run va fatta con `free()` disattivata (`nofree.c`, LD_PRELOAD).
- Verifica: dd2 -> λf.λx.f²⁵⁶x (88 nodi, 97 archi, 20 cammini; read-back ~20-27 s);
  17 termini fissi + 150 casuali chiusi tutti uguali a nf(t).
- Limiti: termini chiusi, niente `X(...)`, un solo rank, gdb (Linux). JSON di dd2 in `OUTPUT/readback/dd2.json`.

## Grafi intermedi in GML (2026-10-29)

- PELCR scrive snapshot GML solo in modalità trace: `#write "<prefisso>" ; #trace ;` prima di `#open`.
  `Print` viene chiamata a ogni one-optimization; file `<prefisso><rank %5d><loops %5d><composizioni %3d>.gml`
  (nomi con spazi). Per dd2: 92 snapshot, composizioni 2…481 su 482; la run in trace dà le stesse statistiche.
- Colori di `Print`: archi rossi `#aa0000` = lato LEFT del nodo, blu `#0000aa` = RIGHT, verdi = messaggi
  ancora nel buffer `incoming`; nodi gialli `#FFFF0F` = senza archi, `#AAAA00` = con archi.
- Il GML grezzo di `Print` non si apre nei programmi GML: id dei nodi = indirizzi (> 2^31) e etichetta del grafo su più righe.
  `agents/gml/clean_gml.py` rinumera i nodi 0..n-1 (indirizzo come label), mette l'etichetta su una riga e dà un id agli archi:
  il risultato `*.clean.gml` si apre con networkx e igraph.
- Marco usa yEd: `agents/gml/gml_to_yed.py` converte il GML di PELCR in GraphML yEd (colori di `Print`,
  pesi come etichette degli archi, layout dall'alto in basso calcolato con Graphviz `dot`).
- dd2 a metà esecuzione: `GML/dd2_mid_245of482.gml` (grezzo) `GML/dd2_mid_245of482.clean.gml` e `GML/dd2_mid_245of482.graphml` (61 nodi, 69 archi, di cui 26 messaggi in attesa).
- dd3 dopo pochi passi: `#setfires 800` con trace dà 110 snapshot; `GML/dd3_early_380.*` (380 composizioni, 112 nodi, 130 archi).
  La run limitata si ferma a 813 composizioni (298 nodi).

## Sfondo per il sito (2026-10-29)

- `agents/gml/gml_to_background.py`: GML di PELCR -> SVG (layout Graphviz neato, archi come spline, nodi al centro degli archi,
  layout stirato a 16:9, sfondo trasparente; `--theme light|dark|pelcr`, `--labels`, `--keep-ratio`).
  `agents/gml/svg2png.py` rende l'SVG in PNG con Chromium (playwright: solo nel cloud).
- Prodotti in `OUTPUT/website/`: `dd2-sfondo-{chiaro,scuro,pelcr}.svg` e `-2560x1440.png`, `anteprima.png`.
- dd3 a ~500 nodi: con `#setfires 1600` (trace) la run fa 1854 composizioni, 240 snapshot; i nodi saltano da 460
  (composizione 1381) a 518 (1478). `GML/dd3_1478_518nodi.{gml,clean.gml,graphml}` (518 nodi, 591 archi).
- Su ~500 nodi il routing delle spline di Graphviz non finisce in 100 s: `gml_to_background.py --splines auto`
  le usa fino a 150 nodi, poi archi dritti; `gml_to_yed.py` prende solo le posizioni (`splines=false`).
  Le etichette dei pesi su 500 nodi si sovrappongono: sfondi dd3 senza `--labels`, con `--drop-isolated`.
- Sfondi dd3: `OUTPUT/website/dd3-518nodi-sfondo-{chiaro,scuro,pelcr}.svg` (~80 KB) e `-2560x1440.png`, `anteprima-dd3-518nodi.png`.
- dd3 a ~1000 nodi: `#setfires 4000` (trace) -> 4216 composizioni, 342 snapshot (54 MB), 1931 nodi a fine run;
  scelto 2423 composizioni: 1001 nodi (996 con archi), 1163 archi. `GML/dd3_2423_1001nodi.{gml,clean.gml,graphml}`,
  sfondi `OUTPUT/website/dd3-1001nodi-sfondo-{chiaro,scuro,pelcr}.svg` (~160 KB) e `-2560x1440.png`.
- dd3 a ~2000 nodi: `#setfires 6000` (trace) -> 361 snapshot (64 MB), l'ultimo a 5753 composizioni con 2801 nodi;
  scelto 4418 composizioni: 2041 nodi (2013 con archi), 2176 archi. `GML/dd3_4418_2041nodi.{gml,clean.gml,graphml}`,
  sfondi `OUTPUT/website/dd3-2041nodi-sfondo-*` (~300 KB SVG). `gml_to_background.py` ora assottiglia tratti e punti
  sui grafi densi (fattore (300/n)^0.25, minimo 0.6).

## Snapshot a un momento preciso (2026-10-29)

- Metodo migliore della modalità trace: gdb ferma PELCR al primo `NodeCombustion` con `graph_nodes >= N`
  (o `edge_compositions >= N`, o a `read_back`) e chiama la `Print` di PELCR; nessuno snapshot intermedio.
  Script: `agents/gml/pelcr_snapshot.sh <file.plcr> nodes|compositions|end [N]` (Linux, gdb).
- dd3 completo: 13439 composizioni, ~1 s, grafo finale 7138 nodi e 7301 archi: dd3 non arriva a 10000 nodi.
  `GML/dd3_finale_13439_7138nodi.{gml,clean.gml,graphml}`.
- dd4 ((δ)(δ)4) a 10000 nodi: 16979 composizioni, 11002 archi. `GML/dd4_16979_10000nodi.{gml,clean.gml,graphml}` (graphml 11,6 MB).
  Sfondi `OUTPUT/website/dd4-10000nodi-sfondo-*`: SVG 1,5 MB (300 KB gzip), PNG ~2,6 MB, WebP ~0,7 MB.
- Oltre 3000 nodi: neato non finisce in 5 minuti; `gml_to_background.py` e `gml_to_yed.py` usano `sfdp`.
  Punti e tratti si riducono con la densità (tratto ~0,4 e punti ~0,23 a 10000 nodi).
- dd4 a ~20000 nodi: `pelcr_snapshot.sh pelcrexamples/dd4.plcr nodes 20000` -> 32294 composizioni, 20197 nodi, 22133 archi
  (~18 s). `GML/dd4_32294_20197nodi.{gml,graphml}` (graphml 23 MB, conversione ~100 s sul Mac); sfondi
  `OUTPUT/website/dd4-20000nodi-sfondo-*` (SVG 3,1 MB, WebP ~0,8-1,1 MB).
- BUG (non corretto, sorgenti intatti): `write_buffer` in `print.c` avanza con `% MAXPENDING` (520000) mentre dal commit
  "Use elastic pending buffers" il buffer `incoming` è circolare su `capacity` (es. 8192). Con il buffer "avvolto"
  (first > last) `Print` legge oltre il buffer e va in segfault in `table_iget` (table = NULL): visto su dd4 a 20000 nodi
  (first 7803, last 2920, capacity 8192). `BDump` invece usa già `% b->capacity`. Correzione probabile: `% b->capacity`
  alla riga 302 di print.c (2026-12-14: ancora presente, riga 305). Aggirato in `pelcr_snapshot.sh` con la condizione `incoming[0].first <= incoming[0].last`.
- Marco lavora i grafi in yEd e salva in `GML/` (es. `dd3-2423.pdf`, `dd4-16979.pdf`, `.graphml`/`.clean.gml` risalvati da yEd):
  non sovrascrivere file in `GML/` già esistenti, usare nomi nuovi.
- dd5 ((δ)(δ)5) a ~30000 nodi: `pelcr_snapshot.sh pelcrexamples/dd5.plcr nodes 30000` -> 46874 composizioni,
  30424 nodi, 32949 archi (~29 s). `GML/dd5_46874_30424nodi.gml` e `.graphmlz` (GraphML compresso, 1 MB:
  il .graphml da 35 MB supera il limite di trasferimento). Sfondi `OUTPUT/website/dd5-30000nodi-sfondo-*`
  (SVG 4,6 MB, WebP 1,1-1,4 MB). `gml_to_yed.py` sopra 3000 nodi calcola il layout senza etichette (30000 nodi: 13 s).

## Prove speculative-safe su iulia (2026-12-28)

- Il branch `speculative-safe` parte da `addrev-frontend`/HOLD (`6a52496`); la patch 0001 è `effa564`, la patch 0002 è `8b566b5`.
- `scripts/prova-spec.sh` è passato: **50 coppie, 0 differenti**. Con `PELCR_SPEC=1` i grafi, le composizioni e i passi coincidono con `PELCR_SPEC=0` nei casi verificati.
- Su `dd7.plcr`, local, HOLD e SPEC hanno sempre 354 famiglie. La batteria `PELCR_SPEC=1`, tre run per NP, ha dato tempi mediani: NP=1 **233,2 s**, NP=16 **170,5 s**, NP=64 **207,9 s**, NP=256 **325,7 s**. Rispetto a HOLD non emerge un miglioramento significativo; a NP=16 il vantaggio è circa 0,6%, dentro la variabilità, mentre a NP=256 SPEC è peggiore.
- Il confronto `PELCR_DISABLE_STATS_LOGS=1` su dd7 mostra un guadagno piccolo: a NP=1 circa **−6,5%** sul tempo di calcolo; a NP=16 circa **−3,1%**. L'idle non migliora in modo sistematico: a NP=16 la mediana è circa 61,1% con HOLD e 61,3% senza log.
- Il run HOLD/SPEC di `dd3II.plcr` a NP=256, limite 7200 s, è stato interrotto a circa **1,6 TB** senza completare. Nessuna famiglia finale: il prodotto speculativo non evita l'esplosione del grafo. I report sono in `OUTPUT/prova-hold/` sul Mac, nelle directory `iulia-20261228-160045`, `161443`, `162344`, `163433` e `171759`.
